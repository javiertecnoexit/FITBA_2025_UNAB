#pragma once

#include <Arduino.h>
#include "settings.h"
#include "diagnostics.h"
#include "sensors.h"

// TFT_eSPI define FS_NO_GLOBALS, que oculta la clase FS del scope
// global. WebServer.h la usa sin calificar, así que la traemos
// explícitamente antes de incluirlo.
#include <FS.h>
using fs::FS;

#include <WebServer.h>
#include <DNSServer.h>

// ============================================================
//  CONFIG_PORTAL.H — Portal cautivo de configuración
//
//  Se abre manteniendo presionado el botón BOOT (GPIO0) 3 segundos
//  con la sonda YA ENCENDIDA. (Si se presiona al energizar, el
//  ESP32 entra en modo descarga y no ejecuta el firmware.)
//
//  El ESP32 crea la red WiFi  "SONDA-<device_id>"  sin clave.
//  Al conectar el celular, el navegador abre solo el formulario
//  (captive portal) y se puede cambiar TODO en caliente:
//    red WiFi, device_id, API, intervalo de envío y calibración
//    del sensor de luz.
//
//  También expone una pantalla de diagnóstico con el estado real
//  de la unidad, útil para verificarla sin cable.
// ============================================================


class ConfigPortal {
public:
    // Arranca el AP y el servidor web.
    // `current` precarga el formulario, `diag` alimenta /status.
    bool begin(const Settings &incoming, const Diag &diag);

    // Atiende peticiones. Llamar mientras running().
    void handle();

    void stop();
    bool running() const { return _running; }

    // Resultado del formulario
    bool hasNewSettings() const { return _saved; }
    const Settings& result() const { return _result; }

    bool wantsReboot()       const { return _reboot; }
    bool wantsFactoryReset() const { return _factory; }
    bool wantsClose()        const { return _close; }

    // Refresca los datos de diagnóstico mostrados en /status
    void updateDiag(const Diag &d) { _diag = d; }

    // Refresca las lecturas mostradas en /status. Permite verificar
    // los sensores desde el celular, sin monitor serie.
    void updateReading(const SensorReading &r, bool has) {
        _reading = r;
        _hasReading = has;
    }

    String apSsid() const { return _apSsid; }
    IPAddress apIP() const { return _apIp; }

private:
    bool        _running = false;
    bool        _saved   = false;
    bool        _reboot  = false;
    bool        _factory = false;
    bool        _close   = false;
    Settings    _result;
    Diag        _diag;
    SensorReading _reading;
    bool        _hasReading = false;
    String      _apSsid;
    IPAddress   _apIp;
    unsigned long _startedAt = 0;

    DNSServer   _dns;
    WebServer   _server;

    void _handleRoot();
    void _handleStatus();
    void _handleSave();
    void _handleFactory();
    void _handleReboot();
    void _handleClose();
    void _handleNotFound();

    // Marca actividad del usuario y reinicia el temporizador de cierre
    // automatico del portal.
    void _touch();

    static String  _escape(const String &s);
    static String  _htmlPage(const String &title, const String &body);
    String         _htmlForm() const;
    String         _htmlStatus() const;
};
