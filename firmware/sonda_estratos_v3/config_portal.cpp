#include "config_portal.h"
#include "config.h"
#include "watchdog.h"
#include "net_wifi.h"

#include <WiFi.h>


// ============================================================
//  CONFIG_PORTAL.CPP
//
//  Nota sobre las cadenas: se usan literales simples y no F()
//  en las concatenaciones.  "F("x") + String(y)"  exige dos
//  conversiones de usuario seguidas y no compila en todos los
//  cores de Arduino.  El ESP32 tiene RAM de sobra para esto.
// ============================================================


// ------------------------------------------------------------
bool ConfigPortal::begin(const Settings &incoming, const Diag &diag) {
    _result    = incoming;
    _diag      = diag;
    _saved     = false;
    _reboot    = false;
    _factory   = false;
    _close     = false;
    _apSsid    = String("SONDA-") + incoming.deviceId;
    _startedAt = millis();

    // Transicion limpia hacia modo AP.
    //
    // Esencial: si el driver WiFi ya estaba corriendo en modo
    // estacion, cambiarlo a AP "en caliente" puede bloquear el CPU
    // y disparar el watchdog de interrupcion (TG1WDT_SYS_RESET).
    // Ese era el cuelgue original de la sonda. Se apaga primero y
    // recien ahi se levanta el AP.
    WiFi.persistent(false);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(100);
    WiFi.mode(WIFI_AP);
    // Bajar la potencia ANTES de levantar el AP: el encendido del
    // radio es el momento en el que el pico de consumo tira abajo la
    // alimentacion y dispara el brownout.
    wifiApplyTxPower();

    // Red abierta a proposito: es una red temporal de servicio,
    // solo existe mientras el portal esta abierto.
    if (!WiFi.softAP(_apSsid.c_str())) {
        Serial.println("[PORTAL] No se pudo crear el AP.");
        return false;
    }

    // Reaplicar la potencia: el driver recien queda operativo despues
    // de levantar el AP, y antes devuelve error al fijarla. Bajarla
    // reduce el pico de consumo y da margen con fuentes justas.
    wifiApplyTxPower();

    _apIp = WiFi.softAPIP();

    // DNS con respuesta wildcard => captive portal real
    _dns.start(53, "*", _apIp);

    _server.on("/",        HTTP_GET,  [this]() { _handleRoot(); });
    _server.on("/status",  HTTP_GET,  [this]() { _handleStatus(); });
    _server.on("/save",    HTTP_POST, [this]() { _handleSave(); });
    _server.on("/factory", HTTP_GET,  [this]() { _handleFactory(); });
    _server.on("/reboot",  HTTP_GET,  [this]() { _handleReboot(); });
    _server.on("/close",   HTTP_GET,  [this]() { _handleClose(); });
    _server.onNotFound([this]() { _handleNotFound(); });

    _server.begin();

    _running = true;

    Serial.println();
    Serial.println("==============================================");
    Serial.println("  PORTAL DE CONFIGURACION ABIERTO");
    Serial.printf("  Red WiFi : %s (sin clave)\n", _apSsid.c_str());
    Serial.printf("  URL      : http://%s/\n", _apIp.toString().c_str());
    Serial.println("  Conectate con el celular y configura todo.");
    Serial.println("==============================================");
    Serial.println();

    return true;
}


void ConfigPortal::handle() {
    if (!_running) return;
    watchdog_kick();
    _dns.processNextRequest();
    _server.handleClient();
    watchdog_kick();

    // Cierre automatico de seguridad: si nadie lo usa, el portal no
    // puede dejar a la sonda atrapada para siempre. El equipo sigue
    // midiendo igual, pero vuelve a la pantalla de lecturas.
    //
    // El temporizador se reinicia con cada peticion: alguien que esta
    // cargando el formulario con calma no debe ser expulsado a mitad.
    if (!_close && (millis() - _startedAt) >= PORTAL_AUTO_CLOSE_MS) {
        Serial.println("[PORTAL] Sin actividad, cierre automatico.");
        _close = true;
    }
}


// Marca actividad del usuario: reinicia el temporizador de cierre.
void ConfigPortal::_touch() {
    _startedAt = millis();
}


void ConfigPortal::stop() {
    if (!_running) return;
    _server.stop();
    _dns.stop();
    WiFi.softAPdisconnect(true);
    // Transicion limpia, igual que al abrir. No se fuerza modo
    // estacion: si la sonda no tiene WiFi configurado, quedar en
    // STA al pedo solo consume.
    WiFi.mode(WIFI_OFF);
    _running = false;
    Serial.println("[PORTAL] Portal cerrado.");
}


// ------------------------------------------------------------
//  Escape de HTML
//
//  Se arma cada entidad en dos piezas para no depender de que el
//  texto fuente contenga la secuencia literal.
// ------------------------------------------------------------
String ConfigPortal::_escape(const String &s) {
    String out;
    out.reserve(s.length() + 8);
    for (unsigned i = 0; i < s.length(); i++) {
        char c = s[i];
        switch (c) {
            case '&':  out += '&'; out += "amp;";  break;
            case '<':  out += '&'; out += "lt;";   break;
            case '>':  out += '&'; out += "gt;";   break;
            case '"':  out += '&'; out += "quot;"; break;
            case '\'': out += '&'; out += "#39;";  break;
            default:   out += c;
        }
    }
    return out;
}


// ------------------------------------------------------------
//  Plantilla de página
// ------------------------------------------------------------
String ConfigPortal::_htmlPage(const String &title, const String &body) {
    String h;
    h.reserve(body.length() + 800);

    h += "<!DOCTYPE html><html lang=\"es\"><head><meta charset=\"utf-8\">";
    h += "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">";
    h += "<title>";
    h += title;
    h += "</title><style>";
    h += "body{font-family:system-ui,sans-serif;margin:0;background:#0f172a;color:#e2e8f0}";
    h += ".w{max-width:640px;margin:0 auto;padding:18px}";
    h += "h1{font-size:20px;margin:0 0 4px}";
    h += "h2{font-size:15px;margin:22px 0 8px;color:#38bdf8;"
         "border-bottom:1px solid #1e293b;padding-bottom:5px}";
    h += "label{display:block;font-size:12px;color:#94a3b8;margin:12px 0 4px}";
    h += "input,select{width:100%;padding:9px;border:1px solid #334155;"
         "border-radius:7px;background:#1e293b;color:#f1f5f9;font-size:14px;box-sizing:border-box}";
    h += ".b{display:inline-block;padding:11px 18px;border:0;border-radius:7px;"
         "font-size:14px;font-weight:600;cursor:pointer;text-decoration:none;margin:8px 6px 0 0}";
    h += ".g{background:#16a34a;color:#fff}.r{background:#dc2626;color:#fff}";
    h += ".y{background:#ca8a04;color:#fff}.n{background:#334155;color:#e2e8f0}";
    h += "table{width:100%;border-collapse:collapse;font-size:13px}";
    h += "td{padding:6px 4px;border-bottom:1px solid #1e293b}";
    h += "td:first-child{color:#94a3b8;width:52%}";
    h += ".ok{color:#4ade80}.bad{color:#f87171}";
    h += ".card{background:#1e293b;border-radius:9px;padding:13px}";
    h += "</style></head><body><div class=\"w\">";
    h += body;
    h += "</div></body></html>";
    return h;
}


// ------------------------------------------------------------
//  Página principal — formulario
// ------------------------------------------------------------
String ConfigPortal::_htmlForm() const {
    String b;
    b.reserve(4200);

    b += "<h1>Sonda tres estratos</h1>";
    b += "<div class=\"card\" style=\"font-size:13px;color:#94a3b8\">";
    b += "Firmware ";
    b += FW_VERSION;
    b += " · ID actual: <b style=\"color:#e2e8f0\">";
    b += _escape(_result.deviceId);
    b += "</b></div>";

    // --- Red ---
    //
    // El <form> agrupa TODOS los campos. Sin esta etiqueta el boton
    // "Guardar" no envia nada: no habria formulario que postear.
    b += "<form id=\"cfg\" method=\"post\" action=\"/save\">";
    b += "<h2>Red WiFi</h2>";
    b += "<label>Nombre de la red (SSID)</label>";
    b += "<input name=\"ssid\" value=\"";
    b += _escape(_result.wifiSsid);
    b += "\">";
    b += "<label>Contrasena</label>";
    b += "<input name=\"pass\" type=\"password\" value=\"";
    b += _escape(_result.wifiPass);
    b += "\">";

    // --- Dispositivo / API ---
    b += "<h2>Dispositivo y API</h2>";
    b += "<label>ID del dispositivo</label>";
    b += "<input name=\"devid\" value=\"";
    b += _escape(_result.deviceId);
    b += "\">";
    b += "<label>URL de la API (POST JSON)</label>";
    b += "<input name=\"url\" value=\"";
    b += _escape(_result.apiUrl);
    b += "\">";
    b += "<label>API key</label>";
    b += "<input name=\"key\" value=\"";
    b += _escape(_result.apiKey);
    b += "\">";

    // --- Frecuencia ---
    b += "<h2>Frecuencia</h2>";
    b += "<label>Segundos entre lecturas y envios (10 a 86400)</label>";
    b += "<input name=\"interval\" type=\"number\" min=\"10\" max=\"86400\" value=\"";
    b += String(_result.intervalS);
    b += "\">";
    b += "<div class=\"card\" style=\"font-size:12px;color:#94a3b8;margin-top:8px\">";
    b += "Actualmente: ";
    if (_result.intervalS >= 3600 && (_result.intervalS % 3600) == 0) {
        b += String(_result.intervalS / 3600);
        b += " h";
    } else if (_result.intervalS >= 60) {
        b += String(_result.intervalS / 60);
        b += " min";
    } else {
        b += String(_result.intervalS);
        b += " s";
    }
    b += "</div>";

    // --- Calibracion de luz ---
    b += "<h2>Calibracion del sensor de luz</h2>";

    b += "<label>Ganancia</label><select name=\"gain\">";
    b += "<option value=\"0\"";
    if (_result.tslGain == 0) b += " selected";
    b += ">1x (ambientes muy luminosos)</option>";
    b += "<option value=\"1\"";
    if (_result.tslGain == 1) b += " selected";
    b += ">16x (luz normal / interior)</option>";
    b += "</select>";

    b += "<label>Tiempo de integracion</label><select name=\"integ\">";
    b += "<option value=\"0\"";
    if (_result.tslIntegration == 0) b += " selected";
    b += ">13.7 ms (mas rapido, mas ruido)</option>";
    b += "<option value=\"1\"";
    if (_result.tslIntegration == 1) b += " selected";
    b += ">101 ms (recomendado)</option>";
    b += "<option value=\"2\"";
    if (_result.tslIntegration == 2) b += " selected";
    b += ">402 ms (mas preciso, mas lento)</option>";
    b += "</select>";

    b += "<label>Factor de correccion de lux (1.0 = sin correccion)</label>";
    b += "<input name=\"luxscale\" type=\"number\" step=\"0.01\" min=\"0.01\" max=\"1000\" value=\"";
    b += String(_result.luxScale, 3);
    b += "\">";
    b += "<div class=\"card\" style=\"font-size:12px;color:#94a3b8;margin-top:8px\">";
    b += "Si la sonda subestima o sobreestima la luz frente a un luxometro de ";
    b += "referencia, ajusta este factor. El valor de lux se multiplica por el ";
    b += "antes de enviarse.</div>";

    // --- Pantalla ---
    b += "<h2>Pantalla</h2>";
    b += "<label>Estado</label><select name=\"disp\">";
    b += "<option value=\"1\"";
    if (_result.displayEnabled) b += " selected";
    b += ">Encendida</option>";
    b += "<option value=\"0\"";
    if (!_result.displayEnabled) b += " selected";
    b += ">Apagada</option>";
    b += "</select>";

    b += "</form>";

    // --- Acciones ---
    b += "<h2>Acciones</h2>";
    b += "<button class=\"b g\" type=\"submit\" form=\"cfg\">Guardar y aplicar</button>";
    b += "<a class=\"b y\" href=\"/status\">Ver diagnostico</a>";
    b += "<a class=\"b n\" href=\"/close\">Cerrar portal</a>";
    b += "<a class=\"b r\" href=\"/factory\" "
         "onclick=\"return confirm('Borrar toda la configuracion y los contadores?')\">"
         "Restaurar de fabrica</a>";
    b += "<a class=\"b n\" href=\"/reboot\">Reiniciar</a>";

    b += "<div class=\"card\" style=\"font-size:12px;color:#94a3b8;margin-top:14px\">"
         "Cerrar el portal no apaga la sonda: sigue midiendo y muestra las "
         "lecturas en pantalla. Para configurar de nuevo, mantener el boton "
         "BOOT 3 segundos.</div>";

    return b;
}


// ------------------------------------------------------------
//  Página de diagnóstico
//
//  Un lambda no admite argumentos por defecto: se definen dos,
//  uno con clase de color y otro sin ella.
// ------------------------------------------------------------
String ConfigPortal::_htmlStatus() const {
    String b;
    b.reserve(2400);

    b += "<h1>Diagnostico</h1>";

    String acc;
    auto rowC = [&acc](const char* k, const String &v, const char* cls) {
        acc += "<tr><td>";
        acc += k;
        acc += "</td><td class=\"";
        acc += cls;
        acc += "\">";
        acc += v;
        acc += "</td></tr>";
    };
    auto row = [&rowC](const char* k, const String &v) { rowC(k, v, ""); };

    // --- Lecturas actuales ---
    // Lo primero que se quiere saber con el portal abierto es si los
    // sensores estan midiendo. Sin esto habria que abrir el monitor
    // serie para comprobarlo.
    b += "<h2>Lecturas actuales</h2><div class=\"card\"><table>";
    if (_hasReading) {
        rowC("Estrato ALTO",
             String(_reading.temp[0], 1) + " C   " + String(_reading.hum[0], 1) + " %", "ok");
        rowC("Estrato MEDIO",
             String(_reading.temp[1], 1) + " C   " + String(_reading.hum[1], 1) + " %", "ok");
        rowC("Estrato BAJO",
             String(_reading.temp[2], 1) + " C   " + String(_reading.hum[2], 1) + " %", "ok");
        row("Luminosidad",     String(_reading.lux) + " lux");
        row("Compuesta (CH0)", String(_reading.full));
        row("Infrarroja (CH1)", String(_reading.ir));
        rowC("Sensor de luz", _reading.saturated ? "SATURADO" : "normal",
             _reading.saturated ? "bad" : "ok");
    } else {
        rowC("Estado", "Sin lecturas todavia", "bad");
    }
    b += acc;
    acc = "";
    b += "</table></div>";

    // --- Sistema ---
    b += "<h2>Sistema</h2><div class=\"card\"><table>";
    row("Firmware", String(FW_NAME) + " v" + FW_VERSION);
    row("ID del dispositivo", _escape(_result.deviceId));
    row("Tiempo encendido",
        String(_diag.uptimeS / 3600) + " h " +
        String((_diag.uptimeS / 60) % 60) + " min");
    row("Memoria libre",      String(_diag.freeHeap) + " bytes");
    row("Memoria minima", String(_diag.minFreeHeap) + " bytes");
    row("Mayor bloque libre", String(_diag.maxAllocBlock) + " bytes");
    b += acc;
    acc = "";
    b += "</table></div>";

    // --- Ultimo arranque ---
    b += "<h2>Ultimo arranque</h2><div class=\"card\"><table>";
    rowC("Motivo", String(resetReasonText(_diag.resetReason)),
         (_diag.resetReason == 1 || _diag.resetReason == 9) ? "bad" : "");
    row("Detalle", String(resetReasonLongText(_diag.resetReason)));
    b += acc;
    acc = "";
    b += "</table></div>";

    // --- Contadores ---
    b += "<h2>Contadores persistentes</h2><div class=\"card\"><table>";
    row("Arranques totales", String(_diag.bootTotal));
    rowC("Cortes de luz", String(_diag.powerOn), "bad");
    rowC("Caidas de tension (brownout)", String(_diag.brownout), "bad");
    row("Reinicios por software", String(_diag.swReset));
    rowC("Cuelgues (panic)",   String(_diag.crashPanic), "bad");
    rowC("Cuelgues (watchdog)", String(_diag.wdtReset),  "bad");
    row("Otros motivos", String(_diag.unknownReset));
    b += acc;
    acc = "";
    b += "</table></div>";

    // --- Operacion ---
    b += "<h2>Operacion</h2><div class=\"card\"><table>";
    row("Lecturas OK",       String(_diag.readOk));
    row("Lecturas fallidas", String(_diag.readFail));
    row("Envios OK",         String(_diag.uploadOk));
    row("Envios fallidos",   String(_diag.uploadFail));
    row("WiFi", WiFi.SSID() + " · " + WiFi.localIP().toString());
    row("Senal", String(WiFi.RSSI()) + " dBm");
    b += acc;
    b += "</table></div>";

    b += "<a class=\"b n\" href=\"/\">Volver a la configuracion</a>";
    return b;
}


// ------------------------------------------------------------
//  Handlers
// ------------------------------------------------------------
void ConfigPortal::_handleRoot() {
    _touch();
    _server.send(200, "text/html", _htmlPage("Configurar sonda", _htmlForm()));
}


void ConfigPortal::_handleStatus() {
    _touch();
    _server.send(200, "text/html", _htmlPage("Diagnostico", _htmlStatus()));
}


// ------------------------------------------------------------
//  Sanitizado de las entradas del formulario
//
//  Ninguna entrada puede ser ilimitada. Dos razones concretas:
//
//    · Un campo enorme agota el heap, que ya esta comprometido
//      con el punto de acceso activo.
//    · Un SSID largo deja el portal INUTILIZABLE para siempre:
//      WiFi.softAP() falla con mas de 32 caracteres y ya no hay
//      forma de volver a configurar la sonda sin cable.
//
//  Se recortan los espacios de los extremos y se aplica un tope.
// ------------------------------------------------------------
static String clampArg(WebServer &srv, const char* name, size_t maxLen) {
    String v = srv.arg(name);
    v.trim();
    if (v.length() > maxLen) v = v.substring(0, maxLen);
    return v;
}


// Solo letras, numeros, guion y guion bajo. Sirve para el
// device_id, que ademas viaja al SSID del portal y al JSON.
static bool deviceIdValido(const String &v) {
    if (v.length() == 0 || v.length() > MAX_LEN_DEVICE_ID) return false;
    for (unsigned i = 0; i < v.length(); i++) {
        char c = v[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}


void ConfigPortal::_handleSave() {
    _touch();
    Settings s = _result;
    String avisos;

    if (_server.hasArg("ssid")) {
        s.wifiSsid = clampArg(_server, "ssid", MAX_LEN_SSID);
        if (s.wifiSsid.length() == 0) {
            avisos += "SSID vacio. Se conserva el anterior. ";
            s.wifiSsid = _result.wifiSsid;
        }
    }

    if (_server.hasArg("pass")) {
        s.wifiPass = clampArg(_server, "pass", MAX_LEN_PASS);
        // WPA2 exige 8..63 caracteres. 0 significa red abierta.
        size_t n = s.wifiPass.length();
        if (n > 0 && n < MIN_LEN_PASS) {
            avisos += "Contrasena muy corta (minimo 8). Se conserva la anterior. ";
            s.wifiPass = _result.wifiPass;
        }
    }

    if (_server.hasArg("devid")) {
        String d = clampArg(_server, "devid", MAX_LEN_DEVICE_ID);
        if (deviceIdValido(d)) {
            s.deviceId = d;
        } else {
            avisos += "ID invalido: solo letras, numeros, guion y guion bajo, "
                      "maximo " + String(MAX_LEN_DEVICE_ID) + " caracteres. "
                      "Se conserva el anterior. ";
        }
    }

    if (_server.hasArg("url")) {
        s.apiUrl = clampArg(_server, "url", MAX_LEN_URL);
        if (s.apiUrl.length() > 0 && !s.apiUrl.startsWith("http")) {
            avisos += "La URL debe empezar con http:// o https://. Se conserva la anterior. ";
            s.apiUrl = _result.apiUrl;
        }
    }

    if (_server.hasArg("key"))  s.apiKey = clampArg(_server, "key", MAX_LEN_KEY);

    if (_server.hasArg("interval")) s.intervalS = _server.arg("interval").toInt();
    if (_server.hasArg("gain"))     s.tslGain        = (uint8_t)_server.arg("gain").toInt();
    if (_server.hasArg("integ"))    s.tslIntegration = (uint8_t)_server.arg("integ").toInt();
    if (_server.hasArg("luxscale")) s.luxScale  = _server.arg("luxscale").toFloat();
    if (_server.hasArg("disp"))     s.displayEnabled = (_server.arg("disp").toInt() == 1);

    // Sanidad numerica
    if (s.deviceId.length() == 0)  s.deviceId = DEFAULT_DEVICE_ID;
    if (s.intervalS < 10)          s.intervalS = 10;
    if (s.intervalS > 86400)       s.intervalS = 86400;
    if (s.tslGain > 1)             s.tslGain = 1;
    if (s.tslIntegration > 2)      s.tslIntegration = 2;
    if (s.luxScale <= 0.0f || s.luxScale > 1000.0f) s.luxScale = 1.0f;

    _result = s;
    _saved  = true;

    String b = "<h1>Guardado</h1>";
    if (avisos.length() > 0) {
        b += "<div class=\"card\" style=\"border-left:4px solid #ca8a04\">";
        b += "<b>Atencion:</b> " + avisos + "</div>";
    }
    // Resumen de lo guardado.
    //
    // Un error de tecleo en la clave WiFi es la causa mas comun de que
    // la sonda no conecte en campo. Mostrar la cantidad de caracteres
    // permite comparar con la clave conocida y detectarlo aca, no en
    // el sitio.
    b += "<div class=\"card\" style=\"border-left:4px solid #38bdf8\">";
    b += "<b>Resumen de lo guardado</b><br><br>";
    b += "Red: <b>" + _escape(s.wifiSsid) + "</b><br>";
    b += "Clave: <b>" + String(s.wifiPass.length()) + " caracteres</b>";
    if (s.wifiPass.length() == 0) b += " (red abierta)";
    b += "<br>";
    b += "ID del dispositivo: <b>" + _escape(s.deviceId) + "</b><br>";
    b += "Lectura cada <b>" + String(s.intervalS) + " s</b>";
    b += "</div>";

    b += "<div class=\"card\">"
         "<b>Configuracion guardada.</b><br><br>"
         "La sonda se reinicia ahora para conectar a la nueva red. "
         "<b>Esta red temporal se va a desconectar:</b> es lo esperado, "
         "no es un fallo.<br><br>"
         "Espera unos segundos y despues conectate de nuevo: a la red que "
         "acabas de configurar, o a la red de la sonda si algo salio mal."
         "</div>";
    b += "<a class=\"b g\" href=\"/\">Volver</a>";
    _server.send(200, "text/html", _htmlPage("Guardado", b));
}


void ConfigPortal::_handleFactory() {
    _factory = true;
    String b = "<h1>Restaurado</h1><div class=\"card\">"
               "Se borro la configuracion y los contadores. "
               "La sonda se reiniciara.</div>";
    _server.send(200, "text/html", _htmlPage("Restaurado", b));
}


void ConfigPortal::_handleReboot() {
    _reboot = true;
    String b = "<h1>Reiniciando</h1><div class=\"card\">La sonda se reinicia.</div>";
    _server.send(200, "text/html", _htmlPage("Reiniciando", b));
}


void ConfigPortal::_handleClose() {
    // Solo se cierra el portal. La sonda NO se reinicia y NO deja de
    // medir: vuelve a la pantalla de lecturas.
    _close = true;
    String b = "<h1>Portal cerrado</h1><div class=\"card\">"
               "La sonda vuelve a la pantalla de lecturas y sigue midiendo "
               "normalmente. Para configurar de nuevo, mantener el boton "
               "BOOT 3 segundos.</div>";
    b += "<a class=\"b g\" href=\"/\">Volver</a>";
    _server.send(200, "text/html", _htmlPage("Portal cerrado", b));
}


void ConfigPortal::_handleNotFound() {
    _touch();
    // Cualquier URL desconocida redirige al formulario: asi el
    // captive portal del celular se abre siempre.
    _server.sendHeader("Location", String("http://") + _apIp.toString() + "/", true);
    _server.send(302, "text/plain", "");
}
