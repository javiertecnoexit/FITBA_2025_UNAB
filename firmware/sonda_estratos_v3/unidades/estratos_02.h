#pragma once

// ============================================================
//  sonda 2
//
//  Unidad verificada. Copiar este archivo a identidad.h antes de
//  compilar para esta placa.
// ============================================================

// --- Identidad ---
#define DEFAULT_DEVICE_ID   "estratos_02"


// --- Pantalla ---
//
//  Los pines de display NO son iguales en todas las unidades.
//  Esta sonda fue medida sobre el firmware MicroPython que traia
//  de fabrica:
//
//      sck  = GPIO 18      (igual que el default)
//      mosi = GPIO 23      (igual que el default)
//      dc   = GPIO 15      (el default es 16)
//      rst  = GPIO  4      (el default es 17)
//      bl   = GPIO 13      (igual que el default)
//      cs   = no usado     (el pin CS del panel esta atado)
//
//  Sintoma con los pines equivocados: se ve el backlight pero la
//  pantalla queda en negro, porque DC y RST nunca llegan al panel.
//
#define TFT_DC    15
#define TFT_RST    4
