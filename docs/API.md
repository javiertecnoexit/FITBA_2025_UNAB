# Contrato de la API

Documento normativo. Define exactamente qué envía la sonda, qué debe responder
el servidor y qué debe garantizar la base de datos.

> **Versión del contrato:** `1.0`
> **Firmware asociado:** `sonda_estratos_v3` v3.0.0
> **Comportamiento verificado en hardware real**, no es una especificación teórica.

---

## 1. Endpoint

```
POST https://<host>/api_recibir.php
Content-Type: application/json
```

Un único endpoint. La sonda no usa GET ni otros métodos.

> **Nota sobre el host:** la URL se configura en caliente desde el portal de la
> sonda y se guarda en NVS. No está quemada en el firmware: se puede cambiar sin
> reflashear. Eso también significa que la URL publicada en el firmware es solo
> el valor por defecto.

---

## 2. Autenticación

Hoy viaja **en el cuerpo del JSON**:

```json
"api_key": "..."
```

> ⚠️ **Pendiente de mejorar** (ver [`ROADMAP.md`](../ROADMAP.md)): mover la
> clave a un header `X-API-Key`. Es más limpio, evita que la clave quede
> logueada en los cuerpos de petición y permite rotarla sin tocar el payload.
> Si se hace, debe mantenerse **compatibilidad hacia atrás**: aceptar ambos.

La API debe **validar la clave antes de procesar** y responder `401` si es
incorrecta. Ver [`SEGURIDAD.md`](SEGURIDAD.md).

---

## 3. Cuerpo de la petición

### Estructura

```json
{
  "device_id": "estratos_01",
  "api_key": "…",

  "sensor_readings": [
    {
      "estrato_alto":  { "temperature": 23.4, "humidity": 67.2 },
      "estrato_medio": { "temperature": 22.1, "humidity": 71.0 },
      "estrato_bajo":  { "temperature": 21.8, "humidity": 73.5 },

      "luminosity":    1240,
      "infrared":        48,
      "full_spectrum":  327,

      "light_sensor": {
        "saturated":   false,
        "gain":        16,
        "integration": 1010,
        "scale":       1.000
      },

      "timestamp":  172800,
      "uptime_s":   172800,

      "diagnostics": {
        "firmware":      "3.0.0",
        "reset_reason":  "POWERON",
        "boot_count":    42,
        "power_on":      12,
        "brownout":       1,
        "crash_panic":    0,
        "wdt_reset":      1,
        "sw_reset":       3,
        "upload_ok":     40,
        "upload_fail":    2,
        "read_ok":       42,
        "read_fail":      0,
        "free_heap":  187232,
        "min_free_heap": 171000,
        "rssi":         -61
      }
    }
  ]
}
```

### Por qué `sensor_readings` es un array

Es un array por compatibilidad con el formato v2 que la API ya recibe. En la
práctica **la sonda siempre envía exactamente un elemento**. La API puede
recorrerlo como array (correcto) o tomar el primer elemento (aceptable).

No asumir que siempre habrá uno: si el día de mañana se acumulan lecturas,
viajarían en este array.

---

## 4. Diccionario de campos

### Raíz

| Campo | Tipo | Oblig. | Descripción |
|---|---|---|---|
| `device_id` | string | ✅ | Identificador único de la sonda. Configurable en campo. **Clave natural para la base de datos.** |
| `api_key` | string | ✅ | Credencial de autenticación. |
| `sensor_readings` | array | ✅ | Lecturas contenidas en esta petición. Casi siempre longitud 1. |

### Temperatura y humedad por estrato

Las tres claves `estrato_alto`, `estrato_medio`, `estrato_bajo` tienen idéntica
estructura:

| Campo | Tipo | Unidad | Rango válido | Descripción |
|---|---|---|---|---|
| `temperature` | number (1 decimal) | **°C** | −40,0 … 125,0 | Temperatura del aire en ese nivel |
| `humidity` | number (1 decimal) | **% HR** | 0,0 … 100,0 | Humedad relativa del aire en ese nivel |

> **Orden vertical:** `alto` es el estrato superior (más cerca del techo),
> `bajo` el inferior (más cerca del suelo). El firmware **no** envía la altura
> en metros: si el frontend necesita escala vertical, esa relación vive en la
> base de datos o en configuración, no en el payload.

### Luz

| Campo | Tipo | Unidad | Rango | Descripción |
|---|---|---|---|---|
| `luminosity` | integer | **lux** | 0 … ~40000 | Luminosidad calculada por la tabla oficial TAOS/AMS |
| `infrared` | integer | cuenta cruda | 0 … 65535 | Canal 1 del TSL2561 (infrarrojo) |
| `full_spectrum` | integer | cuenta cruda | 0 … 65535 | Canal 0 del TSL2561 (visible + infrarrojo) |

**Las tres se piden explícitamente.** `luminosity` es el valor de ingeniería;
`infrared` y `full_spectrum` son los canales crudos, útiles para:
- recalcular lux con otra fórmula si se quiere,
- detectar degradación o suciedad en el sensor,
- distinguir luz solar directa de luz difusa (la relación IR/total cambia).

> ⚠️ **`infrared` y `full_spectrum` NO son lux.** Son cuentas ADC sin calibrar.
> No graficarlas como iluminación ni mezclarlas en la misma escala que
> `luminosity`. Ver [`SENSORES.md`](SENSORES.md).

### Metadatos del sensor de luz

| Campo | Tipo | Valores | Descripción |
|---|---|---|---|
| `light_sensor.saturated` | boolean | `true`/`false` | `true` si algún canal llegó a 65535. **La lectura de lux es poco confiable.** |
| `light_sensor.gain` | integer | `1` o `16` | Ganancia usada realmente (puede bajar sola ante saturación) |
| `light_sensor.integration` | integer | `137`, `1010`, `4020` | Tiempo de integración **en décimas de milisegundo**: 137 = 13,7 ms, 1010 = 101 ms, 4020 = 402 ms |
| `light_sensor.scale` | number (3 dec.) | 0,01 … 1000 | Factor de calibración aplicado sobre el lux. 1,000 = sin corrección |

> El campo `integration` está en décimas de ms para ser entero. Almacenarlo
> como entero y dividir por 10 al mostrar.

### Tiempo

| Campo | Tipo | Descripción |
|---|---|---|
| `timestamp` | integer | **Segundos desde el arranque de la sonda. NO es un epoch.** |
| `uptime_s` | integer | Igual que `timestamp`. Redundante a propósito (compatibilidad v2). |

> ## ⚠️ Punto crítico del contrato
>
> **La sonda no tiene reloj (RTC).** No puede saber la fecha ni la hora.
> El valor que manda son segundos de uptime, y **se reinicia a 0 en cada
> arranque**.
>
> **La fecha y hora de la lectura las tiene que asignar la API**, con el reloj
> del servidor, al momento de recibir la petición. Es la única fuente de tiempo
> válida del sistema.
>
> Consecuencias:
> - La columna de tiempo de la tabla de lecturas debe poblarse **en el servidor**.
> - `timestamp`/`uptime_s` conviene guardarlos aparte: permiten calcular cuánto
>   anduvo la sonda desde su último arranque y detectar reinicios.
> - **Nunca** usar `timestamp` para ordenar lecturas por fecha.
> - El reloj del servidor debe estar sincronizado (NTP). Si se desajusta, se
>   desajusta toda la serie temporal.

### Diagnóstico

Permite vigilar la sonda sin acceso físico. Se envía completo en cada lectura.

| Campo | Tipo | Descripción |
|---|---|---|
| `firmware` | string | Versión del firmware (`"3.0.0"`). Permite detectar equipos desactualizados. |
| `reset_reason` | string | Motivo del **último** arranque. Valores en la tabla de abajo. |
| `boot_count` | integer | Arranques totales acumulados. |
| `power_on` | integer | Arranques por **corte/restablecimiento de luz**. |
| `brownout` | integer | Arranques por **caída de tensión**. |
| `crash_panic` | integer | **Cuelgues** del firmware (excepción/panic). |
| `wdt_reset` | integer | **Cuelgues** por watchdog (tarea o interrupción). |
| `sw_reset` | integer | Reinicios pedidos por software (portal, comando). |
| `upload_ok` | integer | Envíos exitosos acumulados. |
| `upload_fail` | integer | Envíos fallidos acumulados. |
| `read_ok` | integer | Lecturas de sensor exitosas acumuladas. |
| `read_fail` | integer | Lecturas de sensor fallidas acumuladas. |
| `free_heap` | integer | Memoria libre actual (bytes). |
| `min_free_heap` | integer | Mínimo de memoria libre desde el arranque (bytes). |
| `rssi` | integer | Señal WiFi en dBm (negativo). `0` si no hay conexión. |

**Todos los contadores son acumulativos y persisten en flash**: sobreviven cortes
de luz. Para saber cuántos eventos hubo en un período, la API debe restar el
valor anterior al actual (ver [`FRONTEND.md`](FRONTEND.md#cortes-de-luz)).

#### Valores posibles de `reset_reason`

| Valor | Categoría | Significado |
|---|---|---|
| `POWERON` | **Alimentación** | Corte y restablecimiento de luz |
| `BROWNOUT` | **Alimentación** | Caída de tensión |
| `PANIC` | **Cuelgue** | Excepción o panic del firmware |
| `TASK_WDT` | **Cuelgue** | Watchdog de tarea |
| `INT_WDT` | **Cuelgue** | Watchdog de interrupción |
| `WDT` | **Cuelgue** | Otro watchdog |
| `SW_RESET` | Controlado | Reinicio pedido por software |
| `EXT_RESET` | Controlado | Reset físico por pin EN |
| `DEEPSLEEP` | — | Despertar de deep sleep (no aplica en v3) |
| `SDIO` / `UNKNOWN` | — | Otros |

> **Separar alimentación de cuelgues** es un requisito del proyecto: se quiere
> medir la frecuencia de cortes eléctricos para decidir si merece alguna acción.

---

## 5. Respuesta del servidor

La sonda es muy simple en esto. Lo único que considera éxito:

| Respuesta | Interpretación para la sonda |
|---|---|
| **`200`** | ✅ Éxito. No reintenta. |
| Cualquier otro código (`400`, `401`, `404`, `500`…) | ❌ Fallo. Reintenta y suma `upload_fail`. |
| Timeout o error de red | ❌ Fallo. Reintenta y suma `upload_fail`. |

**No hay contrato de cuerpo de respuesta.** La sonda no lee la respuesta, solo el
código HTTP. Se puede devolver JSON para depuración, pero es opcional.

> 🔧 **Recomendación:** devolver JSON informativo para facilitar la integración,
> aunque la sonda lo ignore:
>
> ```json
> { "status": "ok", "device_id": "estratos_01", "id": 12345 }
> ```
>
> ```json
> { "status": "error", "code": "invalid_api_key" }
> ```

### Códigos sugeridos

| Código | Cuándo |
|---|---|
| `200` | Registro aceptado |
| `400` | JSON malformado o campos obligatorios ausentes |
| `401` | `api_key` incorrecta |
| `404` | `device_id` desconocido (si se decide validar contra un registro) |
| `413` | Payload demasiado grande |
| `429` | Demasiadas peticiones |
| `500` | Error interno |

---

## 6. Reintentos

Ante un fallo, la sonda reintenta **hasta 3 veces** con espera progresiva:

| Intento | Espera antes |
|---|---|
| 1 | — |
| 2 | 5 segundos |
| 3 | 15 segundos |

Timeout por petición: **10 segundos**. Conexión: **5 segundos**.

Después del tercer intento fallido, **descarta el envío** y pasa al siguiente
ciclo (no acumula cola). El contador `upload_fail` lo registra.

### Implicación obligatoria: idempotencia

Un mismo registro puede llegar **más de una vez** (timeout en la respuesta
después de haberse guardado, por ejemplo). La API debe tolerarlo.

Estrategias aceptables, en orden de preferencia:

1. **Idempotencia real:** aceptar un campo de idempotencia y descartar
   duplicados. *(Requiere cambio de firmware; ver ROADMAP.)*
2. **Deduplicación tolerante:** descartar inserciones cuyo
   `(device_id, timestamp, uptime_s)` sea idéntico al último guardado.
3. **Aceptar duplicados** y que el frontend promedie o descarte. *(Menos
   recomendable: ensucia los promedios y los conteos.)*

> La opción 2 es viable hoy sin tocar el firmware: `uptime_s` + `boot_count`
> identifican casi con certeza una lectura concreta de un arranque concreto.

---

## 7. Frecuencia de envío

Configurable desde el portal de la sonda, entre **10 segundos y 24 horas**.

| Ajuste típico | Intervalo |
|---|---|
| Producción agroclimática | 600 s (10 minutos) |
| Pruebas / calibración | 30 – 60 s |
| Vigilancia de energía | 300 s (5 minutos) |

> La API debe estar preparada para **varios dispositivos** y para que la
> frecuencia cambie en cualquier momento sin aviso. No asumir un intervalo fijo.

---

## 8. Casos borde

| Situación | Qué llega | Qué hacer |
|---|---|---|
| **Sensor de luz saturado** | `light_sensor.saturated = true`, `luminosity` poco confiable | Marcar el punto como "rango excedido" en el gráfico, no como lectura válida |
| **Sensor de luz falló** | `luminosity: 0`, `infrared: 0`, `full_spectrum: 0` | Los tres en cero a la vez es casi seguro fallo, no oscuridad. Ver [`SENSORES.md`](SENSORES.md) |
| **Fallo de un SHT31** | **No se envía el payload.** La lectura completa se descarta | La sonda no manda datos parciales de temperatura/humedad. Un hueco en la serie = lectura inválida |
| **Sin WiFi** | No llega nada | El hueco se ve por ausencia. Los `upload_fail` siguen contando |
| **Primer arranque** | `boot_count: 1` y contadores en 0 o bajos | Normal |
| **Payload con campos desconocidos** | — | **Ignorarlos sin fallar.** El firmware agrega campos en versiones nuevas |

> **Regla de tolerancia:** la API debe **ignorar campos que no conozca** y
> guardar los que sí conozca. Nunca rechazar un payload completo por un campo
> nuevo. Es lo que permite actualizar el firmware sin romper el backend.

---

## 9. Compatibilidad con lo que la API recibe hoy

El formato v2 ya implementado sigue siendo válido. Correspondencia:

| v2 (hoy) | v3 (nuevo) | Estado |
|---|---|---|
| `device_id` | `device_id` | Sin cambio |
| `api_key` | `api_key` | Sin cambio |
| `sensor_readings[]` | `sensor_readings[]` | Sin cambio |
| `estrato_alto/medio/bajo` | igual | Sin cambio |
| `luminosity` | `luminosity` | Sin cambio |
| `timestamp` | `timestamp` | Sin cambio de significado (uptime) |
| — | `infrared` | **Nuevo** |
| — | `full_spectrum` | **Nuevo** |
| — | `light_sensor` | **Nuevo** |
| — | `diagnostics` | **Nuevo** |
| — | `uptime_s` | **Nuevo** |

**Una API que solo guarde los campos v2 sigue funcionando con el firmware v3.**
Pero pierde todo el valor de diagnóstico. Se recomienda soportar el formato
completo antes de desplegar varias sondas.

---

## 10. Dos productores de datos (flota mixta)

**Importante para el desarrollo de la API:** no todo el hardware corre el mismo
firmware. Hay dos implementaciones del mismo proyecto y las dos publican hacia
**el mismo endpoint**.

| | Sondas Arduino (v3) | Sondas MicroPython |
|---|---|---|
| Firmware | `sonda_estratos_v3` v3.0.0 | MicroPython v1.26.0 |
| Payload | **v3 (superconjunto del v2)** | **v2** |
| Qué manda | 3 estratos + `luminosity` + `infrared` + `full_spectrum` + `light_sensor` + `diagnostics` + `uptime_s` | 3 estratos + `luminosity` + `timestamp` |
| Diagnóstico | Sí, completo | No |
| `timestamp` | Segundos desde el arranque | Segundos desde el arranque |

**Formato que envía la versión MicroPython** (verificado sobre el binario real):

```python
payload = {
    'device_id': DEVICE_ID,
    'api_key': API_KEY,
    'sensor_readings': [{
        'estrato_alto':  {'temperature': ..., 'humidity': ...},
        'estrato_medio': {'temperature': ..., 'humidity': ...},
        'estrato_bajo':  {'temperature': ..., 'humidity': ...},
        'luminosity': ...,
        'timestamp': ...
    }]
}
```

### Consecuencia: implementar el v3 alcanza

El formato v3 es **superconjunto estricto** del v2. Una API que acepte el v3
automáticamente acepta el v2, porque las diferencias son campos **adicionales**.

Por eso la regla de tolerancia de §8 es ineludible: **ignorar campos desconocidos
sin fallar**. Es lo que permite que convivan las dos familias de firmware sin
coordinar despliegues.

> **Sobre `timestamp` en ambas versiones:** sigue siendo uptime, nunca un epoch.
> La fecha la asigna el servidor en los dos casos.

## 11. Ejemplo mínimo aceptable

Si por alguna razón llegara un payload recortado, esto es lo indispensable:

```json
{
  "device_id": "estratos_01",
  "api_key": "…",
  "sensor_readings": [
    {
      "estrato_alto":  { "temperature": 23.4, "humidity": 67.2 },
      "estrato_medio": { "temperature": 22.1, "humidity": 71.0 },
      "estrato_bajo":  { "temperature": 21.8, "humidity": 73.5 },
      "luminosity": 1240,
      "timestamp": 172800
    }
  ]
}
```

Ver [`ejemplos/payload_completo.json`](../ejemplos/payload_completo.json) y
[`ejemplos/payload_minimo.json`](../ejemplos/payload_minimo.json).
