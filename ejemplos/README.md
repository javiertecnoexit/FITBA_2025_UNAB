# Ejemplos y herramientas de prueba

Para desarrollar la API y el frontend **sin tener la sonda a mano**.

---

## 1. Payloads de referencia

| Archivo | Qué es |
|---|---|
| [`payload_completo.json`](payload_completo.json) | Formato completo que envía el firmware v3.0.0. Es la referencia normativa. |
| [`payload_minimo.json`](payload_minimo.json) | Lo mínimo que debería aceptar la API (equivale al formato v2). |

Probar el endpoint con `curl`:

```bash
curl -i -X POST https://tu-host/api_recibir.php \
     -H "Content-Type: application/json" \
     -d @payload_completo.json
```

Respuesta esperada de un endpoint sano:

```
HTTP/1.1 200 OK
Content-Type: application/json

{"status":"ok","device_id":"estratos_01"}
```

---

## 2. Simulador de sonda

[`simulador_sonda.py`](simulador_sonda.py) genera lecturas **realistas** y las
envía al endpoint. Solo usa la librería estándar de Python 3, sin dependencias.

### Ver el payload sin enviar nada

```bash
python ejemplos/simulador_sonda.py --dry-run
```

Imprime 20 payloads formateados. Útil para revisar la estructura.

### Probar contra la API

```bash
python ejemplos/simulador_sonda.py \
    --url https://tu-host/api_recibir.php \
    --device estratos_01 \
    --key MI_CLAVE \
    --count 50
```

### Carga rápida (muchas lecturas sin esperar)

```bash
python ejemplos/simulador_sonda.py --url ... --key ... --count 500 --interval 1
```

### Escenarios

| Escenario | Qué simula | Para qué probar |
|---|---|---|
| `normal` | Operación habitual | Caso feliz |
| `corte_luz` | Reinicio por corte eléctrico cada `--every` lecturas | Poblado de `eventos_sistema`, gráfico de cortes |
| `cuelgue` | Reinicio por panic o watchdog | Distinguir cuelgues de cortes de luz |
| `luz_saturada` | Sensor de luz al máximo de su rango | Tratamiento de `light_sensor.saturated` |
| `sensor_roto` | Los tres canales de luz en cero | Detección de sensor en falla |
| `sin_wifi` | No logra enviar | Huecos en la serie temporal |

Ejemplo de un escenario de cortes de luz:

```bash
python ejemplos/simulador_sonda.py --url ... --key ... \
    --scenario corte_luz --every 10 --count 100
```

### Parámetros

| Parámetro | Defecto | Descripción |
|---|---|---|
| `--url` | — | Endpoint. Obligatorio salvo con `--dry-run` |
| `--device` | `estratos_01` | `device_id` |
| `--key` | — | `api_key` |
| `--interval` | `10` | Segundos entre lecturas simuladas |
| `--count` | `20` | Cuántas lecturas generar |
| `--scenario` | `normal` | Escenario (ver tabla) |
| `--every` | `10` | Cada cuántas lecturas ocurre el reinicio simulado |
| `--timeout` | `10` | Timeout HTTP |
| `--dry-run` | — | Imprimir sin enviar |

---

## 3. Qué genera el simulador

Los valores siguen un modelo sencillo pero plausible:

- **Luz:** curva diurna con pico al mediodía, casi nula de noche
  (06:00 → 19:30).
- **Temperatura:** base según la hora, más **gradiente vertical**
  (`alto > medio > bajo`), porque el aire caliente asciende.
- **Humedad:** gradiente inverso (`bajo > medio > alto`), porque el suelo
  emite vapor.
- **Canales del TSL2561:** proporción IR/total ~0,25, típica de luz natural.
- **Diagnóstico:** memoria, RSSI y contadores con valores creíbles.

> **No es un modelo físico.** Sirve para desarrollar y hacer demos, no para
> validar conclusiones agronómicas.

---

## 4. Script PHP mínimo de referencia

Un ejemplo mínimo del lado servidor, solo como referencia de estructura:

```php
<?php
header('Content-Type: application/json');

$raw = file_get_contents('php://input');
if (strlen($raw) > 32768) {
    http_response_code(413);
    echo json_encode(['status' => 'error', 'code' => 'payload_demasiado_grande']);
    exit;
}

$payload = json_decode($raw, true);
if (json_last_error() !== JSON_ERROR_NONE) {
    http_response_code(400);
    echo json_encode(['status' => 'error', 'code' => 'json_invalido']);
    exit;
}

$deviceId = $payload['device_id'] ?? '';
if (!preg_match('/^[A-Za-z0-9_-]{1,64}$/', $deviceId)) {
    http_response_code(400);
    echo json_encode(['status' => 'error', 'code' => 'device_id_invalido']);
    exit;
}

// 1. Validar api_key contra dispositivos.api_key_hash  -> 401 si falla
// 2. $fechaUtc = new DateTimeImmutable('now', new DateTimeZone('UTC'));
// 3. INSERT con prepared statement
// 4. Calcular deltas de contadores y poblar eventos_sistema
// 5. Actualizar dispositivos.ultimo_contacto_utc

echo json_encode(['status' => 'ok', 'device_id' => $deviceId]);
```

**Puntos que no se pueden saltear:** la fecha la pone el servidor, la clave se
valida antes de procesar, y las consultas van siempre con prepared statements.
Ver [`../docs/SEGURIDAD.md`](../docs/SEGURIDAD.md).

---

## 5. Checklist de pruebas sugerido

- [ ] Payload completo → `200`
- [ ] Payload mínimo → `200`
- [ ] Payload con campos desconocidos → `200` (tolerancia)
- [ ] JSON malformado → `400`
- [ ] `api_key` incorrecta → `401`
- [ ] `device_id` con caracteres raros → `400`
- [ ] Payload de más de 32 KB → `413`
- [ ] 100 requests seguidas → `429` en algún punto
- [ ] Escenario `corte_luz` → los eventos se registran con delta correcto
- [ ] Escenario `sensor_roto` → no se confunde con oscuridad
- [ ] Mismo payload enviado dos veces → no se duplica (o se tolera)
