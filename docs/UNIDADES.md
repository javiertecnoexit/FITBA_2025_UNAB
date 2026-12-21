# Registro de unidades

Cada sonda puede tener su propio cableado y necesita su propia configuración.
Este archivo es el registro de **lo verificado en cada unidad física**.

> **Regla:** una unidad nueva no se da por buena hasta pasar el checklist de
> [`firmware/sonda_estratos_v3/README.md`](../firmware/sonda_estratos_v3/README.md#checklist-de-verificación-por-unidad).
> Los pines de pantalla varían entre unidades, así que nada se asume.

---

## ¿Por qué un registro?

Al migrar la segunda sonda se descubrió que **no todas las unidades están
cableadas igual**, aunque sean del mismo diseño y estuvieran armadas con el
mismo criterio. Los buses I2C coinciden, pero los pines de la pantalla no.

Eso significa que un firmware compilado para una unidad puede dejar la pantalla
en negro en otra — con el resto funcionando perfecto. Sin registro, ese fallo
es confuso.

---

## sonda_01 — `estratos_01`

| | |
|---|---|
| **Estado** | ✅ Verificada — **reemplazada por placa nueva** |
| **Causa del fallo original** | ✅ **RESUELTA: alimentación insuficiente** |
| **device_id** | `estratos_01` (se conserva la serie de datos) |
| **Firmware** | v3.0.0 (Arduino) |
| **Placa actual** | ESP32-D0WD-V3 rev **3.1**, flash 4 MB |
| **MAC** | `20:50:0d:ce:64:a8` |
| **Puente USB** | **CH340** (COM9) |
| **Backup de la placa nueva** | `backups/sonda_1_reemplazo_flash_backup.bin` (SHA256 `1E5C963F…E95A49`) |

### 🔴 Lo que causó el fallo en campo — y qué NO era

La sonda original quedó inalcanzable al configurar la WiFi en campo: se colgaba y
no salía ni con reset ni cortando la alimentación. Se reprodujo en banco con la
placa de reemplazo:

```
[BOOT] Sin SSID configurado. Abriendo portal.
[BOOT] La sonda sigue midiendo con el portal abierto.
rst:0x3 (SW_RESET)  →  Motivo: BROWNOUT
Arranques: 84 → 85 → 86 → 87 → 88  en 80 segundos
```

**Moría exactamente en `WiFi.softAP()`**, justo cuando el radio arranca. Todo lo
anterior —serie, NVS, pantalla, sensores, ventana de arranque— funcionaba.

| Hipótesis | Resultado |
|---|---|
| Firmware colgado | ❌ Descartado: hay reset real con motivo registrado |
| Credenciales corruptas | ❌ No había WiFi configurado |
| Pines mal asignados | ❌ Verificados contra la unidad original |
| GPIO0 a masa | ❌ Arrancaba y corría hasta el WiFi |
| Potencia de transmisión WiFi | ❌ Probado a 8 dBm: no cambió nada |
| **Alimentación insuficiente** | ✅ **Confirmada** |

**Lo que la resolvió:** cambiar el cable USB y usar una base con alimentación
externa. **Mismo firmware**, cero brownouts.

> **Lección:** un cuelgue que sobrevive a un corte de alimentación no es un
> cuelgue de firmware. Y el WiFi del ESP32 pica ~350 mA al transmitir: con cable
> fino o fuente justa, la tensión se desploma justo en ese momento y el equipo
> entra en bucle de brownout. Se ve exactamente como un equipo muerto.

### Cableado verificado

| Función | Pines | Estado |
|---|---|---|
| I2C0 SDA / SCL | 21 / 22 | ✅ |
| SHT31 ALTO @ `0x44` (ADDR→GND) | bus 0 | ✅ |
| SHT31 BAJO @ `0x45` (ADDR→VDD) | bus 0 | ✅ |
| I2C1 SDA / SCL | 26 / 27 | ✅ |
| SHT31 MEDIO @ `0x44` | bus 1 | ✅ |
| TSL2561 @ `0x39` | bus 1 | ✅ |
| ST7789 SCLK / MOSI / MISO | 18 / 23 / 19 | ✅ |
| ST7789 **CS / DC / RST** | **5 / 16 / 17** | ✅ |
| Backlight (BL) | 13 | ✅ |

**Mapeo de estratos:** verificado por prueba de calor sobre la unidad original:
calentando el extremo inferior solo respondió `BAJO` (+10,8 °C).
`SWAP_MEDIO_BAJO 0`.

---

## sonda_02 — `estratos_02`

| | |
|---|---|
| **Estado** | ✅ Verificada |
| **device_id** | `estratos_02` |
| **Firmware** | v3.0.0 (Arduino). Antes corría **MicroPython v1.26.0** |
| **Chip** | ESP32-D0WD-V3, flash 4 MB |
| **MAC** | `08:3a:f2:0a:e8:c0` |
| **Puente USB** | CH9102, serie `5A58036535` |
| **Backup de flash** | `backups/sonda_2_flash_backup_4MB.bin` (SHA256 `CF324E03…E1C30D6`) |

### Cableado verificado

| Función | Pines | Estado |
|---|---|---|
| I2C0 SDA / SCL | 21 / 22 | ✅ |
| SHT31 ALTO @ `0x44` (ADDR→GND) | bus 0 | ✅ |
| SHT31 BAJO @ `0x45` (ADDR→VDD) | bus 0 | ✅ |
| I2C1 SDA / SCL | 26 / 27 | ✅ |
| SHT31 MEDIO @ `0x44` | bus 1 | ✅ |
| TSL2561 @ `0x39` | bus 1 | ✅ |
| ST7789 SCLK / MOSI | 18 / 23 | ✅ |
| ST7789 **CS** | no usado (pin atado en el panel) | ✅ |
| ST7789 **DC / RST** | **15 / 4** ⚠️ distinto de la sonda 1 | ✅ |
| Backlight (BL) | 13 | ✅ |

**Mapeo de estratos:** ✅ verificado con prueba de calor. Se calentó el extremo
inferior de la carcasa y solo respondió el canal `BAJO` (+10,8 °C, humedad de
68 % a 43 %). El sensor físico de abajo es el que el firmware llama BAJO.
**No hace falta `SWAP_MEDIO_BAJO`.**

### Observaciones

- El firmware MicroPython original configuraba el display con `dc=GPIO15`,
  `reset=GPIO4`, `bl=GPIO13` y `cs=None`. Los pines de I2C eran los mismos
  que ahora.
- El código MicroPython traía **dos versiones del mapeo de estratos** con
  `0x45` asignado a MEDIO en una y a BAJO en otra. La prueba de calor zanjó la
  duda: es BAJO.
- Su `device_id` original era `estratos_01`, **colisionando con la sonda 1**.

---

## Plantilla para una unidad nueva

```markdown
## sonda_NN — `estratos_NN`

| | |
|---|---|
| Estado | ⬜ Sin verificar |
| device_id | estratos_NN |
| Firmware | v3.0.0 |
| Chip | ESP32-D0WD-V3, flash 4 MB |
| MAC | |
| Puente USB | |
| Backup de flash | |

### identidad.h
    #define DEFAULT_DEVICE_ID   "estratos_NN"
    #define TFT_DC    ???
    #define TFT_RST   ???

### Checklist
- [ ] Backup de la flash ANTES de flashear
- [ ] Los 4 sensores responden (autotest `t`)
- [ ] La pantalla muestra lecturas legibles
- [ ] Prueba de calor: mapeo de estratos confirmado
- [ ] Contadores en cero (comando `f`)
```
