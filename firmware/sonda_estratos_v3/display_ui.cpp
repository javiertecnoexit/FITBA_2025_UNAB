#include "display_ui.h"
#include "watchdog.h"

// La configuración del panel se inyecta desde tft_setup.h ANTES de
// incluir TFT_eSPI. Eso define USER_SETUP_LOADED y evita que la
// librería use su propio User_Setup.h: no hay que copiar nada a la
// carpeta de la librería ni pisar la config de otros proyectos.
#include "tft_setup.h"
#include <TFT_eSPI.h>

// ============================================================
//  DISPLAY_UI.CPP
// ============================================================

static TFT_eSPI s_tft;


// ------------------------------------------------------------
bool DisplayUI::begin(bool enabled) {
    _enabled = enabled;

    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, enabled ? HIGH : LOW);

    if (!enabled) {
        Serial.println("[PANT] Pantalla deshabilitada por configuracion.");
        return true;
    }

    Serial.println("[PANT] Iniciando pantalla...");
    s_tft.init();
    s_tft.setRotation(0);
    s_tft.fillScreen(COLOR_BLACK);
    Serial.println("[PANT] Pantalla lista.");
    return true;
}


void DisplayUI::setBacklight(bool on) {
    digitalWrite(TFT_BL, (on && _enabled) ? HIGH : LOW);
}


// ------------------------------------------------------------
//  Cabecera y pie comunes
// ------------------------------------------------------------
void DisplayUI::_header(const String &left, const String &right) {
    s_tft.fillRect(0, 0, SCREEN_WIDTH, 26, COLOR_BLUE);
    s_tft.setTextDatum(ML_DATUM);
    s_tft.setTextColor(COLOR_WHITE, COLOR_BLUE);
    s_tft.drawString(left, 8, 13, 2);
    s_tft.setTextDatum(MR_DATUM);
    s_tft.drawString(right, SCREEN_WIDTH - 8, 13, 2);
}


void DisplayUI::_footer(const String &text) {
    s_tft.fillRect(0, SCREEN_HEIGHT - 22, SCREEN_WIDTH, 22, COLOR_DARKGRAY);
    s_tft.setTextDatum(MC_DATUM);
    s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_DARKGRAY);
    s_tft.drawString(text, SCREEN_WIDTH / 2, SCREEN_HEIGHT - 11, 2);
}


// ------------------------------------------------------------
//  Splash
// ------------------------------------------------------------
void DisplayUI::showSplash(const String &deviceId, const String &fwVersion) {
    if (!_enabled) return;

    s_tft.fillScreen(COLOR_BLACK);

    s_tft.setTextDatum(MC_DATUM);
    s_tft.setTextColor(COLOR_CYAN, COLOR_BLACK);
    s_tft.drawString("SONDA", SCREEN_WIDTH / 2, 70, 6);
    s_tft.drawString("3 ESTRATOS", SCREEN_WIDTH / 2, 112, 4);

    s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
    s_tft.drawString("v" + fwVersion, SCREEN_WIDTH / 2, 160, 2);
    s_tft.drawString(deviceId, SCREEN_WIDTH / 2, 186, 2);
}


// ------------------------------------------------------------
//  Pantalla principal de lecturas
//
//  Layout 240x240:
//    0..26    cabecera (ID + WiFi)
//    30..130  tres filas de estratos
//    134..196 bloque de luz
//    218..240 pie (próximo envío)
// ------------------------------------------------------------
void DisplayUI::showReading(const SensorReading &r,
                            const Diag &d,
                            bool wifiOk,
                            const String &lastUpload,
                            uint32_t nextUploadInS) {
    if (!_enabled) return;
    watchdog_kick();

    s_tft.fillScreen(COLOR_BLACK);

    // --- Cabecera ---
    // Se evita el ternario entre String y const char*: es ambiguo.
    String right;
    if (wifiOk) right = String("WiFi ") + String(d.rssi);
    else        right = "Sin WiFi";
    _header(d.fwVersion + " · " + String(d.bootTotal), right);

    // --- Tres estratos ---
    static const char* NAMES[3] = { "ALTO", "MEDIO", "BAJO" };
    static const uint16_t COLORS[3] = { COLOR_ORANGE, COLOR_CYAN, COLOR_GREEN };

    for (uint8_t i = 0; i < 3; i++) {
        int y = 40 + (int)i * 32;

        s_tft.setTextDatum(ML_DATUM);
        s_tft.setTextColor(COLORS[i], COLOR_BLACK);
        s_tft.drawString(NAMES[i], 10, y + 8, 2);

        // Temperatura — número grande
        s_tft.setTextDatum(MR_DATUM);
        s_tft.setTextColor(COLOR_WHITE, COLOR_BLACK);
        s_tft.drawString(String(r.temp[i], 1) + "C", 172, y + 4, 4);

        // Humedad
        s_tft.setTextDatum(MR_DATUM);
        s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
        s_tft.drawString(String(r.hum[i], 0) + "%", 232, y + 8, 2);
    }

    // --- Separador ---
    s_tft.drawFastHLine(10, 136, SCREEN_WIDTH - 20, COLOR_DARKGRAY);

    // --- Luz ---
    s_tft.setTextDatum(ML_DATUM);
    s_tft.setTextColor(COLOR_YELLOW, COLOR_BLACK);
    s_tft.drawString("LUZ", 10, 152, 2);

    s_tft.setTextDatum(MR_DATUM);
    s_tft.setTextColor(COLOR_YELLOW, COLOR_BLACK);
    s_tft.drawString(String(r.lux) + " lx", 232, 148, 4);

    s_tft.setTextDatum(ML_DATUM);
    s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
    s_tft.drawString("compuesta " + String(r.full), 10, 178, 2);
    s_tft.drawString("infrarroja " + String(r.ir), 130, 178, 2);

    if (r.saturated) {
        s_tft.setTextColor(COLOR_RED, COLOR_BLACK);
        s_tft.drawString("SENSOR SATURADO", 10, 198, 2);
    }

    // --- Pie ---
    String foot;
    if (nextUploadInS == 0) {
        foot = "Enviando...";
    } else if (nextUploadInS >= 60) {
        foot = "Proximo envio en " + String(nextUploadInS / 60) + " min";
    } else {
        foot = "Proximo envio en " + String(nextUploadInS) + " s";
    }
    _footer(foot);
}


// ------------------------------------------------------------
//  Diagnóstico
// ------------------------------------------------------------
void DisplayUI::showDiagnostics(const Diag &d, const String &ip, int32_t rssi) {
    if (!_enabled) return;
    watchdog_kick();

    s_tft.fillScreen(COLOR_BLACK);
    _header("DIAGNOSTICO", "v" + d.fwVersion);

    int y = 36;
    auto line = [&](const char* k, const String &v, uint16_t col) {
        s_tft.setTextDatum(ML_DATUM);
        s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
        s_tft.drawString(k, 10, y, 2);
        s_tft.setTextDatum(MR_DATUM);
        s_tft.setTextColor(col, COLOR_BLACK);
        s_tft.drawString(v, 232, y, 2);
        y += 21;
    };

    line("Uptime",  String(d.uptimeS / 3600) + "h " + String((d.uptimeS / 60) % 60) + "m", COLOR_WHITE);
    line("Reset",   String(resetReasonText(d.resetReason)),
         (d.resetReason == 1 || d.resetReason == 9) ? COLOR_RED : COLOR_GREEN);
    line("Boots",   String(d.bootTotal), COLOR_WHITE);
    line("Cortes luz", String(d.powerOn), COLOR_RED);
    line("Brownout",   String(d.brownout), COLOR_RED);
    line("Cuelgues",   String(d.crashPanic + d.wdtReset),
         (d.crashPanic + d.wdtReset) > 0 ? COLOR_RED : COLOR_GREEN);
    line("Heap",    String(d.freeHeap / 1024) + " KB", COLOR_WHITE);
    line("Lecturas", String(d.readOk) + " ok / " + String(d.readFail) + " err",
         d.readFail > 0 ? COLOR_YELLOW : COLOR_GREEN);
    line("Envios",  String(d.uploadOk) + " ok / " + String(d.uploadFail) + " err",
         d.uploadFail > 0 ? COLOR_YELLOW : COLOR_GREEN);
    line("WiFi",    String(rssi) + " dBm", COLOR_WHITE);
    line("IP",      ip, COLOR_WHITE);

    _footer("Mantener BOOT 3s: portal de config");
}


// ------------------------------------------------------------
//  Conexion a WiFi en curso
// ------------------------------------------------------------
void DisplayUI::showConnecting(const String &ssid, uint8_t attempt,
                               uint8_t maxAttempts, uint32_t elapsedS) {
    if (!_enabled) return;
    watchdog_kick();

    s_tft.fillScreen(COLOR_BLACK);
    _header("CONECTANDO", String(attempt) + "/" + String(maxAttempts));

    s_tft.setTextDatum(MC_DATUM);
    s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
    s_tft.drawString("Conectando a la red", SCREEN_WIDTH / 2, 66, 2);

    s_tft.setTextColor(COLOR_WHITE, COLOR_BLACK);
    s_tft.drawString(ssid, SCREEN_WIDTH / 2, 96, 4);

    // Barra de avance: los puntos avanzan para que se vea actividad
    s_tft.setTextColor(COLOR_CYAN, COLOR_BLACK);
    String dots;
    uint8_t n = (uint8_t)((elapsedS / 2) % 4);
    for (uint8_t i = 0; i < n; i++) dots += ".";
    s_tft.drawString(dots, SCREEN_WIDTH / 2, 138, 4);

    s_tft.setTextColor(COLOR_DARKGRAY, COLOR_BLACK);
    s_tft.drawString("Intento " + String(attempt) + " de " + String(maxAttempts),
                     SCREEN_WIDTH / 2, 172, 2);
    s_tft.drawString("Espera maxima: " + String(elapsedS) + " s",
                     SCREEN_WIDTH / 2, 192, 2);

    _footer("BOOT 3s: abrir configuracion");
}


// ------------------------------------------------------------
//  Ventana de arranque
// ------------------------------------------------------------
void DisplayUI::showBootWindow(uint32_t remainingMs, const String &deviceId,
                               bool fullDraw) {
    if (!_enabled) return;
    watchdog_kick();

    if (fullDraw) {
        s_tft.fillScreen(COLOR_BLACK);

        s_tft.setTextDatum(MC_DATUM);
        s_tft.setTextColor(COLOR_CYAN, COLOR_BLACK);
        s_tft.drawString("SONDA", SCREEN_WIDTH / 2, 56, 6);
        s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
        s_tft.drawString("3 ESTRATOS", SCREEN_WIDTH / 2, 92, 2);
        s_tft.drawString(deviceId, SCREEN_WIDTH / 2, 118, 2);

        s_tft.setTextColor(COLOR_YELLOW, COLOR_BLACK);
        s_tft.drawString("Mantener BOOT para configurar", SCREEN_WIDTH / 2, 156, 2);

        s_tft.drawRect(30, 198, SCREEN_WIDTH - 60, 12, COLOR_DARKGRAY);
    }

    // Solo la zona que cambia: contador y barra
    s_tft.fillRect(31, 199, SCREEN_WIDTH - 62, 10, COLOR_BLACK);
    uint8_t secs = (uint8_t)((remainingMs + 999) / 1000);
    int barW = SCREEN_WIDTH - 62;
    int filled = (int)((int64_t)barW * remainingMs / BOOT_WINDOW_MS);
    if (filled > 0) s_tft.fillRect(31, 199, filled, 10, COLOR_CYAN);

    s_tft.fillRect(90, 172, 60, 18, COLOR_BLACK);
    s_tft.setTextDatum(MC_DATUM);
    s_tft.setTextColor(COLOR_DARKGRAY, COLOR_BLACK);
    s_tft.drawString(String(secs) + " s", SCREEN_WIDTH / 2, 182, 2);
}


// ------------------------------------------------------------
//  Portal abierto
//
//  Muestra DOS cosas a la vez, a proposito:
//    · los datos de la red para poder configurar
//    · las lecturas en vivo para poder VERIFICAR la sonda
//
//  Una pantalla que solo diga "portal abierto" no sirve para
//  comprobar que los sensores funcionan.
// ------------------------------------------------------------
void DisplayUI::showPortal(const String &apSsid, const String &apIp,
                           const SensorReading &r, bool hasReading,
                           const Diag &d, uint32_t nextInS) {
    if (!_enabled) return;
    watchdog_kick();

    s_tft.fillScreen(COLOR_BLACK);
    _header("CONFIGURACION", "PORTAL");

    // --- Datos de conexion ---
    s_tft.setTextDatum(MC_DATUM);
    s_tft.setTextColor(COLOR_YELLOW, COLOR_BLACK);
    s_tft.drawString("Red: " + apSsid, SCREEN_WIDTH / 2, 38, 2);

    s_tft.setTextColor(COLOR_CYAN, COLOR_BLACK);
    s_tft.drawString("http://" + apIp + "/", SCREEN_WIDTH / 2, 56, 2);

    s_tft.drawFastHLine(10, 68, SCREEN_WIDTH - 20, COLOR_DARKGRAY);

    // --- Lecturas en vivo ---
    s_tft.setTextDatum(ML_DATUM);
    s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
    s_tft.drawString("LECTURAS EN VIVO", 10, 78, 2);

    static const char* NAMES[3] = { "ALTO", "MEDIO", "BAJO" };
    static const uint16_t COLORS[3] = { COLOR_ORANGE, COLOR_CYAN, COLOR_GREEN };

    for (uint8_t i = 0; i < 3; i++) {
        int y = 98 + (int)i * 22;

        s_tft.setTextDatum(ML_DATUM);
        s_tft.setTextColor(COLORS[i], COLOR_BLACK);
        s_tft.drawString(NAMES[i], 10, y, 2);

        s_tft.setTextDatum(MR_DATUM);
        s_tft.setTextColor(COLOR_WHITE, COLOR_BLACK);
        s_tft.drawString(String(r.temp[i], 1) + "C", 172, y, 2);

        s_tft.setTextDatum(MR_DATUM);
        s_tft.setTextColor(COLOR_LIGHTGRAY, COLOR_BLACK);
        s_tft.drawString(String(r.hum[i], 0) + "%", 232, y, 2);
    }

    s_tft.drawFastHLine(10, 164, SCREEN_WIDTH - 20, COLOR_DARKGRAY);

    // --- Luz ---
    s_tft.setTextDatum(ML_DATUM);
    s_tft.setTextColor(COLOR_YELLOW, COLOR_BLACK);
    s_tft.drawString("LUZ", 10, 182, 2);

    s_tft.setTextDatum(MR_DATUM);
    s_tft.setTextColor(COLOR_YELLOW, COLOR_BLACK);
    s_tft.drawString(String(r.lux) + " lx", 232, 178, 4);

    s_tft.setTextDatum(ML_DATUM);
    s_tft.setTextColor(COLOR_DARKGRAY, COLOR_BLACK);
    s_tft.drawString("comp " + String(r.full) + "  ir " + String(r.ir), 10, 200, 2);

    // --- Cierre del portal ---
    s_tft.setTextDatum(MR_DATUM);
    s_tft.setTextColor(COLOR_DARKGRAY, COLOR_BLACK);
    s_tft.drawString("cerrar: /close", 232, 200, 2);

    // --- Pie ---
    String foot;
    if (!hasReading)        foot = "Muestreando...";
    else if (nextInS == 0)  foot = "Leyendo ahora...";
    else if (nextInS >= 60) foot = "Proxima lectura en " + String(nextInS / 60) + " min";
    else                    foot = "Proxima lectura en " + String(nextInS) + " s";
    _footer(foot);
}
