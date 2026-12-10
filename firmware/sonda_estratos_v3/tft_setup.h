#pragma once

// ============================================================
//  TFT_SETUP.H — Configuración del panel para TFT_eSPI
//
//  IMPORTANTE: este proyecto NO requiere copiar nada dentro de
//  la carpeta de la librería TFT_eSPI.  Al definir
//  USER_SETUP_LOADED antes de incluir <TFT_eSPI.h>, la librería
//  saltea su propio User_Setup.h y toma los valores de acá.
//
//  Ventajas:
//    · No se pisa la configuración de otros proyectos que usen
//      TFT_eSPI con otra pantalla u otros pines.
//    · El proyecto es portable: se compila tal cual en cualquier
//      máquina sin preparar nada.
//    · Los pines viven en un solo lugar (config.h).
// ============================================================


// Esta definición es la que desactiva el User_Setup.h de la librería.
#define USER_SETUP_LOADED


// Los pines del panel ya están definidos en config.h
// (TFT_MOSI, TFT_SCLK, TFT_MISO, TFT_CS, TFT_DC, TFT_RST).
#include "config.h"


// --- Controlador y tamaño ---
#define ST7789_DRIVER
#define TFT_WIDTH   SCREEN_WIDTH     // 240
#define TFT_HEIGHT  SCREEN_HEIGHT    // 240


// --- Velocidad SPI ---
// 27 MHz es seguro con cables cortos. Si se ve ruido visual,
// bajar SPI_FREQUENCY a 20000000.
#define SPI_FREQUENCY       27000000
#define SPI_READ_FREQUENCY   5000000


// --- Fuentes ---
// Solo las que se usan, para no desperdiciar flash.
#define LOAD_GLCD     // Font 1  —  8px
#define LOAD_FONT2    // Font 2  — 14px  (texto normal)
#define LOAD_FONT4    // Font 4  — 26px  (valores)
#define LOAD_FONT6    // Font 6  — 48px  (título del splash)


// --- Otras opciones ---
#define SMOOTH_FONT
