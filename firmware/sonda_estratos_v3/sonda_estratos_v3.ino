// ============================================================
//  sonda_estratos_v3.ino — Sonda de tres estratos  v3.0.0
//
//  Firmware reconstruido desde cero, pensado para una instalación
//  remota que nadie visita en días: no puede quedar colgada, y
//  debe poder diagnosticarse y reconfigurarse sin cable.
//
//  Qué mide (9 datos por lectura):
//    · temperatura y humedad del aire en ALTO, MEDIO y BAJO
//    · luminosidad (lux)
//    · canal infrarrojo crudo del TSL2561
//    · canal compuesto crudo del TSL2561 (visible + infrarrojo)
//
//  Qué reporta además:
//    · motivos de reinicio (distingue CORTE DE LUZ de CUELGUE)
//    · contadores persistentes de cada tipo de evento
//    · memoria, uptime, señal WiFi y resultados de lectura/envío
//
//  Configuración en caliente por portal cautivo (botón BOOT 3 s),
//  guardada en NVS. Nada de reflashear para cambiar la red,
//  el ID, la API, la frecuencia o la calibración de luz.
//
//  Comandos por puerto serie (115200 baud):
//    t  autotest de sensores     i  informe de diagnóstico
//    p  abrir portal            r  reiniciar
//    f  restaurar de fábrica
// ============================================================

#include <Arduino.h>
#include <esp_system.h>

#include "config.h"
#include "settings.h"
#include "diagnostics.h"
#include "watchdog.h"
#include "sensors.h"
#include "display_ui.h"
#include "net_wifi.h"
#include "config_portal.h"
#include "uploader.h"


// ------------------------------------------------------------
//  Prototipos
//
//  Se declaran a mano a propósito: el generador automático de
//  prototipos del IDE de Arduino falla con tipos propios del
//  proyecto (SensorReading, Diag, etc.).
// ------------------------------------------------------------
void openPortal();
void handlePortalResult();
void handleButton(unsigned long now);
void handleSerial();
void runCycle();
void refreshScreen();
void handleError(const char* msg);
void printHelp();
void printReading(const SensorReading &r);
void printDiagReport();
bool bootPressed();
bool runBootWindow();
bool onConnectTick(uint8_t attempt, uint8_t maxAttempts, uint32_t elapsedMs);


// ------------------------------------------------------------
//  Objetos globales
// ------------------------------------------------------------
SettingsStore store;
Settings      settings;
Counters      counters;

SensorManager sensors;
DisplayUI     display;
NetWifi       net;
ConfigPortal  portal;
Uploader      uploader;
Diagnostics   diag;


// ------------------------------------------------------------
//  Estado del sistema
// ------------------------------------------------------------
enum SysState {
    STATE_STARTING,     // arranque y primera conexión
    STATE_RUNNING,      // ciclo normal de lectura/envío
    STATE_PORTAL        // portal de configuración abierto
};

SysState state = STATE_STARTING;

unsigned long lastScreenMs  = 0;
unsigned long lastReadingMs = 0;    // millis() de la última lectura válida
unsigned long nextUploadAt  = 0;    // millis() del próximo ciclo
bool          hasReading    = false;
SensorReading lastReading;
Diag          lastDiag;
String        lastUploadText = "-";

// Errores consecutivos de LECTURA, para reinicio controlado.
//
// Solo la lectura cuenta. Un fallo de ENVIO (API caida, sin WiFi,
// servidor en desarrollo) no es un problema de la sonda: reiniciar
// no lo resuelve y solo ensucia los contadores de cuelgues. Ese caso
// se reporta y se reintenta en el proximo ciclo.
uint8_t consecutiveReadErrors = 0;


// ------------------------------------------------------------
//  Botón BOOT (GPIO0)
//
//  Se sondea en runtime, nunca en setup(). GPIO0 es strapping
//  pin: si se mantiene presionado AL ENERGIZAR, el chip entra
//  en modo descarga y este firmware ni siquiera arranca.
//  Para abrir el portal hay que presionarlo con la sonda ya
//  encendida.
// ------------------------------------------------------------
struct Button {
    bool     pressed        = false;  // estado estable actual
    bool     lastRaw        = false;  // última lectura sin filtrar
    unsigned long lastChangeMs = 0;
    unsigned long pressedAtMs  = 0;
    bool     longPressFired  = false;
};

Button btn;

// El boton BOOT pidio abrir el portal mientras se intentaba conectar.
// Se usa para distinguir "cancelado por el usuario" de "fallo de red".
bool portalRequested = false;


// ============================================================
//  SETUP
// ============================================================
void setup() {
    Serial.begin(115200);
    delay(300);

    Serial.println();
    Serial.println("================================================");
    Serial.printf("  %s  v%s\n", FW_NAME, FW_VERSION);
    Serial.println("  Sonda de tres estratos");
    Serial.println("================================================");

    // --- Botón de configuración ---
    pinMode(BTN_BOOT, INPUT_PULLUP);

    // --- Watchdog: dos capas ---
    watchdog_init();

    // --- Configuración y contadores ---
    store.load(settings);

    uint8_t reason = (uint8_t)esp_reset_reason();
    store.recordBoot(reason, counters);

    Serial.printf("[BOOT] Motivo: %s (%s)\n",
                  resetReasonText(reason), resetReasonLongText(reason));
    Serial.printf("[BOOT] Arranques totales: %lu | Cortes de luz: %lu | Cuelgues: %lu\n",
                  (unsigned long)counters.bootTotal,
                  (unsigned long)counters.powerOn,
                  (unsigned long)(counters.crashPanic + counters.wdtReset));

    // --- Pantalla ---
    display.begin(settings.displayEnabled);
    display.showSplash(settings.deviceId, String(FW_VERSION));
    delay(1200);
    watchdog_kick();

    // --- Sensores ---
    if (!sensors.begin()) {
        Serial.println("[BOOT] Sensores incompletos. Se continua igualmente.");
    }
    sensors.applyCalibration(settings.tslGain, settings.tslIntegration,
                             settings.luxScale);
    watchdog_kick();

    // ------------------------------------------------------------
    //  Ventana de arranque
    //
    //  Permite abrir el portal ANTES de intentar conectar a WiFi.
    //  Es lo unico que permite recuperar la sonda si las
    //  credenciales guardadas hacen fallar la conexion: en ese caso
    //  el equipo se reinicia una y otra vez y nunca llega al loop,
    //  donde se sondea el boton.
    // ------------------------------------------------------------
    bool abrirPortal = runBootWindow();

    // ------------------------------------------------------------
    //  Modo seguro
    //
    //  Si la sonda arranca varias veces seguidas sin lograr WiFi,
    //  deja de insistir y abre el portal sola. Sin esto, una clave
    //  mal tecleada deja al equipo chocando contra la misma pared en
    //  cada arranque y se ve exactamente como un cuelgue que el corte
    //  de luz no arregla.
    // ------------------------------------------------------------
    if (!abrirPortal && store.isConfigured(settings) &&
        counters.noWifiBoots >= SAFE_MODE_NO_WIFI_BOOTS) {
        Serial.printf("[BOOT] %lu arranques seguidos sin WiFi. Modo seguro.\n",
                      (unsigned long)counters.noWifiBoots);
        Serial.println("[BOOT] Abriendo portal para revisar la configuracion.");
        abrirPortal = true;
    }

    // --- Red ---
    //
    // OJO: no se llama a net.begin() si vamos a abrir el portal.
    // net.begin() pone el driver en modo estacion (lo que arranca
    // el stack de radio) y portal.begin() lo cambia a modo AP.
    // Ese cambio de modo con el driver ya corriendo es justo donde
    // la sonda se colgaba.
    if (abrirPortal || !store.isConfigured(settings)) {
        if (!store.isConfigured(settings)) {
            Serial.println("[BOOT] Sin SSID configurado. Abriendo portal.");
        }
        Serial.println("[BOOT] La sonda sigue midiendo con el portal abierto.");
        openPortal();
    } else {
        net.begin(settings);
        bool ok = net.connect(onConnectTick);

        if (portalRequested) {
            Serial.println("[BOOT] Conexion cancelada para abrir el portal.");
            openPortal();
        } else {
            // Registrar el resultado para el modo seguro. Solo se
            // cuenta cuando realmente se intento conectar.
            counters.noWifiBoots = ok ? 0 : counters.noWifiBoots + 1;
            store.saveCounters(counters);

            if (ok) {
                Serial.println("[BOOT] WiFi conectado. Arranques sin WiFi: 0");
            } else {
                Serial.printf("[BOOT] Sin WiFi. Arranques sin WiFi seguidos: %lu/%u\n",
                              (unsigned long)counters.noWifiBoots,
                              (unsigned)SAFE_MODE_NO_WIFI_BOOTS);
            }
        }
    }

    // El primer ciclo corre SIEMPRE, haya o no WiFi y este o no el
    // portal abierto. La sonda tiene que poder verificarse aunque
    // la API todavia no exista.
    state = STATE_RUNNING;
    nextUploadAt = millis();

    diag.capture(lastDiag, counters, net.rssi(), net.ip());
    refreshScreen();

    Serial.println("[BOOT] Inicializacion completa.");
    printHelp();
    watchdog_kick();
}


// ============================================================
//  LOOP
//
//  IMPORTANTE: el portal de configuracion NO frena las mediciones.
//  La sonda sigue midiendo y mostrando datos aunque este abierta,
//  y aunque no haya WiFi ni API. Una sonda que deja de medir
//  porque falta configuracion no sirve para verificarla.
// ============================================================
void loop() {
    watchdog_kick();
    unsigned long now = millis();

    handleSerial();
    handleButton(now);

    // --- Portal: se atiende en paralelo, sin frenar el ciclo ---
    if (portal.running()) {
        portal.handle();
        handlePortalResult();
    }

    // --- Ciclo de lectura y envío: corre SIEMPRE ---
    // Comparación con resta firmada: millis() se desborda a los
    // ~49.7 días y un ">=" directo dejaría de disparar el ciclo.
    if ((long)(now - nextUploadAt) >= 0) {
        runCycle();
        nextUploadAt = millis() + settings.intervalS * 1000UL;
    }

    // --- Pantalla (cada 5 s) ---
    if (now - lastScreenMs >= 5000) {
        lastScreenMs = now;
        refreshScreen();
    }

    delay(50);
}


// ============================================================
//  runCycle() — un ciclo completo de lectura y envío
// ============================================================
void runCycle() {
    Serial.println();
    Serial.println("[CICLO] Iniciando ciclo de lectura...");

    // 1. Leer sensores
    SensorReading r = sensors.readAll();
    watchdog_kick();

    if (!r.valid) {
        counters.readFail++;
        store.saveCounters(counters);
        consecutiveReadErrors++;
        Serial.println("[CICLO] Lectura invalida.");
        handleError("Lectura invalida");
        return;
    }

    lastReading = r;
    hasReading  = true;
    counters.readOk++;
    consecutiveReadErrors = 0;
    lastReadingMs = millis();

    printReading(r);

    // 2. Enviar.
    //
    // CON EL PORTAL ABIERTO NO SE TOCA LA RED. net.connect() pone el
    // driver en modo estacion (WiFi.mode(WIFI_STA)) y eso APAGA el
    // punto de acceso: el usuario se queda sin red justo mientras esta
    // cargando el formulario, y la pantalla sigue diciendo que el
    // portal esta abierto. Es un fallo de lo mas confuso.
    //
    // La medicion se hace igual: lo unico que se saltea es el envio.
    diag.capture(lastDiag, counters, net.rssi(), net.ip());

    if (portal.running()) {
        lastUploadText = "Portal abierto";
        Serial.println("[CICLO] Portal abierto: medicion hecha, sin tocar la red.");
    } else if (!net.ensureConnected()) {
        counters.uploadFail++;
        lastUploadText = "Sin WiFi";
        Serial.println("[CICLO] Sin WiFi: no se puede enviar. La medicion es valida igual.");
    } else if (uploader.upload(settings, r, lastDiag)) {
        counters.uploadOk++;
        lastUploadText = "OK";
        Serial.println("[CICLO] Envio correcto.");
    } else {
        counters.uploadFail++;
        lastUploadText = uploader.lastResultText();
        Serial.printf("[CICLO] Envio fallido (%s). No es critico: la sonda sigue midiendo.\n",
                      lastUploadText.c_str());
    }

    store.saveCounters(counters);
    watchdog_kick();

    Serial.printf("[CICLO] Fin. Estado del envio: %s\n", lastUploadText.c_str());

    refreshScreen();
}


// ------------------------------------------------------------
//  handleError()
// ------------------------------------------------------------
void handleError(const char* msg) {
    Serial.printf("[ERROR] %s (lecturas fallidas consecutivas: %u/%u)\n",
                  msg, consecutiveReadErrors, MAX_CONSECUTIVE_ERRORS);

    if (consecutiveReadErrors >= MAX_CONSECUTIVE_ERRORS) {
        Serial.println("[ERROR] Los sensores no responden. Reinicio controlado.");
        Serial.flush();
        delay(500);
        ESP.restart();
    }

    watchdog_kick();
}


// ============================================================
//  Botón BOOT
//
//  · Pulsación corta  -> alterna pantalla de diagnóstico
//  · Pulsación 3 s    -> abre el portal de configuración
// ============================================================
void handleButton(unsigned long now) {
    // Lectura física: true = botón presionado
    bool raw = (BTN_ACTIVE_LOW) ? (digitalRead(BTN_BOOT) == LOW)
                                : (digitalRead(BTN_BOOT) == HIGH);

    // Anti-rebote por tiempo
    if (raw != btn.lastRaw) {
        btn.lastChangeMs = now;
        btn.lastRaw      = raw;
    }
    if ((now - btn.lastChangeMs) < 40) return;   // aún inestable

    if (raw != btn.pressed) {
        btn.pressed = raw;

        if (raw) {
            // Recién presionado
            btn.pressedAtMs    = now;
            btn.longPressFired = false;
        } else {
            // Recién soltado: si no llegó al umbral largo, es pulsación corta
            if (!btn.longPressFired &&
                (now - btn.pressedAtMs) < BTN_LONG_PRESS_MS) {
                static bool diagView = false;
                diagView = !diagView;
                diag.capture(lastDiag, counters, net.rssi(), net.ip());
                if (diagView) display.showDiagnostics(lastDiag, net.ip(), net.rssi());
                else          refreshScreen();
            }
        }
    }

    // Pulsación larga mantenida: abrir portal una sola vez
    if (btn.pressed && !btn.longPressFired &&
        (now - btn.pressedAtMs) >= BTN_LONG_PRESS_MS) {
        btn.longPressFired = true;
        openPortal();
    }
}


// ============================================================
//  Ventana de arranque y aviso durante la conexion
// ============================================================
bool bootPressed() {
    return (BTN_ACTIVE_LOW) ? (digitalRead(BTN_BOOT) == LOW)
                            : (digitalRead(BTN_BOOT) == HIGH);
}


// Devuelve true si el usuario pidio abrir el portal.
bool runBootWindow() {
    Serial.printf("[BOOT] Ventana de configuracion: %u s. "
                  "Mantener BOOT para abrir el portal.\n",
                  (unsigned)(BOOT_WINDOW_MS / 1000));

    unsigned long start    = millis();
    unsigned long lastDraw = 0;
    bool fullDraw = true;

    while (millis() - start < BOOT_WINDOW_MS) {
        watchdog_kick();

        if (bootPressed()) {
            Serial.println("[BOOT] Boton BOOT detectado. Abriendo portal.");
            return true;
        }

        unsigned long now = millis();
        if (now - lastDraw >= 150) {
            lastDraw = now;
            display.showBootWindow(BOOT_WINDOW_MS - (now - start),
                                   settings.deviceId, fullDraw);
            fullDraw = false;
        }
        delay(20);
    }
    return false;
}


// Se llama mientras se espera a WiFi. Muestra avance y sondea el
// boton. Devuelve false para cancelar la conexion.
bool onConnectTick(uint8_t attempt, uint8_t maxAttempts, uint32_t elapsedMs) {
    watchdog_kick();

    display.showConnecting(net.ssid(), attempt, maxAttempts,
                           elapsedMs / 1000UL);

    if (bootPressed()) {
        portalRequested = true;
        return false;
    }
    return true;
}


// ============================================================
//  Portal de configuración
// ============================================================
void openPortal() {
    if (portal.running()) return;

    diag.capture(lastDiag, counters, net.rssi(), net.ip());
    portal.begin(settings, lastDiag);
    refreshScreen();
}


void handlePortalResult() {
    if (portal.hasNewSettings()) {
        settings = portal.result();
        store.save(settings);
        Serial.println("[PORTAL] Configuracion guardada. Reiniciando...");

        // Esperar antes de cortar el socket: si no, la respuesta HTTP
        // no llega al navegador y parece que se hubiera colgado. Con
        // 1,5 s a veces no alcanzaba y el usuario veia la red caerse
        // sin saber que se habia guardado.
        delay(4000);

        portal.stop();
        delay(300);
        ESP.restart();
    }

    if (portal.wantsFactoryReset()) {
        Serial.println("[PORTAL] Restaurando valores de fabrica...");
        store.factoryReset();
        delay(1500);
        portal.stop();
        delay(300);
        ESP.restart();
    }

    if (portal.wantsReboot()) {
        Serial.println("[PORTAL] Reiniciando por pedido del usuario...");
        delay(1500);
        portal.stop();
        delay(300);
        ESP.restart();
    }

    // Cerrar el portal NO reinicia ni detiene las mediciones: la
    // sonda simplemente vuelve a la pantalla de lecturas.
    if (portal.wantsClose()) {
        Serial.println("[PORTAL] Portal cerrado. La sonda sigue midiendo.");
        portal.stop();
        refreshScreen();
    }
}


// ============================================================
//  Pantalla
// ============================================================
void refreshScreen() {
    diag.capture(lastDiag, counters, net.rssi(), net.ip());

    // Mantener al dia lo que muestra el portal, tanto si la pantalla
    // esta encendida como si no: /status tiene que ver las lecturas.
    portal.updateDiag(lastDiag);
    portal.updateReading(lastReading, hasReading);

    if (!settings.displayEnabled) return;

    // También con resta firmada, por el mismo motivo de desborde.
    unsigned long untilNext = nextUploadAt - millis();
    uint32_t remaining = ((long)untilNext > 0)
                       ? (uint32_t)(untilNext / 1000UL)
                       : 0;

    // Con el portal abierto se muestran AMBAS cosas: los datos de
    // conexion para poder configurar, y las lecturas en vivo para
    // poder verificar que los sensores funcionan.
    if (portal.running()) {
        display.showPortal(portal.apSsid(), portal.apIP().toString(),
                           lastReading, hasReading, lastDiag, remaining);
        return;
    }

    display.showReading(lastReading, lastDiag, net.isConnected(),
                        lastUploadText, remaining);
}


// ============================================================
//  Comandos por puerto serie
// ============================================================
void printHelp() {
    Serial.println();
    Serial.println("  Comandos serie:");
    Serial.println("    t  autotest de sensores");
    Serial.println("    i  informe de diagnostico");
    Serial.println("    p  abrir portal de configuracion");
    Serial.println("    r  reiniciar");
    Serial.println("    f  restaurar valores de fabrica");
    Serial.println();
}


void printReading(const SensorReading &r) {
    Serial.println("[CICLO] Lectura:");
    for (uint8_t i = 0; i < 3; i++) {
        Serial.printf("   Estrato %-5s T=%6.2f C  H=%5.2f %%\n",
                      SensorManager::estratoName(i), r.temp[i], r.hum[i]);
    }
    Serial.printf("   Luz: %lu lux | compuesta(CH0)=%u | infrarroja(CH1)=%u\n",
                  (unsigned long)r.lux, r.full, r.ir);
    if (r.saturated) {
        Serial.printf("   [AVISO] sensor de luz saturado (rango: ganancia %s, integracion %u)\n",
                      r.gainUsed ? "16x" : "1x", r.integUsed);
    }
}


void printDiagReport() {
    diag.capture(lastDiag, counters, net.rssi(), net.ip());
    Serial.println();
    Serial.println("=============== DIAGNOSTICO ===============");
    Serial.printf("  Firmware        : %s v%s\n", FW_NAME, FW_VERSION);
    Serial.printf("  Device ID       : %s\n", settings.deviceId.c_str());
    Serial.printf("  Uptime          : %lu s\n", (unsigned long)lastDiag.uptimeS);
    Serial.printf("  Reset           : %s (%s)\n",
                  resetReasonText(lastDiag.resetReason),
                  resetReasonLongText(lastDiag.resetReason));
    Serial.println("  --- Contadores persistentes ---");
    Serial.printf("  Arranques totales : %lu\n", (unsigned long)lastDiag.bootTotal);
    Serial.printf("  Cortes de luz     : %lu\n", (unsigned long)lastDiag.powerOn);
    Serial.printf("  Brownout          : %lu\n", (unsigned long)lastDiag.brownout);
    Serial.printf("  Reinicios SW      : %lu\n", (unsigned long)lastDiag.swReset);
    Serial.printf("  Cuelgues (panic)  : %lu\n", (unsigned long)lastDiag.crashPanic);
    Serial.printf("  Cuelgues (WDT)    : %lu\n", (unsigned long)lastDiag.wdtReset);
    Serial.printf("  Otros             : %lu\n", (unsigned long)lastDiag.unknownReset);
    Serial.println("  --- Operacion ---");
    Serial.printf("  Lecturas OK/fallo : %lu / %lu\n",
                  (unsigned long)lastDiag.readOk, (unsigned long)lastDiag.readFail);
    Serial.printf("  Envios OK/fallo   : %lu / %lu\n",
                  (unsigned long)lastDiag.uploadOk, (unsigned long)lastDiag.uploadFail);
    Serial.println("  --- Sistema ---");
    Serial.printf("  Heap libre        : %lu (min %lu, bloque %lu)\n",
                  (unsigned long)lastDiag.freeHeap,
                  (unsigned long)lastDiag.minFreeHeap,
                  (unsigned long)lastDiag.maxAllocBlock);
    Serial.printf("  WiFi              : %s  IP %s  RSSI %ld dBm\n",
                  net.isConnected() ? "conectado" : "desconectado",
                  net.ip().c_str(), (long)net.rssi());
    Serial.printf("  Intervalo         : %lu s\n", (unsigned long)settings.intervalS);
    Serial.println("===========================================");
    Serial.println();
}


void handleSerial() {
    while (Serial.available()) {
        char c = Serial.read();
        switch (c) {
            case 't': case 'T':
                sensors.selfTest();
                break;

            case 'i': case 'I':
                printDiagReport();
                break;

            case 'p': case 'P':
                openPortal();
                break;

            case 'r': case 'R':
                Serial.println("[SERIE] Reiniciando...");
                Serial.flush();
                delay(200);
                ESP.restart();
                break;

            case 'f': case 'F':
                Serial.println("[SERIE] Restaurando valores de fabrica...");
                store.factoryReset();
                Serial.flush();
                delay(200);
                ESP.restart();
                break;

            case '\n': case '\r': case ' ':
                break;

            default:
                printHelp();
                break;
        }
    }
}
