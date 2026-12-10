#pragma once

#include <Arduino.h>

// ============================================================
//  WATCHDOG.H — Doble capa de protección contra cuelgues
//
//  Requisito del proyecto: la sonda está en un lugar de difícil
//  acceso y nadie la visita en días. NO puede quedar colgada.
//
//  Capa 1 — Task WDT de ESP-IDF:
//      loop() debe llamar watchdog_kick() periódicamente.
//      Si deja de hacerlo, dispara panic y el chip se reinicia
//      solo. Además deja registrado el motivo (TASK_WDT), que
//      después se distingue de un corte de luz.
//
//  Capa 2 — Supervisor por esp_timer:
//      Corre en una tarea propia de alta prioridad en el core 0,
//      así que se dispara aunque loop() esté trabado en el core 1
//      o aunque el Task WDT esté saturado. Es el backstop final.
// ============================================================


// Inicializa las dos capas. Llamar UNA VEZ desde setup().
void watchdog_init();

// Alimenta las dos capas. Llamar al inicio de cada iteración
// del loop y alrededor de toda operación larga.
void watchdog_kick();

// Reinicia solo el temporizador del supervisor (capa 2).
// Útil cuando una operación larga pero legítima va a durar más
// que el periodo del Task WDT.
void watchdog_supervisor_kick();
