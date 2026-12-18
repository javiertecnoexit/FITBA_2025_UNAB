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
| **Estado** | ✅ Verificada |
| **device_id** | `estratos_01` |
| **Firmware** | v3.0.0 (Arduino) |
| **Chip** | ESP32-D0WD-V3, flash 4 MB |
| **MAC** | `54:43:b2:d1:d9:98` |
| **Puente USB** | CH9102, serie `5698005634` |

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
| Botón BOOT (configuración) | 0 | ✅ |

**Mapeo de estratos:** sin verificar con prueba de calor. Asumido según el
diagrama más nuevo.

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
