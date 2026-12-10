#pragma once

#include <Arduino.h>
#include "settings.h"
#include "sensors.h"
#include "diagnostics.h"

// ============================================================
//  UPLOADER.H — Envío de lecturas a la API PHP
//
//  POST JSON a settings.apiUrl con la estructura que ya usa el
//  backend de FITBA, extendida con las nuevas medidas y con el
//  bloque de diagnóstico que permite vigilar la sonda a distancia.
// ============================================================


enum UploadResult {
    UPLOAD_OK = 0,
    UPLOAD_FAIL_HTTP,
    UPLOAD_FAIL_TIMEOUT,
    UPLOAD_FAIL_NOT_CONFIGURED
};


class Uploader {
public:
    // Envia una lectura con reintentos y espera progresiva.
    // Retorna true si algún intento fue aceptado por el servidor.
    bool upload(const Settings &s,
                const SensorReading &reading,
                const Diag &diag);

    // Estado del último envío, para mostrarlo en pantalla
    const char* lastResultText() const;
    int lastHttpCode() const { return _lastHttpCode; }
    uint32_t lastAttempts() const { return _lastAttempts; }

private:
    UploadResult _sendOnce(const Settings &s,
                           const SensorReading &r,
                           const Diag &d);

    void _buildJson(const Settings &s,
                    const SensorReading &r,
                    const Diag &d,
                    String &out);

    UploadResult _lastResult = UPLOAD_OK;
    int          _lastHttpCode = 0;
    uint32_t     _lastAttempts = 0;
};
