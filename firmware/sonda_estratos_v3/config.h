#pragma once

// ============================================================
//  CONFIG.H — Constantes de compilación (pines y límites)
//
//  Acá solo se definen cosas que dependen del HARDWARE.
//  Todo lo demás (WiFi, API, intervalos, calibración) se
//  configura en caliente desde el portal cautivo y se guarda
//  en NVS. Ver settings.h
//
//  ATENCION: las unidades NO estan cableadas todas igual.
//  Los pines de pantalla varian entre sondas. Cada unidad
//  puede sobreescribir cualquier valor de este archivo desde
//  identidad.h, que se incluye primero a proposito.
// ============================================================


// ------------------------------------------------------------
//  Identidad de la unidad
//
//  Cada sonda lleva su propio identidad.h junto al sketch:
//
//      #pragma once
//      #define DEFAULT_DEVICE_ID   "estratos_02"
//      #define TFT_DC    15
//      #define TFT_RST    4
//
//  Si ese archivo existe, sus valores mandan sobre los de este.
//  Un solo codigo para todas las unidades, una configuracion
//  por archivo. Ver README.
//
//  Se incluye AL PRINCIPIO a proposito: para que pueda
//  sobreescribir los pines de mas abajo, tiene que ir antes.
// ------------------------------------------------------------
#if defined(__has_include)
#  if __has_include("identidad.h")
#    include "identidad.h"
#  endif
#endif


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


// ------------------------------------------------------------
//  Mapeo estrato -> sensor  (VERIFICAR EN CADA UNIDAD)
//
//  El cableado de buses y direcciones se comprueba solo con el
//  autotest (comando `t`): si los cuatro sensores responden donde
//  corresponde, los pines estan bien.
//
//  Lo que NO se puede comprobar electricamente es cual sensor
//  fisico es el ALTO, cual el MEDIO y cual el BAJO: depende de
//  como se armara cada unidad.
//
//  Si al verificar se detecta que MEDIO y BAJO estan cruzados
//  (ver README, "Como verificar el mapeo de estratos"), cambiar
//  esto a 1 y volver a compilar. No toca nada mas.
// ------------------------------------------------------------
#define SWAP_MEDIO_BAJO   0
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
//
//  VALORES POR DEFECTO: los de la sonda 1. Otras unidades pueden
//  usar otros pines y los sobreescriben desde identidad.h.
// ------------------------------------------------------------
#ifndef TFT_SCLK
#define TFT_SCLK   18
#endif
#ifndef TFT_MOSI
#define TFT_MOSI   23
#endif
#ifndef TFT_MISO
#define TFT_MISO   19
#endif
#ifndef TFT_CS
#define TFT_CS      5
#endif
#ifndef TFT_DC
#define TFT_DC     16
#endif
#ifndef TFT_RST
#define TFT_RST    17
#endif
#ifndef TFT_BL
#define TFT_BL     13    // Backlight — HIGH = encendido
#endif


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
//  Ventana de arranque
//
//  Justo despues de encender, la sonda espera unos segundos antes
//  de intentar conectar a WiFi y muestra un aviso. Si se mantiene
//  BOOT en esa ventana, se abre el portal de configuracion.
//
//  Es ESSENTIAL para recuperar la sonda en campo: si las
//  credenciales guardadas hacen fallar la conexion, esto es lo
//  unico que permite entrar a configurar sin cable.
// ------------------------------------------------------------
#define BOOT_WINDOW_MS        4000    // ventana para abrir el portal

// ------------------------------------------------------------
//  Modo seguro
//
//  Si la sonda arranca varias veces seguidas sin lograr conectar a
//  WiFi, deja de insistir y abre el portal sola. Sin esto, una
//  credencial mal cargada deja al equipo chocando contra la misma
//  pared en cada arranque, y se ve exactamente como un cuelgue que
//  el corte de luz no arregla.
// ------------------------------------------------------------
#define SAFE_MODE_NO_WIFI_BOOTS   3   // arranques fallidos seguidos

// ------------------------------------------------------------
//  Límites de las entradas del portal
//
//  Ninguna entrada del formulario puede ser ilimitada: un campo
//  enorme agota el heap con el AP activo, y un SSID largo deja el
//  portal inutilizable para siempre (softAP falla con > 32).
// ------------------------------------------------------------
#define MAX_LEN_SSID          32    // limite real del protocolo WiFi
#define MIN_LEN_PASS           8    // WPA2: minimo 8
#define MAX_LEN_PASS          63    // WPA2: maximo 63
#define MAX_LEN_DEVICE_ID     24    // deja margen para "SONDA-" en el SSID
#define MAX_LEN_URL          200
#define MAX_LEN_KEY          128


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
//  Potencia de transmisión WiFi
//
//  El ESP32 pica ~350 mA al transmitir a potencia maxima, y ese
//  pico hace caer la alimentacion en instalaciones con fuente o
//  cableado justos. El sintoma es un brownout en bucle: el equipo
//  arranca, enciende el radio, se desploma y vuelve a empezar. Se
//  ve como un cuelgue que el corte de luz no arregla.
//
//  Para una instalacion fija con buena senal no hace falta potencia
//  maxima. La sonda 1 reportaba RSSI entre -49 y -51 dBm, que es
//  senal excelente: con 8 dBm alcanza sobradamente y el pico de
//  consumo baja mucho.
//
//  Subirlo solo si la sonda queda lejos del access point.
// ------------------------------------------------------------
#define WIFI_TX_POWER_DBM   8
#define API_TIMEOUT_MS         10000   // timeout de cada POST a la API
#define MAX_SENSOR_RETRIES      3
#define MAX_UPLOAD_RETRIES      3
#define MAX_CONSECUTIVE_ERRORS  8    // errores seguidos => reinicio
#define WIFI_CONNECT_TIMEOUT_MS 20000
#define WIFI_MAX_ATTEMPTS       4


// ------------------------------------------------------------
//  Valores por defecto de identidad
//
//  Solo se usan si identidad.h no los define. Ver arriba.
// ------------------------------------------------------------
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
