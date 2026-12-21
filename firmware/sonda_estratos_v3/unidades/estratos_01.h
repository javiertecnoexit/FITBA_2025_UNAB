#pragma once

// ============================================================
//  PLACA DE REEMPLAZO — sonda 1
//
//  Es la unidad que va a reemplazar a la sonda 1 original, que
//  quedo inalcanzable en campo. Conserva su identidad para que la
//  serie de datos no se corte en el backend.
//
//  ATENCION: los pines de pantalla son los de la CARCASA de la
//  sonda 1, no los de la sonda 2. Las unidades no estan cableadas
//  igual (ver docs/UNIDADES.md).
// ============================================================

// --- Identidad ---
// Misma que la unidad reemplazada: la serie historica sigue sin
// cortes y el backend no registra cambio de hardware.
#define DEFAULT_DEVICE_ID   "estratos_01"


// --- Pantalla ---
// Cableado de la carcasa de la sonda 1, verificado sobre el
// firmware que traia y porque la pantalla mostraba imagen.
//
//     sclk 18 · mosi 23 · cs 5 · dc 16 · rst 17 · bl 13
//
// NO confundir con la sonda 2, que usa dc=15 y rst=4.
//
#define TFT_DC    16
#define TFT_RST   17


// --- WiFi ---
// A proposito NO se precarga ninguna red. La sonda viaja sin
// configurar y abre el portal sola al encender, para cargar la red
// del campo con el celular.
