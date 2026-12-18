#pragma once

#include <Arduino.h>

// ============================================================
//  SETTINGS.H — Configuración editable + contadores persistentes
//
//  Todo vive en NVS (Preferences). Sobrevive cortes de luz y
//  reflasheos. Se edita desde el portal cautivo.
//
//  Dos namespaces separados a propósito:
//    · "cfg" — configuración, se escribe solo al guardar
//    · "cnt" — contadores, se escribe en cada arranque
//  Así un guardado del portal nunca pisa los contadores.
// ============================================================


// ------------------------------------------------------------
//  Configuración operativa
// ------------------------------------------------------------
struct Settings {
    // Red
    String   wifiSsid;
    String   wifiPass;

    // Identificación y API
    String   deviceId;
    String   apiUrl;
    String   apiKey;

    // Tiempos
    uint32_t intervalS;        // segundos entre ciclos de lectura/envío

    // Calibración del TSL2561
    uint8_t  tslGain;          // 0 = 1x, 1 = 16x
    uint8_t  tslIntegration;   // 0 = 13.7ms, 1 = 101ms, 2 = 402ms
    float    luxScale;         // factor multiplicativo sobre el lux calculado

    // Pantalla
    bool     displayEnabled;
};


// ------------------------------------------------------------
//  Contadores persistentes
//
//  La idea central: distinguir un CORTE DE LUZ de un CUELGUE.
//  Si powerOnCount sube pero crashCount no, la red eléctrica
//  es la responsable. Si sube crashCount, el firmware se colgó.
// ------------------------------------------------------------
struct Counters {
    uint32_t bootTotal;      // arranques totales (cualquier motivo)
    uint32_t powerOn;        // arranques por POWERON (corte/restablecimiento de luz)
    uint32_t brownout;       // arranques por caída de tensión
    uint32_t swReset;        // reinicios solicitados por software
    uint32_t crashPanic;     // reinicios por panic / exception
    uint32_t wdtReset;       // reinicios por watchdog
    uint32_t unknownReset;   // otros motivos

    uint32_t uploadOk;
    uint32_t uploadFail;
    uint32_t readOk;
    uint32_t readFail;

    // Arranques seguidos en los que NO se logro conectar a WiFi.
    // Si sube demasiado, la sonda entra en modo seguro y abre el
    // portal sola. Se resetea a 0 en cuanto conecta una vez.
    uint32_t noWifiBoots;
};


class SettingsStore {
public:
    // --- Configuración ---
    bool load(Settings &out);
    bool save(const Settings &s);
    void setDefaults(Settings &out);
    bool isConfigured(const Settings &s) const;   // ¿tiene SSID cargado?

    // --- Contadores ---
    void loadCounters(Counters &out);
    void saveCounters(const Counters &c);

    // Registra el arranque actual según el motivo de reset
    // devuelto por esp_reset_reason(). Incrementa bootTotal
    // y el contador que corresponda.
    void recordBoot(uint8_t resetReason, Counters &c);

    // Borra configuración y contadores (restaurar de fábrica)
    void factoryReset();

private:
    static const char* NS_CFG;
    static const char* NS_CNT;
};
