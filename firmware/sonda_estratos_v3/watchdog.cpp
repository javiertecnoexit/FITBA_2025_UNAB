#include "watchdog.h"
#include "config.h"

#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <esp_arduino_version.h>


// ============================================================
//  WATCHDOG.CPP
// ============================================================

static esp_timer_handle_t s_supervisor = nullptr;


// ------------------------------------------------------------
//  Callback del supervisor (capa 2)
//
//  Se ejecuta en la tarea esp_timer, que corre en el core 0 con
//  prioridad alta. Si llegamos acá es porque el firmware dejó de
//  responder: no hay nada que negociar, se reinicia.
// ------------------------------------------------------------
static void supervisor_timeout(void*) {
    Serial.println();
    Serial.println("[WDT] SUPERVISOR: el firmware dejo de responder.");
    Serial.println("[WDT] Reinicio inmediato para no quedar inoperante en campo.");
    Serial.flush();
    esp_restart();
}


// ------------------------------------------------------------
//  watchdog_init()
// ------------------------------------------------------------
void watchdog_init() {
    // ---- Capa 1: Task WDT ----
    //
    // idle_core_mask = 0 a propósito: no se vigilan las tareas
    // idle, porque delay() y las esperas de red son legítimas.
    // Lo que sí se vigila es la tarea del loop, suscripta abajo.
    esp_task_wdt_config_t cfg = {};
    cfg.timeout_ms      = (uint32_t)WDT_TIMEOUT_S * 1000U;
    cfg.idle_core_mask  = 0;
    cfg.trigger_panic   = true;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
    esp_task_wdt_reconfigure(&cfg);
#else
    esp_task_wdt_init((uint32_t)WDT_TIMEOUT_S, cfg.trigger_panic);
#endif

    // Suscribir la tarea actual (la del loop). Si ya estaba
    // suscripta, ESP_ERR_INVALID_STATE es normal y no es error.
    esp_err_t err = esp_task_wdt_add(NULL);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        Serial.printf("[WDT] No se pudo suscribir al Task WDT (%d).\n", err);
    }

    // ---- Capa 2: supervisor por esp_timer ----
    esp_timer_create_args_t ta = {};
    ta.callback      = &supervisor_timeout;
    ta.name          = "wdt_super";
    ta.dispatch_method = ESP_TIMER_TASK;

    if (esp_timer_create(&ta, &s_supervisor) == ESP_OK) {
        esp_timer_start_once(s_supervisor,
                             (uint64_t)WDT_SUPERVISOR_TIMEOUT_S * 1000000ULL);
        Serial.printf("[WDT] Task WDT: %ds | Supervisor: %ds\n",
                      WDT_TIMEOUT_S, WDT_SUPERVISOR_TIMEOUT_S);
    } else {
        Serial.println("[WDT] No se pudo crear el supervisor.");
    }
}


// ------------------------------------------------------------
//  watchdog_supervisor_kick()
// ------------------------------------------------------------
void watchdog_supervisor_kick() {
    if (s_supervisor) {
        esp_timer_restart(s_supervisor,
                          (uint64_t)WDT_SUPERVISOR_TIMEOUT_S * 1000000ULL);
    }
}


// ------------------------------------------------------------
//  watchdog_kick()
// ------------------------------------------------------------
void watchdog_kick() {
    esp_task_wdt_reset();
    watchdog_supervisor_kick();
}
