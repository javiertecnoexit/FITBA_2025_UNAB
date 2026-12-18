# Roadmap

Estado del proyecto y decisiones pendientes.

> **Última actualización:** 2026-06-10

---

## 1. Estado por componente

| Componente | Estado | Detalle |
|---|---|---|
| **Hardware** | ✅ Verificado | Cableado identificado y confirmado en la sonda real |
| **Firmware** | ✅ v3.0.0 | Compilado, flasheado y probado en hardware |
| **Contrato de API** | ✅ Definido | [`docs/API.md`](docs/API.md) |
| **Esquema de BD** | 🟡 Propuesto | Falta implementar y validar volumen real |
| **API** | 🟡 Parcial | Recibe formato v2. Faltan campos nuevos |
| **Frontend** | ⬜ No iniciado | Requerimientos en [`docs/FRONTEND.md`](docs/FRONTEND.md) |

---

## 2. Firmware — completado

- [x] Medición de temperatura y humedad en 3 estratos
- [x] Luminosidad (lux), canal infrarrojo y canal compuesto
- [x] Fórmula oficial TAOS/AMS para lux
- [x] Auto-rango ante saturación del sensor de luz
- [x] Calibración de luz configurable (ganancia, integración, factor)
- [x] Portal cautivo de configuración (red, device_id, API, frecuencia, calibración)
- [x] Configuración persistente en NVS (sobrevive cortes de luz)
- [x] Conteo diferenciado de cortes de luz vs. cuelgues
- [x] Doble watchdog contra cuelgues (Task WDT + supervisor por esp_timer)
- [x] Diagnóstico completo por serie, pantalla y `/status`
- [x] Validación física de lecturas y CRC-8 en los SHT31
- [x] Backup de flash y procedimiento de restauración

### Correcciones aplicadas tras la verificación en hardware

Se encontraron probando la sonda real, no por revisión de código:

| Problema | Síntoma | Corrección |
|---|---|---|
| Cambio de modo WiFi en caliente | *Crash loop* con `TG1WDT_SYS_RESET` al abrir el portal | Transición limpia `WIFI_OFF` → `WIFI_AP` antes de levantar el AP |
| El portal frenaba las mediciones | Pantalla clavada en "portal", sin lecturas, sin poder verificar los sensores | El ciclo de medición corre **siempre**, incluso con el portal abierto y sin WiFi |
| El formulario no podía guardar | El `<button form="cfg">` apuntaba a un `<form>` inexistente | Se envuelve el formulario completo en `<form id="cfg">` |
| Un servidor caído reiniciaba la sonda | `MAX_CONSECUTIVE_ERRORS` contaba también fallos de envío | Solo los fallos de **lectura** disparan reinicio. Un envío fallido se registra y reintenta |
| `Envio fallido (OK)` | El uploader devolvía su valor inicial cuando ni siquiera se intentaba | Estado explícito `Sin WiFi` |

### Correcciones tras el fallo en campo

La sonda 1 pasó todas las pruebas de laboratorio y en campo **se quedó
inalcanzable** al cargar la red WiFi: no salía ni con reset ni cortando la
alimentación. Auditoría del portal sobre ese caso:

| # | Falla encontrada | Riesgo | Estado |
|---|---|---|---|
| A | El botón BOOT solo se sondeaba en el `loop()`. Si `net.connect()` fallaba o se colgaba, **el portal era inalcanzable** | Bloqueo permanente | ✅ Ventana de arranque + cancelación durante la conexión |
| B | Ninguna entrada del formulario tenía límite de longitud | Agotamiento de heap con el AP activo | ✅ Topes y validación WPA |
| B2 | `device_id` sin límite: un valor largo hace fallar `WiFi.softAP()` y **el portal deja de poder abrirse para siempre** | Bloqueo permanente | ✅ Tope de 24 y charset |
| C | Sin detección de arranques fallidos: una credencial mala hace que choque contra la misma pared en cada arranque, con el corte de luz sin arreglarlo | Parece un cuelgue persistente | ✅ Modo seguro a los 3 arranques sin WiFi |
| D | `setup()` se congelaba hasta 110 s sin actualizar la pantalla | Parece un cuelgue | ✅ Pantalla `CONECTANDO` con avance |
| E | Se reiniciaba antes de que el navegador recibiera la respuesta HTTP | Parece un cuelgue | ✅ Espera antes de cortar el socket |
| F | `Preferences.putString()` sin verificar el resultado | Configuración que no persiste | ⬜ Pendiente |

> **Nota de diagnóstico:** un cuelgue de firmware no sobrevive a un corte de
> alimentación. Si el síntoma persiste con la luz cortada y repuesta, es un
> ciclo de arranque, el chip en modo descarga o un problema de hardware.
> Ver "Recuperación en campo" en el README del firmware.

### Comportamiento agregado

- **Pantalla con el portal abierto:** muestra datos de conexión **y** lecturas en vivo
- **`/status` con lecturas actuales:** permite verificar los sensores desde el celular
- **`/close` — Cerrar portal:** vuelve a la pantalla de lecturas sin reiniciar ni dejar de medir
- **Cierre automático** del portal a los 20 minutos de inactividad: la sonda no puede quedar atrapada

---

## 3. API — pendiente

### Alta prioridad

- [ ] Soportar los campos nuevos: `infrared`, `full_spectrum`, `light_sensor`, `diagnostics`, `uptime_s`
- [ ] **Asignar `fecha_utc` en el servidor** (la sonda no tiene reloj)
- [ ] Validar `api_key` antes de procesar
- [ ] Validar rangos de los campos numéricos
- [ ] Poblar `dispositivos.ultimo_contacto_utc` y `ultima_lectura_utc`
- [ ] Tolerar campos desconocidos sin fallar (para poder actualizar el firmware)

### Media prioridad

- [ ] Poblar `eventos_sistema` con los deltas de contadores
- [ ] Deduplicar reintentos (ver [`API.md`](docs/API.md#reintentos))
- [ ] Límite de peticiones por IP y por dispositivo
- [ ] Endpoint de consulta (para el frontend) con paginación y filtro por rango

### Baja prioridad

- [ ] Mover `api_key` a header `X-API-Key` (manteniendo compatibilidad)
- [ ] Endpoint de administración de dispositivos
- [ ] Webhook o alertas por sonda en silencio

---

## 4. Base de datos — pendiente

- [ ] Implementar el esquema de [`BASE_DE_DATOS.md`](docs/BASE_DE_DATOS.md)
- [ ] Definir política de retención (crudo vs. agregado)
- [ ] Crear las agregaciones por hora/día
- [ ] Backup automatizado y probado de restauración
- [ ] Decidir si se particiona `lecturas` por mes

---

## 5. Frontend — pendiente

- [ ] Resumen multi-sonda con estados
- [ ] Serie temporal de temperatura y humedad por estrato
- [ ] Perfil vertical (gradiente alto → bajo)
- [ ] Gráfico de luminosidad (escala logarítmica)
- [ ] Panel de cortes de luz y cuelgues
- [ ] Exportación CSV
- [ ] Zona horaria local sobre datos UTC

---

## 6. Decisiones pendientes (necesitan definirse)

| # | Decisión | Por qué importa | Opciones |
|---|---|---|---|
| 1 | **¿Alta automática de dispositivos o registro previo?** | Define si un `device_id` desconocido se crea solo o se rechaza con `404` | Automático (más simple) · Manual (más control) |
| 2 | **¿Unificar `device_id`?** | En versiones anteriores circulaban `estratos_02` y `estratos_03` | Elegir una convención antes de desplegar más sondas |
| 3 | **¿Retención de datos crudos?** | Define el tamaño de la base | 12 meses · 24 meses · indefinido |
| 4 | **¿Mover la clave a header?** | Seguridad vs. compatibilidad | Hacerlo ahora con compatibilidad · Dejar para después |
| 5 | **¿Quién es dueño del dominio del endpoint?** | La URL por defecto está en el firmware público | Confirmar que el dominio se mantiene |
| 6 | **¿Nivel de validación del certificado TLS?** | Ver [`SEGURIDAD.md`](docs/SEGURIDAD.md#3-transporte) | `setInsecure` (hoy) · CA embebida (más seguro, menos tolerante) |
| 7 | **¿Migrar toda la flota a un solo firmware?** | Hay dos implementaciones conviviendo: Arduino v3 y MicroPython. Ambas publican al mismo endpoint con formatos compatibles (v3 y v2), pero duplican el mantenimiento | Migrar todo a Arduino · Dejar convivir · Migrar a MicroPython |

---

## 6.1 Flota mixta: dos firmwares conviviendo

Detectado al migrar la segunda sonda. **No es un problema para la API** — los
dos formatos son compatibles (ver [`API.md`](docs/API.md#10-dos-productores-de-datos-flota-mixta)) —
pero sí es un factor de mantenimiento.

| | Sondas Arduino | Sondas MicroPython |
|---|---|---|
| Firmware | `sonda_estratos_v3` v3.0.0 | MicroPython v1.26.0 |
| Lenguaje | C++ / Arduino | Python |
| Aplicación | 20 archivos `.cpp/.h` | `main.py`, `sensors.py`, `display_manager.py`, `data_manager.py`, `config.py`, `system_stats.py` |
| Payload | v3 | v2 |
| Sensores | 3× SHT31 + TSL2561 + ST7789 | Ídem (mismos sensores) |

> La versión MicroPython es una **implementación anterior del mismo proyecto**,
> con la misma arquitectura conceptual (módulos de sensores, pantalla y envío de
> datos) y los mismos periféricos.
>
> **Antes de borrar una unidad MicroPython**, hacer backup de la flash: el código
> Python vive en el sistema de archivos y `erase-flash` lo destruye. Con el
> volcado de 4 MB queda preservado y es extraíble.

---

## 7. Firmware — mejoras futuras posibles

Nada de esto bloquea al backend. Queda registrado para decidir después.

| Idea | Valor | Costo |
|---|---|---|
| **Campo de idempotencia** en el payload | Elimina de raíz el problema de duplicados | Bajo (agregar un ID y reenviarlo) |
| **Clave de API en header** | Mejor práctica de seguridad | Bajo, requiere cambio coordinado con la API |
| **RTC (DS3231)** + cola offline | Permitiría acumular lecturas sin conexión y con hora real | Medio: agregar hardware y firmware |
| **OTA** | Actualizar el firmware sin acceder físicamente a la sonda | Medio. **El esquema de particiones ya lo soporta** (`Minimal SPIFFS` deja las dos particiones OTA) |
| **Deep sleep** | Bajo consumo si algún día se va a batería/panel solar | Bajo, el código ya tiene el punto preparado |
| **NTP** como reloj alternativo | Hora sin RTC, pero se pierde al cortar la luz | Bajo |

> **Sobre la cola offline:** se descartó en v3 a propósito. Sin RTC, una lectura
> acumulada recibiría una hora incorrecta al enviarse, y un dato con hora falsa
> es peor que un dato faltante. **Si se agrega un DS3231, se puede reincorporar**
> sin tocar el resto del diseño.

---

## 8. Historial

| Versión | Fecha | Cambio |
|---|---|---|
| **3.0.0** | 2026-06 | Firmware reconstruido desde cero. Arquitectura modular, portal cautivo, diagnóstico, doble watchdog, 9 medidas, contadores de energía |
| 2.0 | — | Versión anterior (en `FITBA_1`), con WiFiManager y NVS. Es la que venía flasheada |
