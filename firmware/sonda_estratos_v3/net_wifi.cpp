#include "net_wifi.h"
#include "config.h"
#include "watchdog.h"

#include <WiFi.h>


// ============================================================
//  NET_WIFI.CPP
// ============================================================


// ------------------------------------------------------------
//  wifiApplyTxPower()
//
//  El pico de consumo del ESP32 ocurre al transmitir. Bajar la
//  potencia es la mitigacion de firmware mas efectiva contra el
//  brownout: reduce el pico sin tocar la alimentacion.
// ------------------------------------------------------------
void wifiApplyTxPower() {
    wifi_power_t p;

    if      (WIFI_TX_POWER_DBM <= 2)  p = WIFI_POWER_2dBm;
    else if (WIFI_TX_POWER_DBM <= 5)  p = WIFI_POWER_5dBm;
    else if (WIFI_TX_POWER_DBM <= 7)  p = WIFI_POWER_7dBm;
    else if (WIFI_TX_POWER_DBM <= 8)  p = WIFI_POWER_8_5dBm;
    else if (WIFI_TX_POWER_DBM <= 11) p = WIFI_POWER_11dBm;
    else if (WIFI_TX_POWER_DBM <= 13) p = WIFI_POWER_13dBm;
    else if (WIFI_TX_POWER_DBM <= 15) p = WIFI_POWER_15dBm;
    else if (WIFI_TX_POWER_DBM <= 18) p = WIFI_POWER_18_5dBm;
    else                              p = WIFI_POWER_19_5dBm;

    if (WiFi.setTxPower(p)) {
        Serial.printf("[WIFI] Potencia de transmision: %d dBm\n",
                      (int)WIFI_TX_POWER_DBM);
    } else {
        Serial.println("[WIFI] No se pudo fijar la potencia de transmision.");
    }
}


void NetWifi::begin(const Settings &s) {
    _ssid = s.wifiSsid;
    _pass = s.wifiPass;
    _reconnects = 0;

    WiFi.persistent(false);      // no escribir credenciales en la flash del SDK
    WiFi.mode(WIFI_STA);
    wifiApplyTxPower();          // bajar el pico de consumo ANTES de transmitir
    WiFi.setAutoReconnect(false); // lo manejamos nosotros, con backoff
}


bool NetWifi::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}


int32_t NetWifi::rssi() const {
    return isConnected() ? WiFi.RSSI() : 0;
}


String NetWifi::ip() const {
    return isConnected() ? WiFi.localIP().toString() : String("-");
}


String NetWifi::ssid() const {
    return _ssid;
}


// ------------------------------------------------------------
//  connect() — intentos con espera progresiva
//
//  Espera progresiva porque el escenario típico es: se corta la
//  luz, la sonda vuelve a encender ANTES que el router. Un solo
//  intento corto la dejaría sin datos hasta el próximo ciclo.
// ------------------------------------------------------------
bool NetWifi::connect(ConnectTick tick) {
    if (_ssid.length() == 0) {
        Serial.println("[WIFI] Sin SSID configurado. No se puede conectar.");
        return false;
    }

    // Esperas progresivas entre intentos (en segundos)
    static const uint8_t BACKOFF_S[] = { 0, 5, 15, 30 };

    uint32_t startedAt = millis();

    for (uint8_t attempt = 1; attempt <= WIFI_MAX_ATTEMPTS; attempt++) {
        watchdog_kick();

        uint8_t wait = BACKOFF_S[attempt - 1];
        if (wait > 0) {
            Serial.printf("[WIFI] Esperando %us antes del intento %u/%u...\n",
                          wait, attempt, WIFI_MAX_ATTEMPTS);
            for (uint8_t t = 0; t < wait; t++) {
                watchdog_kick();
                if (tick && !tick(attempt, WIFI_MAX_ATTEMPTS,
                                  millis() - startedAt)) {
                    Serial.println("[WIFI] Conexion cancelada por el usuario.");
                    return false;
                }
                delay(1000);
            }
        }

        Serial.printf("[WIFI] Intento %u/%u - SSID: %s\n",
                      attempt, WIFI_MAX_ATTEMPTS, _ssid.c_str());

        WiFi.disconnect(true);
        delay(100);
        WiFi.mode(WIFI_STA);
        WiFi.begin(_ssid.c_str(), _pass.c_str());

        // Esperar hasta WIFI_CONNECT_TIMEOUT_MS
        uint32_t start = millis();
        while (millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
            watchdog_kick();
            if (WiFi.status() == WL_CONNECTED) {
                Serial.printf("[WIFI] Conectado. IP: %s  RSSI: %d dBm\n",
                              WiFi.localIP().toString().c_str(), WiFi.RSSI());
                _wasConnected = true;
                return true;
            }
            if (tick && !tick(attempt, WIFI_MAX_ATTEMPTS,
                              millis() - startedAt)) {
                Serial.println("[WIFI] Conexion cancelada por el usuario.");
                return false;
            }
            delay(250);
        }

        Serial.printf("[WIFI] Intento %u sin exito (status=%d).\n",
                      attempt, WiFi.status());
    }

    Serial.println("[WIFI] No se pudo conectar tras todos los intentos.");
    return false;
}


// ------------------------------------------------------------
//  ensureConnected()
// ------------------------------------------------------------
bool NetWifi::ensureConnected() {
    if (isConnected()) return true;

    if (_wasConnected) {
        Serial.println("[WIFI] Conexion perdida. Reconectando...");
        _reconnects++;
    }
    return connect();
}
