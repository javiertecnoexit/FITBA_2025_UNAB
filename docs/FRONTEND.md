# Frontend — requerimientos del dashboard

Qué necesita mostrar la interfaz y qué consultas resuelven cada parte.
Pensado para quien haga el dashboard, sin necesidad de leer el firmware.

---

## 1. Pantallas sugeridas

| Pantalla | Contenido | Prioridad |
|---|---|---|
| **Resumen** | Estado de todas las sondas, última lectura, alertas | Alta |
| **Detalle de sonda** | Serie temporal de las 3 temperaturas, 3 humedades y luz | Alta |
| **Perfil vertical** | Cómo varía T/H entre alto, medio y bajo | Alta (es el valor del proyecto) |
| **Energía** | Cortes de luz, cuelgues, salud del equipo | Media-alta |
| **Histórico** | Comparación entre períodos, exportación CSV | Media |
| **Administración** | Altas de sondas, ubicaciones, configuración | Media |

---

## 2. Resumen (pantalla principal)

Una tarjeta por sonda con:

- `device_id` y nombre/ubicación
- Última lectura: temperatura del estrato medio y hora
- Indicador de estado (ver §7)
- Señal WiFi (`rssi`) y versión de firmware
- Último corte de luz

```sql
SELECT d.device_id, d.nombre, d.ubicacion, d.ultima_lectura_utc,
       d.firmware_version, l.temp_medio, l.hum_medio, l.luminosity, l.rssi
FROM dispositivos d
LEFT JOIN lecturas l ON l.id = (
    SELECT l2.id FROM lecturas l2 WHERE l2.dispositivo_id = d.id
    ORDER BY l2.fecha_utc DESC LIMIT 1
)
WHERE d.activo = 1
ORDER BY d.nombre;
```

---

## 3. Detalle de sonda — series temporales

### 3.1 Temperatura de los tres estratos

Es **el gráfico central del proyecto**. Tres líneas en el mismo eje:

```
temp_alto   (superior)
temp_medio  (intermedio)
temp_bajo   (inferior)
```

Comportamiento esperado en un cultivo protegido: el aire caliente asciende, así
que normalmente `temp_alto > temp_medio > temp_bajo`. **Inversiones de ese
orden son informativas** (ventilación, calefacción al suelo, humedad alta) y
merecen destacarse visualmente en vez de ocultarse.

> **Escala vertical:** el payload **no** trae la altura en metros de cada
> estrato. Si el frontend quiere mostrar un perfil con escala real, esa
> distancia debe configurarse por sonda en `dispositivos` (campo a agregar si
> hace falta).

### 3.2 Humedad de los tres estratos

Mismo planteo, tres líneas. Útil sobre todo para ver **gradiente de humedad**
(el suelo emite vapor y el estrato bajo suele ser más húmedo).

### 3.3 Luz

Gráfico aparte, **escala propia** (no mezclar con temperatura).

- Serie principal: `luminosity` (escala logarítmica recomendada, la luz ambiental
  varía de 0 a ~40 000 lux)
- Opcional: ratio `infrared / full_spectrum` como indicador de calidad de la luz

> **No graficar `infrared` ni `full_spectrum` como "iluminación".** Son cuentas
> ADC crudas sin calibrar. Ver [`SENSORES.md`](SENSORES.md).

### Rango de tiempo

Soportar al menos: última hora · 24 h · 7 días · 30 días · rango personalizado.
Para rangos amplios usar `lecturas_agregadas` en vez del crudo (ver
[`BASE_DE_DATOS.md`](BASE_DE_DATOS.md#5-tabla-lecturas_agregadas-opcional-recomendada)).

---

## 4. Perfil vertical (lo distintivo del proyecto)

Visualización del gradiente entre los tres niveles. Opciones útiles:

- **Gráfico de barras horizontales** con el valor actual de cada estrato
- **Curva vertical** con los tres puntos interpolados
- **Diferencia** `temp_alto − temp_bajo` como serie, que es lo que realmente
  interesa agronómicamente (estratificación térmica)

```sql
SELECT fecha_utc,
       temp_alto, temp_medio, temp_bajo,
       (temp_alto - temp_bajo) AS delta_termico,
       hum_alto, hum_medio, hum_bajo,
       (hum_alto - hum_bajo) AS delta_humedad
FROM lecturas
WHERE dispositivo_id = ? AND fecha_utc >= ? AND fecha_utc <= ?
ORDER BY fecha_utc;
```

---

## 5. Cortes de luz

> **Requisito explícito del proyecto:** la sonda se alimenta de la red eléctrica
> y se apaga con cada corte. Se quiere medir **con qué frecuencia ocurren** para
> decidir si merece alguna acción (UPS, estabilizador, revisión de instalación).

### Lo que hay que saber

Los contadores del firmware son **acumulativos y persistentes**. Para saber
cuántos cortes hubo en un período hay que **restar** el valor anterior al actual.

**Forma simple:** usar la tabla `eventos_sistema`, que ya tiene el delta
calculado por la API (ver [`BASE_DE_DATOS.md`](BASE_DE_DATOS.md#4-tabla-eventos_sistema)).

### Vistas necesarias

1. **Conteo por período** — barras mensuales de cortes de luz
2. **Línea de tiempo** — cuándo ocurrió cada corte
3. **Duración del corte** — diferencia entre `fecha_utc` de un evento `power_on`
   y la última lectura anterior (cuánto tiempo estuvo sin datos)
4. **Comparación entre sondas** — ¿falla toda la instalación o solo un punto?
5. **Cortes vs. cuelgues** — distingue problemas eléctricos de problemas del
   firmware. Es la diferencia clave del diseño.

```sql
-- Cortes por mes
SELECT DATE_FORMAT(fecha_utc, '%Y-%m') AS mes, SUM(cantidad) AS cortes
FROM eventos_sistema
WHERE dispositivo_id = ? AND tipo = 'power_on'
GROUP BY mes ORDER BY mes DESC;

-- Cuelgues (si esto sube, el firmware falla; no es la electricidad)
SELECT DATE_FORMAT(fecha_utc, '%Y-%m') AS mes,
       SUM(CASE WHEN tipo = 'crash'    THEN cantidad ELSE 0 END) AS panics,
       SUM(CASE WHEN tipo = 'watchdog' THEN cantidad ELSE 0 END) AS watchdogs
FROM eventos_sistema
WHERE dispositivo_id = ?
GROUP BY mes ORDER BY mes DESC;
```

### Estimación de duración de un corte

La sonda no sabe cuánto estuvo apagada (no tiene reloj). Pero la API sí puede
estimarlo: la diferencia entre la `fecha_utc` de la última lectura **antes** del
corte y la `fecha_utc` del evento `power_on` **es** la duración del corte.

---

## 6. Salud del dispositivo

Panel de diagnóstico por sonda, para detectar problemas antes de que se pierdan
datos:

| Indicador | Fuente | Cuándo alertar |
|---|---|---|
| Silencio | `ultima_lectura_utc` | Más de 3× el intervalo sin datos |
| Señal WiFi | `rssi` | < −80 dBm sostenido |
| Memoria | `free_heap` / `min_free_heap` | `min_free_heap` < 50 KB |
| Cuelgues | `crash_panic` + `wdt_reset` | Cualquier incremento sostenido |
| Fallos de envío | `upload_fail` | Ratio > 10 % |
| Fallos de lectura | `read_fail` | Cualquier incremento sostenido |
| Firmware | `firmware` | Diferente de la última versión |

---

## 7. Estados de una sonda

La interfaz debe distinguir claramente:

| Estado | Criterio | Color sugerido |
|---|---|---|
| **OK** | Última lectura < 3× intervalo | Verde |
| **Demorada** | Entre 3× y 10× el intervalo | Ámbar |
| **Sin conexión** | > 10× el intervalo | Rojo |
| **Luz saturada** | `light_sensor.saturated = true` | Ámbar (no es error) |
| **Sensor fallando** | `read_fail` creciendo | Ámbar |

> **`luz_saturado = true` NO es un fallo.** Significa que hay mucha luz y el
> sensor llegó al tope de su rango. La lectura de lux es poco confiable en ese
> punto, pero el equipo está bien. No mostrarlo como error.

---

## 8. Manejo de tiempo (crítico)

> **La sonda no tiene reloj.** El campo `timestamp` del payload son segundos
> desde el arranque, **no una fecha**.
>
> La fecha de cada punto del gráfico es **`fecha_utc`**, la que asignó la API al
> recibir la lectura.

Reglas para el frontend:

1. Ordenar y graficar **siempre** por `fecha_utc`, nunca por `timestamp`.
2. Mostrar en zona horaria local, almacenar en UTC.
3. Ante un hueco en la serie, **no interpolar**: mostrarlo como hueco.
   Un hueco puede ser un corte de luz, y eso es información.
4. Si se muestra `uptime_s`, presentarlo como "tiempo desde el último arranque",
   no como fecha.

---

## 9. Multi-dispositivo

Todo el dashboard debe ser multi-sonda desde el inicio:

- Selector de sonda en la cabecera
- Comparación de varias sondas en un mismo gráfico (útil para ver gradientes
  entre invernaderos)
- Filtros por ubicación
- Alarma global: cualquier sonda en estado "Sin conexión"

---

## 10. Exportación

Solicitan frecuentemente:

- **CSV** de un rango de fecha y una o varias sondas
- **PNG/PDF** de un gráfico para reportes

Columnas sugeridas del CSV, en este orden:

```
device_id, fecha_utc, temp_alto, hum_alto, temp_medio, hum_medio,
temp_bajo, hum_bajo, luminosity, infrared, full_spectrum, luz_saturado, rssi
```

---

## 11. Supuestos que el frontend NO debe hacer

| ❌ No asumir | ✅ En su lugar |
|---|---|
| Que `timestamp` es una fecha | Usar `fecha_utc` |
| Que las lecturas llegan cada 10 minutos exactos | El intervalo es configurable y puede cambiar |
| Que siempre hay 3 estratos válidos | Puede haber huecos por fallo de sensor |
| Que `luminosity` es siempre válido | Verificar `luz_saturado` |
| Que `infrared`/`full_spectrum` son lux | Son cuentas crudas |
| Que una sonda = un dispositivo físico siempre | `device_id` es configurable en campo |
| Que los contadores empiezan en 0 | Pueden ser altos si la sonda ya corrió |
| Que faltan campos = error | El firmware agrega campos en versiones nuevas |
