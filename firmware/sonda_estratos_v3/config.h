#pragma once

// ============================================================
//  CONFIG.H — Constantes de compilación (pines y límites)
//
//  Acá solo se definen cosas que dependen del HARDWARE.
//  Todo lo demás (WiFi, API, intervalos, calibración) se
//  configura en caliente desde el portal cautivo y se guarda
//  en NVS. Ver settings.h
// ============================================================


// ------------------------------------------------------------
//  Identidad del firmware
// ------------------------------------------------------------
#define FW_NAME        "sonda_estratos"
#define FW_VERSION     "3.0.0"


// ------------------------------------------------------------
//  Bus I2C #0 — SHT31 Alto + SHT31 Bajo
// ------------------------------------------------------------
#define I2C0_SDA         21
#define I2C0_SCL         22
#define ADDR_SHT31_ALTO  0x44    // ADDR pin -> GND
#define ADDR_SHT31_BAJO  0x45    // ADDR pin -> VDD
#define I2C0_FREQ_HZ     100000  // 100 kHz: cables largos => estable


// ------------------------------------------------------------
//  Bus I2C #1 — SHT31 Medio + TSL2561
// ------------------------------------------------------------
#define I2C1_SDA         26
#define I2C1_SCL         27
#define ADDR_SHT31_MEDIO 0x44    // ADDR pin -> GND
#define ADDR_TSL2561     0x39    // ADD pin flotante
#define I2C1_FREQ_HZ     100000


// ------------------------------------------------------------
//  Bus SPI — Pantalla ST7789 240x240
//  (deben coincidir con User_Setup.h de TFT_eSPI)
// ------------------------------------------------------------
#define TFT_SCLK   18
#define TFT_MOSI   23
#define TFT_MISO   19
#define TFT_CS      5
#define TFT_DC     16
#define TFT_RST    17
#define TFT_BL     13    // Backlight — HIGH = encendido


// ------------------------------------------------------------
//  Pantalla
// ------------------------------------------------------------
#define SCREEN_WIDTH   240
#define SCREEN_HEIGHT  240


// ------------------------------------------------------------
//  Botón de configuración — GPIO0 (botón BOOT de la DevKit)
//
//  OJO: GPIO0 es strapping pin. Si se mantiene presionado
//  JUSTO al energizar, el chip entra en modo descarga y no
//  ejecuta el firmware. Por eso NO se lee al arrancar: se
//  sondea en el loop, y recién con la sonda ya corriendo
//  se detecta la pulsación larga.
// ------------------------------------------------------------
#define BTN_BOOT               0
#define BTN_ACTIVE_LOW         1    // 1 = a GND al presionar
#define BTN_LONG_PRESS_MS   3000    // mantener 3 s => abre portal
#define BTN_POLL_MS           25    // frecuencia de sondeo

// Cierre automatico del portal: por seguridad, la sonda no puede
// quedar atrapada en modo configuracion para siempre. Al vencer,
// vuelve a la pantalla de lecturas sin dejar de medir.
#define PORTAL_AUTO_CLOSE_MS  1200000UL   // 20 minutos


// ------------------------------------------------------------
//  Watchdog
//
//  Dos capas independientes:
//    1. Task WDT (ESP-IDF) — dispara panic + reset si loop()
//       deja de alimentarlo.
//    2. Supervisor por esp_timer — corre en su propia tarea de
//       alta prioridad en el core 0, así que dispara aunque
//       loop() esté trabado en el core 1. Última línea de defensa.
// ------------------------------------------------------------
#define WDT_TIMEOUT_S              60
#define WDT_SUPERVISOR_TIMEOUT_S  600    // backstop absoluto


// ------------------------------------------------------------
//  TLS — verificación del certificado de la API
//
//  La URL usa https, así que la conexión va CIFRADA siempre.
//  Pero hay que entender una diferencia importante:
//
//    · Sin API_ROOT_CA  ->  HTTPClient llama a setInsecure():
//      se cifra, pero NO se verifica que el servidor sea realmente
//      el tuyo. Un atacante podría suplantar el servidor y capturar
//      el api_key que viaja en el JSON.
//
//    · Con API_ROOT_CA  ->  se valida el certificado del servidor.
//      Más seguro, pero si el servidor cambia de emisor de
//      certificados la sonda deja de poder subir datos.
//
//  Para un equipo de difícil acceso, la tolerancia a fallos suele
//  pesar más. Por eso el default es sin verificación, pero queda
//  el upgrade a un renglón: pegar el certificado raíz PEM.
//
/*  Ejemplo para un servidor con Let's Encrypt (ISRG Root X1).
    (Bloque de comentario: los \ de continuación no rompen nada.)

    #define API_ROOT_CA \
      "-----BEGIN CERTIFICATE-----\n" \
      "MIIFazCCA1OgAwIBAgIRAIIQz7DSiON+G8Cdx...\n" \
      "-----END CERTIFICATE-----\n"
*/
//
// ------------------------------------------------------------
// #define API_ROOT_CA  "..."   // descomentar y pegar el PEM


// ------------------------------------------------------------
//  Tiempos de red y límites de reintentos
// ------------------------------------------------------------
#define API_TIMEOUT_MS         10000   // timeout de cada POST a la API
#define MAX_SENSOR_RETRIES      3
#define MAX_UPLOAD_RETRIES      3
#define MAX_CONSECUTIVE_ERRORS  8    // errores seguidos => reinicio
#define WIFI_CONNECT_TIMEOUT_MS 20000
#define WIFI_MAX_ATTEMPTS       4


// ------------------------------------------------------------
//  Identidad de la unidad
//
//  Cada sonda lleva su propio device_id. En lugar de editar este
//  archivo por unidad (y arriesgarse a dejar un ID mal puesto),
//  se crea un archivo identidad.h junto al sketch con:
//
//      #pragma once
//      #define DEFAULT_DEVICE_ID "estratos_02"
//
//  Si ese archivo existe, su valor manda sobre el de abajo.
//  Un solo codigo para todas las unidades, una identidad por
//  archivo. Ver README.
// ------------------------------------------------------------
#if defined(__has_include)
#  if __has_include("identidad.h")
#    include "identidad.h"
#  endif
#endif

#ifndef DEFAULT_DEVICE_ID
#define DEFAULT_DEVICE_ID     "estratos_01"
#endif


// ------------------------------------------------------------
//  Valores por defecto de fábrica
//
//  Solo se usan la primera vez, o después de "Restaurar
//  valores de fábrica" desde el portal. Luego manda NVS.
//  Todos se pueden sobreescribir desde identidad.h.
// ------------------------------------------------------------
#ifndef DEFAULT_API_URL
#define DEFAULT_API_URL       "https://fitba-dashboard.hltk7s.easypanel.host/api_recibir.php"
#endif

#ifndef DEFAULT_API_KEY
#define DEFAULT_API_KEY       "tu_api_key_secreta"
#endif

#define DEFAULT_INTERVAL_S    600      // 10 minutos

#ifndef DEFAULT_WIFI_SSID
#define DEFAULT_WIFI_SSID     ""
#endif

#ifndef DEFAULT_WIFI_PASS
#define DEFAULT_WIFI_PASS     ""
#endif


// ------------------------------------------------------------
//  Rangos de validación — fuera de esto la lectura se descarta
// ------------------------------------------------------------
#define TEMP_MIN_C   -40.0f
#define TEMP_MAX_C   125.0f
#define HUM_MIN_PCT    0.0f
#define HUM_MAX_PCT  100.0f


// ------------------------------------------------------------
//  Colores RGB565
// ------------------------------------------------------------
#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_CYAN      0x07FF
#define COLOR_GREEN     0x07E0
#define COLOR_YELLOW    0xFFE0
#define COLOR_RED       0xF800
#define COLOR_BLUE      0x001F
#define COLOR_ORANGE    0xFC00
#define COLOR_DARKGRAY  0x4208
#define COLOR_LIGHTGRAY 0xC618
