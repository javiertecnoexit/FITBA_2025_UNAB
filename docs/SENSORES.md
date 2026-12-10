# Sensores — especificación y semántica

Qué mide cada sensor, con qué precisión, y cómo interpretar los datos.
Necesario para validar en la API y para mostrar correctamente en el frontend.

---

## 1. Resumen del hardware

| Sensor | Cantidad | Medidas | Bus |
|---|---|---|---|
| **Sensirion SHT31** | 3 | Temperatura + humedad | I2C |
| **AMS TSL2561** | 1 | Luz (lux + 2 canales crudos) | I2C |

Cableado verificado en la sonda real:

| Función | GPIO | Dirección I2C |
|---|---|---|
| Bus 0 — SDA / SCL | 21 / 22 | — |
| SHT31 estrato **alto** | bus 0 | `0x44` |
| SHT31 estrato **bajo** | bus 0 | `0x45` (pin ADDR a VDD) |
| Bus 1 — SDA / SCL | 26 / 27 | — |
| SHT31 estrato **medio** | bus 1 | `0x44` |
| TSL2561 (luz) | bus 1 | `0x39` |

---

## 2. SHT31 — temperatura y humedad

### Especificación del fabricante

| Parámetro | Valor |
|---|---|
| Rango de temperatura | −40 °C … +125 °C |
| Precisión de temperatura | ±0,2 °C (típico en 0–60 °C) |
| Resolución de temperatura | 0,01 °C (el firmware reporta 1 decimal) |
| Rango de humedad | 0 % … 100 % HR |
| Precisión de humedad | ±2 % HR (típico en 20–80 %) |
| Resolución de humedad | 0,01 % (el firmware reporta 1 decimal) |
| Tiempo de respuesta térmico | ~5–30 s según ventilación |
| Tiempo de respuesta humedad | ~4–8 s |

### Lo que hace el firmware

- Medición *single-shot* con repetibilidad alta y **validación CRC-8** por
  palabra. Datos corruptos se descartan, no se reportan.
- **3 reintentos** por sensor con 20 ms de separación.
- **Validación de rango físico:** fuera de −40…125 °C o 0…100 % la lectura se
  descarta como corrupta.
- Si **cualquiera** de los tres SHT31 falla tras los reintentos, **no se envía
  el payload**. No hay lecturas parciales de temperatura/humedad.

### Interpretación para el frontend

- **Valores planos (sin variación) durante horas** sugieren sensor desconectado
  o congelado, no un ambiente estable.
- Un salto de más de 10 °C entre lecturas consecutivas es físicamente
  implausible en un invernadero: probablemente un error puntual.
- La **estratificación térmica** (diferencia alto − bajo) es el dato
  agronómicamente interesante, más que el valor absoluto.

---

## 3. TSL2561 — luminosidad

El TSL2561 tiene **dos canales fotodetectores**. De ahí salen las tres medidas
que pide el proyecto:

| Medida en el payload | Origen | Unidad | Es |
|---|---|---|---|
| `luminosity` | Cálculo sobre CH0 y CH1 | **lux** | Valor de ingeniería, el que se muestra |
| `full_spectrum` | Canal 0 crudo | cuentas 0–65535 | Visible + infrarrojo (la "compuesta") |
| `infrared` | Canal 1 crudo | cuentas 0–65535 | Solo infrarrojo |

> **`infrared` y `full_spectrum` NO son lux.** Son lecturas ADC sin calibrar del
> sensor. Sirven para análisis, no para mostrar como iluminación.

### Cómo se calcula el lux

El firmware implementa **la fórmula oficial de TAOS/AMS** (tabla de umbrales de
ratio CH1/CH0 con coeficientes B/M), no una aproximación lineal. Esto importa
porque la respuesta espectral del sensor no es la del ojo humano: sin la tabla,
la luz solar se sobreestima mucho.

Fórmula simplificada del proceso:

```
ratio = CH1 / CH0
según el ratio se elige un tramo de la tabla oficial
lux = (CH0 · B − CH1 · M) >> 14
```

### Rango y saturación

| Parámetro | Valor |
|---|---|
| Rango de cuentas por canal | 0 … 65535 (16 bits) |
| Ganancia configurable | 1× o 16× |
| Tiempo de integración | 13,7 ms / 101 ms / 402 ms |
| Rango práctico de lux | ~0,1 … ~40 000 lux (según configuración) |

**Auto-rango:** si un canal llega a 65535, el firmware **baja el tiempo de
integración automáticamente y reintenta** (hasta 2 veces). Eso se refleja en
`light_sensor.gain` e `light_sensor.integration`, que reportan el rango
**realmente usado**, no el configurado.

Si `light_sensor.saturated = true`, es porque ya estaba en el rango mínimo y aun
así saturó. **La lectura de lux es poco confiable en ese punto.**

### Calibración

El portal de la sonda permite ajustar:

| Ajuste | Cuándo |
|---|---|
| Ganancia (1× / 16×) | Ambientes muy luminosos → 1×; normal/interior → 16× |
| Integración (13,7 / 101 / 402 ms) | Más integración = más preciso y menos ruido, pero más lento |
| **Factor de corrección de lux** | Comparación contra un luxómetro de referencia. El lux calculado se multiplica por este factor |

El factor se envía en `light_sensor.scale`. **Sirve para saber si la lectura de
una sonda está corregida o no** y para reprocesar datos históricos si se cambia
la calibración después.

### Tres situaciones a distinguir en la API y el frontend

| Situación | Cómo se ve | Significado |
|---|---|---|
| **Oscuridad real** | `luminosity: 0`, `infrared` y `full_spectrum` bajos pero no cero | De noche. Normal |
| **Saturación** | `luz_saturado: true`, `full_spectrum: 65535` | Mucha luz. El lux es poco confiable |
| **Sensor fallando** | `luminosity: 0` **y** `infrared: 0` **y** `full_spectrum: 0` simultáneamente | Los tres en cero a la vez es casi seguro fallo eléctrico, no oscuridad |

> **Regla práctica:** los tres canales en cero exacto al mismo tiempo → marcar
> como sensor en falla. Un canal en cero y los otros con valor → dato válido.

### Ratio IR / total como indicador de calidad

```
ratio = infrared / full_spectrum
```

| Ratio | Interpretación |
|---|---|
| 0,0 – 0,3 | Luz difusa / artificial / cielo cubierto |
| 0,3 – 0,6 | Luz solar indirecta o mixta |
| > 0,6 | Sol directo o sensor sucio/amarillento |

El ratio también sirve para **detectar degradación del sensor**: si con el mismo
entorno el ratio sube de manera sostenida durante meses, probablemente el
dominio del sensor se ensució o se opacó. Es una medición de mantenimiento
preventivo.

---

## 4. Validación sugerida en la API

| Campo | Rango aceptable | Fuera de rango |
|---|---|---|
| `temperature` | −40,0 … 125,0 | Guardar `NULL`, loguear |
| `humidity` | 0,0 … 100,0 | Guardar `NULL`, loguear |
| `luminosity` | 0 … 200000 | Guardar `NULL`, loguear |
| `infrared` | 0 … 65535 | Rechazar el registro (imposible, es uint16) |
| `full_spectrum` | 0 … 65535 | Rechazar el registro (imposible, es uint16) |
| `rssi` | −120 … 0 | Guardar `NULL` |
| `free_heap` | > 0 | Loguear si < 50000 |

> **No rechazar todo el payload por un valor fuera de rango.** Guardar `NULL` en
> ese campo, conservar el resto y registrar la anomalía. Un sensor defectuoso no
> debe hacer perder los datos de los otros siete.

---

## 5. Precisión esperada entre los tres estratos

Los tres SHT31 son del mismo modelo y se calibran de fábrica, pero tienen una
dispersión típica de **±0,1–0,2 °C** entre unidades.

Consecuencia: **diferencias de temperatura entre estratos menores a ~0,3 °C no
son significativas.** Si el frontend muestra el gradiente vertical, conviene
indicarlo visualmente (banda de incertidumbre o nota) para no sobreinterpretar
variaciones de 0,1 °C.
