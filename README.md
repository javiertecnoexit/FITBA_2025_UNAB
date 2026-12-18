# FITBA_2025_UNAB — Sistema de sonda agroclimática de tres estratos

Sistema de monitoreo ambiental para cultivo protegido. Mide temperatura y
humedad del aire en **tres niveles verticales** (alto, medio, bajo), más
**luminosidad** e **infrarrojo**, y los envía a una API PHP que los persiste
en una base de datos y los expone a un dashboard web.

Este repositorio contiene **todo el contrato** entre las tres piezas del
sistema, para que el desarrollo de la API, la base de datos y el frontend
pueda avanzar sin tener el hardware a mano.

---

## Arquitectura

```
┌─────────────────────┐      HTTPS POST JSON       ┌──────────────────┐
│   SONDA (ESP32)     │ ─────────────────────────► │   API PHP        │
│                     │                            │  api_recibir.php │
│  3× SHT31 (T/H)     │                            └────────┬─────────┘
│  1× TSL2561 (luz)   │                                     │
│  ST7789 240×240     │                                     ▼
│  WiFi + portal      │                            ┌──────────────────┐
└─────────────────────┘                            │  BASE DE DATOS   │
                                                   │   (MySQL/MariaDB)│
        Configurable desde                          └────────┬─────────┘
        un portal cautivo                                    │
        sin reflashear                                        ▼
                                                   ┌──────────────────┐
                                                   │    FRONTEND      │
                                                   │  dashboard web   │
                                                   └──────────────────┘
```

**9 medidas por lectura**, más un bloque de diagnóstico que permite vigilar la
salud de la sonda a distancia (incluida la frecuencia de cortes de luz).

---

## Mapa del repositorio

| Ruta | Qué es | Para quién |
|---|---|---|
| [`docs/API.md`](docs/API.md) | **Contrato exacto del endpoint**: payload, tipos, unidades, códigos de respuesta, reintentos | Desarrollador de API |
| [`docs/BASE_DE_DATOS.md`](docs/BASE_DE_DATOS.md) | Esquema propuesto, índices y consultas típicas | Desarrollador de BD |
| [`docs/FRONTEND.md`](docs/FRONTEND.md) | Qué datos necesita el dashboard y qué consultas los resuelven | Desarrollador de frontend |
| [`docs/SENSORES.md`](docs/SENSORES.md) | Especificación de cada sensor: precisión, rangos, saturación, unidades | Todos |
| [`docs/UNIDADES.md`](docs/UNIDADES.md) | Registro por sonda física: cableado verificado e `identidad.h` | Firmware / campo |
| [`docs/CHECKLIST_REVISION.md`](docs/CHECKLIST_REVISION.md) | Checklist de revisión de software, extraído de los problemas reales de este proyecto | **Cualquier proyecto** |
| [`docs/SEGURIDAD.md`](docs/SEGURIDAD.md) | Hardening obligatorio de la API | Desarrollador de API |
| [`firmware/sonda_estratos_v3/`](firmware/sonda_estratos_v3/) | Firmware completo del ESP32 (v3.0.0), compilado y verificado en hardware | Firmware |
| [`ejemplos/`](ejemplos/) | Payloads reales, script de prueba y **simulador de sonda** | Todos |
| [`herramientas/`](herramientas/) | Monitor serie, envío de comandos y setup del toolchain | Firmware / campo |
| [`ROADMAP.md`](ROADMAP.md) | Qué está hecho, qué falta, decisiones pendientes | Todos |

---

## Estado actual

| Componente | Estado |
|---|---|
| **Firmware** | ✅ v3.0.0 — compilado, flasheado y verificado en la sonda real |
| **API** | 🔄 Recibe el formato v2. Falta soportar los campos nuevos (ver [`docs/API.md`](docs/API.md)) |
| **Base de datos** | ⬜ Por definir — propuesta en [`docs/BASE_DE_DATOS.md`](docs/BASE_DE_DATOS.md) |
| **Frontend** | ⬜ Por desarrollar — requerimientos en [`docs/FRONTEND.md`](docs/FRONTEND.md) |

### Lo que cambió respecto del formato que la API recibe hoy

El firmware v2 ya enviaba `estrato_alto`, `estrato_medio`, `estrato_bajo` y
`luminosity`. **Eso se mantiene igual**, así que la API actual sigue funcionando.

Lo nuevo, agregado sin romper compatibilidad:

| Campo nuevo | Qué es |
|---|---|
| `infrared` | Canal infrarrojo crudo del TSL2561 |
| `full_spectrum` | Canal compuesto crudo (visible + infrarrojo) |
| `light_sensor` | Ganancia, integración y si el sensor saturó |
| `diagnostics` | Salud de la sonda: reinicios, cortes de luz, cuelgues, memoria, señal |
| `uptime_s` | Segundos desde el arranque |

El detalle completo está en [`docs/API.md`](docs/API.md).

---

## Puntos críticos a conocer antes de diseñar la base de datos

1. **La sonda no tiene reloj (RTC).** No puede poner fecha y hora. El campo
   `timestamp` son **segundos desde el arranque**, no un epoch.
   **La hora real la tiene que asignar la API al recibir el registro.**
   Ver [`docs/API.md`](docs/API.md#tiempo).

2. **Es multi-dispositivo.** El `device_id` viaja en cada payload y hay más de
   una sonda posible. La base de datos debe normalizarlo desde el inicio.

3. **Los cortes de luz son telemetría de primera clase.** El firmware cuenta por
   separado arranques por corte de energía y arranques por cuelgue, y los envía
   en cada lectura. Ver [`docs/FRONTEND.md`](docs/FRONTEND.md#cortes-de-luz).

4. **La sonda reintenta sola.** Hace hasta 3 intentos con espera progresiva
   (5 s, 15 s, 30 s). La API debe ser **idempotente** o al menos tolerar
   duplicados. Ver [`docs/API.md`](docs/API.md#reintentos).

---

## Arranque rápido según tu rol

**Desarrollador de API** → leer [`docs/API.md`](docs/API.md) y
[`docs/SEGURIDAD.md`](docs/SEGURIDAD.md). Probar con
[`ejemplos/simulador_sonda.py`](ejemplos/simulador_sonda.py).

**Desarrollador de BD** → leer [`docs/BASE_DE_DATOS.md`](docs/BASE_DE_DATOS.md)
y los campos de [`docs/API.md`](docs/API.md).

**Desarrollador de frontend** → leer [`docs/FRONTEND.md`](docs/FRONTEND.md) y
[`docs/SENSORES.md`](docs/SENSORES.md).

**Firmware** → leer [`firmware/sonda_estratos_v3/README.md`](firmware/sonda_estratos_v3/README.md).

---

## Simulador de sonda

Para desarrollar API y frontend sin tener el hardware:

```bash
python ejemplos/simulador_sonda.py --url https://tu-api/api_recibir.php --device estratos_01
```

Genera lecturas realistas (ciclo día/noche, variación entre estratos) y también
puede simular cortes de luz y cuelgues. Detalle en [`ejemplos/README.md`](ejemplos/README.md).
