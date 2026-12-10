#include "diagnostics.h"
#include "settings.h"
#include "config.h"

#include <Arduino.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_arduino_version.h>


// ============================================================
//  DIAGNOSTICS.CPP
// ============================================================


// ------------------------------------------------------------
//  Traducción del motivo de reset
//
//  Acá está la clave para interpretar los cortes de luz:
//  POWERON y BROWNOUT son eventos de ALIMENTACIÓN.
//  PANIC, TASK_WDT e INT_WDT son CUELGUES del firmware.
// ------------------------------------------------------------
const char* resetReasonText(uint8_t r) {
    switch (r) {
        case ESP_RST_POWERON:   return "POWERON";
        case ESP_RST_EXT:       return "EXT_RESET";
        case ESP_RST_SW:        return "SW_RESET";
        case ESP_RST_PANIC:     return "PANIC";
        case ESP_RST_INT_WDT:   return "INT_WDT";
        case ESP_RST_TASK_WDT:  return "TASK_WDT";
        case ESP_RST_WDT:       return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:  return "BROWNOUT";
        case ESP_RST_SDIO:      return "SDIO";
        default:                return "UNKNOWN";
    }
}


const char* resetReasonLongText(uint8_t r) {
    switch (r) {
        case ESP_RST_POWERON:   return "Corte/restablecimiento de luz";
        case ESP_RST_EXT:       return "Reset externo (pin EN)";
        case ESP_RST_SW:        return "Reinicio solicitado por software";
        case ESP_RST_PANIC:     return "Cuelgue: excepcion/panic";
        case ESP_RST_INT_WDT:   return "Cuelgue: watchdog de interrupcion";
        case ESP_RST_TASK_WDT:  return "Cuelgue: watchdog de tarea";
        case ESP_RST_WDT:       return "Cuelgue: watchdog";
        case ESP_RST_DEEPSLEEP: return "Despertar de deep sleep";
        case ESP_RST_BROWNOUT:  return "Caida de tension (brownout)";
        case ESP_RST_SDIO:      return "Reset por SDIO";
        default:                return "Motivo desconocido";
    }
}


// ------------------------------------------------------------
//  uptimeSeconds() — usa esp_timer, no millis()
//
//  millis() se desborda a los ~49 dias. esp_timer_get_time()
//  es un int64 de microsegundos: sobra para cualquier caso.
// ------------------------------------------------------------
uint32_t Diagnostics::uptimeSeconds() const {
    return (uint32_t)(esp_timer_get_time() / 1000000ULL);
}


// ------------------------------------------------------------
//  capture()
// ------------------------------------------------------------
void Diagnostics::capture(Diag &out,
                          const Counters &c,
                          int32_t rssi,
                          const String &ip) const {
    out.uptimeS        = uptimeSeconds();
    out.freeHeap       = ESP.getFreeHeap();
    out.minFreeHeap    = ESP.getMinFreeHeap();
    out.maxAllocBlock  = ESP.getMaxAllocHeap();
    out.resetReason    = (uint8_t)esp_reset_reason();
    out.fwVersion      = String(FW_VERSION);

    out.bootTotal      = c.bootTotal;
    out.powerOn        = c.powerOn;
    out.brownout       = c.brownout;
    out.swReset        = c.swReset;
    out.crashPanic     = c.crashPanic;
    out.wdtReset       = c.wdtReset;
    out.unknownReset   = c.unknownReset;

    out.uploadOk       = c.uploadOk;
    out.uploadFail     = c.uploadFail;
    out.readOk         = c.readOk;
    out.readFail       = c.readFail;

    out.rssi           = rssi;
    out.ip             = ip;
}
