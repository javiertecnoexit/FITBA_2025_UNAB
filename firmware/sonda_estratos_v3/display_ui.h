#pragma once

#include <Arduino.h>
#include "sensors.h"
#include "diagnostics.h"
#include "config.h"

// ============================================================
//  DISPLAY_UI.H — Pantalla ST7789 240x240
//
//  Cuatro pantallas:
//    · Splash        — al arrancar
//    · Lecturas      — pantalla normal, con las 9 medidas
//    · Diagnóstico   — salud de la unidad
//    · Portal        — datos del AP mientras se configura
//
//  Se dibuja a intervalos fijos, no en cada ciclo: así la
//  pantalla no parpadea y el consumo de CPU es constante.
// ============================================================


class DisplayUI {
public:
    bool begin(bool enabled);

    void showSplash(const String &deviceId, const String &fwVersion);

    // Mientras se prueba la red. Sin esto, el arranque se ve como un
    // cuelgue: la pantalla queda en el splash hasta dos minutos.
    void showConnecting(const String &ssid, uint8_t attempt,
                        uint8_t maxAttempts, uint32_t elapsedS);

    // Ventana de arranque: permite abrir el portal antes de que la
    // sonda intente conectar, aunque las credenciales esten mal.
    // `fullDraw` solo es true la primera vez: despues se actualiza
    // unicamente la barra, para que la pantalla no parpadee.
    void showBootWindow(uint32_t remainingMs, const String &deviceId,
                        bool fullDraw);
    void showReading(const SensorReading &r,
                     const Diag &d,
                     bool wifiOk,
                     const String &lastUpload,
                     uint32_t nextUploadInS);
    void showDiagnostics(const Diag &d, const String &ip, int32_t rssi);
    void showPortal(const String &apSsid, const String &apIp,
                    const SensorReading &r, bool hasReading,
                    const Diag &d, uint32_t nextInS);

    void setBacklight(bool on);
    bool enabled() const { return _enabled; }

private:
    bool _enabled = false;
    void _header(const String &left, const String &right);
    void _footer(const String &text);
};
