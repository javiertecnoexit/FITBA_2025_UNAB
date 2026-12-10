#pragma once

#include <Arduino.h>

// ============================================================
//  DIAGNOSTICS.H — Información de salud del sistema
//
//  Todo lo que se quiere ver cuando la sonda está a cientos de
//  kilómetros y nadie la puede revisar.
// ============================================================


// Motivo de arranque, ya traducido a texto legible
const char* resetReasonText(uint8_t reason);

// Descripción larga (para la pantalla de diagnóstico)
const char* resetReasonLongText(uint8_t reason);


struct Diag {
    // Sistema
    uint32_t uptimeS;
    uint32_t freeHeap;
    uint32_t minFreeHeap;     // mínimo desde el arranque
    uint32_t maxAllocBlock;   // mayor bloque contiguo disponible
    uint8_t  resetReason;
    String   fwVersion;

    // Contadores persistentes (sobreviven cortes de luz)
    uint32_t bootTotal;
    uint32_t powerOn;         // <-- cortes/restablecimientos de luz
    uint32_t brownout;
    uint32_t swReset;
    uint32_t crashPanic;
    uint32_t wdtReset;
    uint32_t unknownReset;

    // Contadores de operación
    uint32_t uploadOk;
    uint32_t uploadFail;
    uint32_t readOk;
    uint32_t readFail;

    // Red
    int32_t  rssi;            // dBm; 0 si no hay conexión
    String   ip;
};


// Contadores persistentes, definidos en settings.h
struct Counters;


class Diagnostics {
public:
    // Rellena `out` con el estado actual del sistema.
    // `c` son los contadores persistentes, `rssi`/`ip` los aporta la capa de red.
    void capture(Diag &out,
                 const Counters &c,
                 int32_t rssi,
                 const String &ip) const;

    uint32_t uptimeSeconds() const;
};
