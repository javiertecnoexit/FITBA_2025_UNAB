#pragma once

#include <Arduino.h>
#include "settings.h"

// ============================================================
//  NET_WIFI.H — Conexión WiFi en modo estación
//
//  Objetivo: que la sonda SIEMPRE termine conectada, aunque la
//  red esté caída cuando ella arranca. Si se corta la luz y
//  vuelve, el router puede tardar más que la sonda en levantar.
//  Por eso hay reintentos con espera progresiva.
// ============================================================


// Aplica la potencia de transmisión WiFi configurada en config.h.
// Llamar cada vez que se cambie el modo del radio: el cambio de modo
// puede dejar la potencia en su valor máximo, que es el que dispara
// el brownout.
void wifiApplyTxPower();


class NetWifi {
public:
    // Se llama mientras se espera la conexion, cada medio segundo.
    // Permite actualizar la pantalla y sondear el boton BOOT sin que
    // la sonda parezca congelada. Si devuelve false se cancela el
    // intento (por ejemplo, porque se pidio abrir el portal).
    typedef bool (*ConnectTick)(uint8_t attempt, uint8_t maxAttempts,
                                uint32_t elapsedMs);

    // Configura el SSID/clave. No conecta todavía.
    void begin(const Settings &s);

    // Intenta conectar con reintentos y backoff.
    // Retorna true si quedó conectada.
    bool connect(ConnectTick tick = nullptr);

    // Reconecta solo si se perdió la conexión.
    bool ensureConnected();

    bool    isConnected() const;
    int32_t rssi() const;      // 0 si no hay conexión
    String  ip() const;
    String  ssid() const;

    // Veces que se reconectó desde el arranque (para diagnóstico)
    uint32_t reconnectCount() const { return _reconnects; }

private:
    String   _ssid;
    String   _pass;
    uint32_t _reconnects = 0;
    bool     _wasConnected = false;
};
