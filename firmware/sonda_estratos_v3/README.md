# Sonda tres estratos — Firmware v3.0.0

Firmware reconstruido desde cero para el ESP32-DevKit V1 (30 pines, ESP32-WROOM-32),
pensado para una instalación remota que **nadie visita en días**: no puede quedar
colgada y debe poder diagnosticarse y reconfigurarse sin cable.

---

## Compilación verificada

Resultado real de la compilación de este proyecto:

| | |
|---|---|
| **Placa** | ESP32 Dev Module (`esp32:esp32:esp32`) |
| **Partition scheme** | `Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)` |
| **ESP32 core** | 3.3.3 |
| **TFT_eSPI** | 2.5.43 |
| **ArduinoJson** | 7.4.3 |
| **Flash** | 1.182.043 bytes — **60 %** de 1.966.080 |
| **RAM** | 49.488 bytes — **15 %** de 327.680 |
| **Errores** | 0 |
| **Warnings del proyecto** | 0 |

Los warnings que siguen apareciendo vienen de adentro de TFT_eSPI
(`TOUCH_CS pin not defined` y `missing initializer` en su código de SPI) y son
inofensivos: este proyecto no usa pantalla táctil.

```
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs sonda_estratos_v3
```

---

## Qué mide

Nueve datos por lectura:

| # | Medida | Sensor | Origen |
|---|---|---|---|
| 1 | Temperatura aire **alto** | SHT31 @ `0x44` bus 0 | registrada |
| 2 | Humedad aire **alto** | SHT31 @ `0x44` bus 0 | registrada |
| 3 | Temperatura aire **medio** | SHT31 @ `0x44` bus 1 | registrada |
| 4 | Humedad aire **medio** | SHT31 @ `0x44` bus 1 | registrada |
| 5 | Temperatura aire **bajo** | SHT31 @ `0x45` bus 0 | registrada |
| 6 | Humedad aire **bajo** | SHT31 @ `0x45` bus 0 | registrada |
| 7 | **Luminosidad** (lux) | TSL2561 | calculada (CH0/CH1 + tabla TAOS) |
| 8 | **Infrarrojo** | TSL2561 | canal 1 crudo |
| 9 | **Compuesta** (visible + IR) | TSL2561 | canal 0 crudo |

El TSL2561 entrega exactamente las tres medidas pedidas sin hardware adicional:
`lux` es el valor calculado, `infrared` es CH1 y `full_spectrum` es CH0.

---

## Cableado (verificado en la sonda real)

| Función | GPIO | Dirección |
|---|---|---|
| I2C bus 0 — SDA / SCL | 21 / 22 | — |
| SHT31 Alto | bus 0 | `0x44` (ADDR a GND) |
| SHT31 Bajo | bus 0 | `0x45` (ADDR a VDD) |
| I2C bus 1 — SDA / SCL | 26 / 27 | — |
| SHT31 Medio | bus 1 | `0x44` (ADDR a GND) |
| TSL2561 | bus 1 | `0x39` (ADD flotante) |
| ST7789 — SCLK / MOSI / MISO | 18 / 23 / 19 | — |
| ST7789 — CS / DC / RST / BL | 5 / 16 / 17 / 13 | — |
| Botón BOOT (configuración) | 0 | activo a GND |

---

## Compilar y flashear

### 1. Preparar (una sola vez)

- Instalar el **Arduino IDE** con el soporte **ESP32**.
  > **Versión del core: 3.x (se verificó con 3.3.3).**
  > El core **4.0.0 no funciona**: eliminó los alias `VSPI_HOST`/`HSPI_HOST`
  > que TFT_eSPI sigue usando y la compilación falla dentro de la librería.
- Instalar librerías desde el Library Manager:
  - **TFT_eSPI** (Bodmer) — se verificó con 2.5.43
  - **ArduinoJson** (Benoit Blanchon) — versión 7.x (se verificó con 7.4.3)

> **No hace falta copiar `User_Setup.h` dentro de la librería.**
> La configuración de la pantalla se inyecta desde `tft_setup.h`, que define
> `USER_SETUP_LOADED` antes de incluir `TFT_eSPI.h`. Así la librería instalada
> queda intacta y **no se pisa la configuración de otros proyectos** que usen
> TFT_eSPI con otra pantalla.

> El resto de los sensores se manejan por I2C directo: no hacen falta
> las librerías de Adafruit.

### 2. Compilar y subir

1. Conectar la sonda por USB (aparece como **COM6**, chip CH9102).
2. Arduino IDE → placa **ESP32 Dev Module**.
3. En **Herramientas → Partition Scheme** elegir
   **`Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)`**.
   - El esquema por defecto (`4MB with spiffs`) deja solo 1,25 MB de app y el
     firmware ya ocupa el 90 % de eso: no queda margen para nuevas utilidades.
   - `Minimal SPIFFS` da 1,9 MB de app y **conserva las dos particiones OTA**,
     que es lo que interesa en un equipo de difícil acceso si algún día se
     quiere actualizar el firmware sin tocarlo físicamente.
4. Subir.

> **Solo con `arduino-cli`**, el FQBN equivalente es:
> ```
> arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs sonda_estratos_v3
> ```

### 3. Verificar

Abrir el Monitor Serie a **115200 baud**. Debería verse el banner, el motivo
del arranque, el escaneo de sensores y el primer ciclo de lectura.

También desde la terminal:

```
python herramientas\escuchar_serie.py COM6 20
```

---

## ⚠️ Las unidades NO están cableadas todas igual

Verificado sobre dos sondas reales del mismo diseño: **los pines de la pantalla
difieren entre unidades**.

| | Sonda 1 | Sonda 2 |
|---|---|---|
| I2C0 (SDA / SCL) | 21 / 22 | 21 / 22 |
| I2C1 (SDA / SCL) | 26 / 27 | 26 / 27 |
| SCLK / MOSI | 18 / 23 | 18 / 23 |
| **DC** | **16** | **15** |
| **RST** | **17** | **4** |
| BL | 13 | 13 |
| CS | 5 | sin usar (pin atado en el panel) |

Por eso **cada unidad necesita su `identidad.h`** y una verificación propia.
Compilar con los valores por defecto para una unidad que no corresponde da un
síntoma muy concreto y engañoso:

> **Se enciende el backlight pero la pantalla queda en negro.**
>
> Es exactamente lo que pasa: `TFT_BL` suele coincidir (GPIO 13), así que la
> luz de fondo funciona y parece que la pantalla está "encendida". Pero como
> `DC` y `RST` no llegan al panel, nunca recibe comandos y no dibuja nada.

### Checklist de verificación por unidad

1. **Monitor serie al arrancar** — los cuatro sensores deben responder
   (`[SENS] ... OK`). Si responden, los buses I2C están bien cableados.
2. **Autotest** (`t`) — escanea ambos buses y confirma las direcciones.
3. **Mirar la pantalla** — debe mostrar lecturas legibles.
   **Este paso no se puede saltear.** El log dice `[PANT] Pantalla lista`
   aunque no haya imagen, porque TFT_eSPI no reporta errores de cableado:
   inicializa y devuelve sin protestar.
4. **Prueba de calor** — para confirmar el mapeo de estratos (ver abajo).

> Las direcciones I2C **sí son iguales** en todas las unidades verificadas.
> Lo que varía es el display.

---

## Cómo verificar el mapeo de estratos

El autotest (`t`) confirma que los sensores responden en los **pines y
direcciones correctos**. Lo que **no** puede decir es cuál de los tres SHT31
físicos es el ALTO, cuál el MEDIO y cuál el BAJO: eso depende de cómo se armó
cada unidad, y la sonda está cerrada.

### Por qué hay que verificarlo

Las fuentes del proyecto se contradecían:

| Fuente | Fecha | `0x45` (bus 0) es… |
|---|---|---|
| `interior_V2_3niveles/sensors.py` (MicroPython) | 22/11/2025 | MEDIO |
| `Sensor_interior_e_niveles_V2/conexiones.txt` ("nuevo diagrama seguro") | 18/03/2026 | **BAJO** |

El firmware v3 sigue el **diagrama más nuevo**. Si la unidad se armó con la
convenión anterior, el gradiente vertical queda invertido y las conclusiones
agronómicas salen al revés.

### La prueba — 2 minutos, sin abrir la sonda

1. Dejar la sonda en reposo y anotar las tres temperaturas (comando `t`).
2. **Calentar solo el extremo inferior** de la carcasa: con la mano, soplando
   aire caliente, o apoyándola un momento sobre algo templado.
   **No usar fuentes de calor fuertes.**
3. Volver a leer a los 60–90 segundos.

**El canal que sube primero y con más pendiente es el sensor de ese extremo.**

| Resultado | Interpretación |
|---|---|
| Sube **BAJO** | El mapeo está correcto. No tocar nada. |
| Sube **MEDIO** | Están cruzados. Ver abajo. |

Repetir calentando el **extremo superior** como control: debería subir ALTO.

### Si están cruzados

Cambiar una línea en `config.h`:

```c
#define SWAP_MEDIO_BAJO   1
```

Recompilar y reflashear. No toca nada más: los buses, las direcciones y el
resto del firmware quedan igual.

---

## Recuperación en campo

Si la sonda parece colgada, **primero probar esto antes de desmontar nada**:

| Síntoma | Qué hacer |
|---|---|
| Pantalla congelada tras guardar la WiFi | Esperar hasta **2 minutos**: puede estar probando la red. Mirar si dice `CONECTANDO`. |
| Sigue sin nada | **Encender y mantener BOOT 4 segundos** → se abre el portal |
| Sigue sin nada | Cortar la luz y volver a ponerla, y repetir el paso anterior |
| Sigue sin nada | Conectar al USB y mirar el monitor serie (tabla de abajo) |

### Las tres protecciones que trae el firmware

1. **Ventana de arranque (4 s).** Justo al encender, la sonda muestra un aviso
   y espera. Si se mantiene BOOT en esos 4 segundos, se abre el portal **antes**
   de intentar conectar a WiFi. Es lo único que permite recuperar el equipo si
   las credenciales guardadas hacen fallar la conexión.

2. **Cancelación durante la conexión.** Mientras prueba la red se ve
   `CONECTANDO`, el intento y el tiempo transcurrido. Mantener BOOT en ese
   momento cancela la conexión y abre el portal.

3. **Modo seguro.** Si la sonda arranca **3 veces seguidas sin lograr WiFi**,
   deja de insistir y abre el portal sola. Sin esto, una clave mal tecleada deja
   al equipo chocando contra la misma pared en cada arranque — y eso se ve
   exactamente como un cuelgue que el corte de luz no arregla.

### Diagnóstico por monitor serie

```bash
python herramientas\escuchar_serie.py COM6 30
```

| Qué se ve | Qué significa |
|---|---|
| Nada, pero `esptool` conecta | El chip está en **modo descarga**: GPIO0 a masa |
| `rst:0x5` (BROWNOUT) repetido | **Alimentación débil** al transmitir WiFi |
| `rst:0x7` / `rst:0x8` o backtrace de panic | Crash loop, probablemente en `WiFi.begin()` |
| `[BOOT] Ventana de configuracion...` | Está bien. Mantener BOOT en esos 4 s |
| `[BOOT] 3 arranques seguidos sin WiFi. Modo seguro.` | Se abrió solo para que lo revises |
| `[WIFI] Intento 1/3 ...` y después avanza | Solo tarda, no está colgado |

> **El brownout es la causa clásica de "se colgó en campo y el corte de luz no lo
> arregla".** El WiFi pica ~350 mA al transmitir. En laboratorio, con cable corto y
> buena fuente, anda siempre. En campo, con un cable largo o una fuente justa, la
> tensión cae y el chip se resetea solo en bucle. La causa es la instalación, no
> el firmware.

---

## Identidad por unidad (varias sondas)

Cada sonda lleva su propio `device_id`. **No hay que editar el código** para
cambiarlo: se crea un archivo `identidad.h` junto al sketch, con lo mínimo:

```c
#pragma once
#define DEFAULT_DEVICE_ID   "estratos_02"
```

Al compilar, si `identidad.h` existe su valor manda sobre el de `config.h`. Un
solo código para todas las unidades, una identidad por archivo.

| Situación | Qué pasa |
|---|---|
| Con `identidad.h` | Usa ese `device_id` como valor de fábrica |
| Sin `identidad.h` | Usa `DEFAULT_DEVICE_ID` de `config.h` (`estratos_01`) |

También se pueden sobreescribir `DEFAULT_API_URL`, `DEFAULT_API_KEY`,
`DEFAULT_WIFI_SSID` y `DEFAULT_WIFI_PASS` desde el mismo archivo.

> **`identidad.h` es de UNA unidad y no se sube al repositorio común** (está en
> `.gitignore`). Se crea al momento de compilar cada sonda.
>
> Recordar que el `device_id` **también se puede cambiar en caliente** desde el
> portal, sin recompilar. `identidad.h` sirve para dejarlo definido de fábrica y
> no tener que acordarse después.

---

## Configuración (portal cautivo)

Nada se compila en el código: todo se cambia en caliente y vive en **NVS**,
así que sobrevive cortes de luz y reflasheos.

### Abrir el portal

> **Importante:** el botón BOOT (GPIO0) es *strapping pin*. Si lo mantenés
> presionado **al energizar**, el ESP32 entra en modo descarga y **no ejecuta
> el firmware**. Hay que presionarlo **con la sonda ya encendida**.

- **Mantener BOOT 3 segundos** con la sonda corriendo → se abre el AP.
- Pulsación **corta** → alterna la pantalla de diagnóstico.

La pantalla muestra el nombre de la red y la URL:

```
Red:  SONDA-<device_id>
URL:  http://192.168.4.1/
```

El captive portal abre solo al conectar el celular. Se puede configurar:

| Campo | Qué controla |
|---|---|
| SSID / contraseña | red WiFi |
| ID del dispositivo | identificación en la API (varias sondas) |
| URL de la API | endpoint PHP de destino |
| API key | autenticación |
| Segundos entre lecturas | frecuencia de muestreo y envío (10 – 86400) |
| Ganancia del TSL2561 | 1x / 16x |
| Tiempo de integración | 13.7 / 101 / 402 ms |
| Factor de corrección de lux | calibración contra luxómetro de referencia |
| Pantalla | encendida / apagada |

También hay una página **/status** con el diagnóstico completo, útil para
verificar una unidad sin cable.

**Si la unidad nunca fue configurada** (sin SSID en NVS) abre el portal sola.

---

## Diagnóstico por serie

Conectar a 115200 baud y enviar un carácter:

| Tecla | Acción |
|---|---|
| `t` | autotest de sensores (escanea los dos buses I2C y lee todo) |
| `i` | informe de diagnóstico completo |
| `p` | abrir portal de configuración |
| `r` | reiniciar |
| `f` | restaurar valores de fábrica (borra config **y contadores**) |

---

## Cortes de luz vs. cuelgues

Como la sonda está alimentada de la red eléctrica, los cortes son un dato
operativo importante. El firmware **los cuenta aparte** y los distingue de los
problemas del propio firmware:

| Contador | Significado |
|---|---|
| `power_on` | arranques por **corte/restablecimiento de luz** |
| `brownout` | arranques por **caída de tensión** |
| `crash_panic` | **cuelgue**: excepción o panic |
| `wdt_reset` | **cuelgue**: watchdog (tarea o interrupción) |
| `sw_reset` | reinicio pedido por software (portal, comando `r`) |
| `boot_total` | arranques totales |

Si `power_on` sube y `crash_panic`/`wdt_reset` no, la red eléctrica es la
responsable. Si suben los de cuelgue, el firmware necesita atención.

Todos estos contadores se envían en cada lectura dentro del bloque
`diagnostics`, así que el backend puede graficar la frecuencia de cortes.
Al no haber RTC, la **hora real de cada evento la asigna la base de datos**
al recibir el registro; el dispositivo envía segundos desde el arranque.

---

## Robustez

Pensado para que una sonda colgada nadie la pueda reiniciar a mano:

1. **Task WDT de ESP-IDF** (60 s) — dispara panic y reinicio si `loop()`
   deja de alimentarlo. El motivo queda registrado (`TASK_WDT`).
2. **Supervisor por `esp_timer`** (600 s) — corre en una tarea propia de alta
   prioridad en el core 0, así que se dispara **aunque `loop()` esté trabado en
   el core 1** o aunque el Task WDT esté saturado. Es el backstop final.
3. **Reinicio controlado** — 8 errores consecutivos de lectura/envío → `ESP.restart()`.
4. **Timeouts en todo** — I2C con `setTimeOut(50 ms)`, HTTP con timeout propio.
   Ninguna operación puede bloquear indefinidamente.
5. **Validación física** — temperaturas fuera de −40…125 °C o humedad fuera de
   0…100 % se descartan como lecturas corruptas.
6. **CRC en los SHT31** — cada palabra se valida con CRC-8.
7. **Auto-rango en la luz** — si el TSL2561 satura, baja la integración y
   reintenta, y lo avisa en el payload.
8. **Backoff en WiFi** — reintentos con espera progresiva, porque tras un corte
   de luz la sonda suele volver **antes** que el router.

---

## Estructura

```
sonda_estratos_v3/
├── sonda_estratos_v3.ino   orquestador + FSM + botón + comandos serie
├── config.h                pines y límites (lo único que depende del hardware)
├── settings.h/.cpp         NVS: configuración editable + contadores
├── sensors.h/.cpp          SHT31 x3 + TSL2561 (autotest incluido)
├── display_ui.h/.cpp       ST7789: lecturas, diagnóstico, portal
├── net_wifi.h/.cpp         conexión STA con backoff
├── config_portal.h/.cpp    portal cautivo de configuración
├── uploader.h/.cpp         POST JSON a la API PHP
├── diagnostics.h/.cpp      memoria, uptime, motivos de reset
├── watchdog.h/.cpp         Task WDT + supervisor esp_timer
└── tft_setup.h             configuración de TFT_eSPI (no toca la librería)
```

---

## Payload enviado a la API

Compatible con el formato que ya consume el backend, ampliado:

```json
{
  "device_id": "estratos_01",
  "api_key": "…",
  "sensor_readings": [{
    "estrato_alto":  { "temperature": 23.4, "humidity": 67.2 },
    "estrato_medio": { "temperature": 22.1, "humidity": 71.0 },
    "estrato_bajo":  { "temperature": 21.8, "humidity": 73.5 },

    "luminosity":    1240,
    "infrared":        48,
    "full_spectrum":  327,

    "light_sensor": {
      "saturated": false, "gain": 16,
      "integration": 1010, "scale": 1.000
    },

    "timestamp": 172800,
    "uptime_s":  172800,

    "diagnostics": {
      "firmware": "3.0.0",
      "reset_reason": "POWERON",
      "boot_count": 42,
      "power_on": 12,
      "brownout": 1,
      "crash_panic": 0,
      "wdt_reset": 1,
      "sw_reset": 3,
      "upload_ok": 40, "upload_fail": 2,
      "read_ok": 42, "read_fail": 0,
      "free_heap": 187232, "min_free_heap": 171000,
      "rssi": -61
    }
  }]
}
```

> `timestamp` son segundos desde el arranque (no hay RTC). La hora real la
> asigna la base de datos al recibir el registro.

---

## Seguridad de la conexión (TLS)

La URL de la API usa `https`, así que el tráfico **siempre va cifrado**. Pero hay
una diferencia que conviene tener presente:

| Modo | Qué pasa | Cuándo usarlo |
|---|---|---|
| **Por defecto** (sin `API_ROOT_CA`) | Se cifra pero **no se verifica** el certificado del servidor (`setInsecure()`). Quien se interponga en la red podría suplantar la API y capturar el `api_key`. | Instalación detrás de una red propia, o cuando el emisor de certificados pueda cambiar. |
| **Con `API_ROOT_CA`** | Se valida el certificado contra el emisor embebido. | Cuando se quiera autenticación real del servidor. |

Para activar la verificación, descomentar `API_ROOT_CA` en `config.h` y pegar el
certificado raíz PEM del emisor (para Let's Encrypt, ISRG Root X1).

> **Precaución para equipos de difícil acceso:** si el servidor cambia de emisor
> de certificados y el emisor nuevo no está embebido, la sonda deja de poder subir
> datos hasta que se reflashee. El default prioriza la tolerancia a fallos.

---

## Verificación en hardware

El firmware se flasheó en la sonda real y se verificó en vivo por monitor serie.
Los cuatro sensores responden en las direcciones esperadas:

```
[SENS] SHT31 ALTO   @0x44 bus0  OK
[SENS] SHT31 BAJO   @0x45 bus0  OK
[SENS] SHT31 MEDIO  @0x44 bus1  OK
[SENS] TSL2561 ID: 0x50
[SENS] TSL2561     @0x39 bus1  OK
[SENS] Todos los sensores listos.
```

### Bug encontrado y corregido en esa verificación

El primer flasheo entró en **crash loop**: se reiniciaba ~2 segundos después de
`[BOOT] Sin SSID configurado. Abriendo portal.`, con

```
rst:0x8 (TG1WDT_SYS_RESET)   →  ESP_RST_INT_WDT
```

**Causa:** `net.begin()` arrancaba el driver WiFi en modo **estación** y
`portal.begin()` lo cambiaba a modo **AP** sin apagarlo antes. Ese cambio de
modo con el driver corriendo bloqueaba el CPU y disparaba el *interrupt watchdog*
(el Task WDT no llegaba a avisar porque el propio manejador de interrupciones
estaba bloqueado).

**Corrección:** transición limpia en `ConfigPortal::begin()`:

```cpp
WiFi.disconnect(true);
WiFi.mode(WIFI_OFF);
delay(100);
WiFi.mode(WIFI_AP);
```

Sumado a que `setup()` ya no arranca el driver en modo estación si va a abrir el
portal. Así también queda cubierto abrir el portal con el comando `p` estando
conectado, que chocaba contra el mismo problema.

### Advertencia sobre el contador de cortes de luz

Un reset manual con el **botón EN/BOOT de la placa** también puede reportarse
como `POWERON_RESET` y sumar 1 al contador de cortes de luz. En operación real
esto no importa (nobody toca la sonda dentro de la carcasa), pero **sí importa
durante las pruebas de banco**: hacer el test de cortes de luz antes de poner la
sonda en servicio, y tomar la lectura de `boot_total` como línea de base recién
al final.

---

## Notas de la versión

- Se descartó la **cola de datos offline**: sin RTC, las lecturas acumuladas
  recibirían una hora incorrecta y serían más engañosas que útiles. Si algún
  día se agrega un **DS3231**, se puede reincorporar sin tocar el resto.
- El firmware **reemplaza** el que tenía la placa (v2.0, origen
  `FITBA_1\Sensor 3 niveles`). El backup íntegro de la flash está en
  `../backups/sonda_flash_backup_4MB.bin` y es restaurable con `esptool`.
