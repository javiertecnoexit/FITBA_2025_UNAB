# Base de datos

Esquema propuesto para MySQL / MariaDB (compatible con el backend PHP actual).

> **Principios que guían el diseño**
>
> 1. **El tiempo lo pone el servidor.** Nunca la sonda.
> 2. **Multi-dispositivo desde el día uno.** Nada de tablas por sonda.
> 3. **El registro crudo se conserva.** Las agregaciones van aparte: si cambia
>    la fórmula, se puede recalcular sin perder datos.
> 4. **Los contadores son acumulativos.** Se guardan tal cual llegan y se
>    derivan los deltas al consultar.

---

## 1. Esquema general

```
dispositivos ──┬── lecturas              (serie temporal cruda)
               ├── eventos_sistema       (arranques, cuelgues, cortes de luz)
               └── lecturas_agregadas    (promedios por hora/día, opcional)
```

```sql
SET NAMES utf8mb4;
SET time_zone = '+00:00';
```

> **Almacenar todo en UTC.** Convertir a zona local solo al mostrar. Si se
> guarda en hora local, los cambios de horario de verano rompen la serie.

---

## 2. Tabla `dispositivos`

Registro de las sondas. Se carga manualmente o desde el panel de administración.

```sql
CREATE TABLE dispositivos (
    id                  INT UNSIGNED    NOT NULL AUTO_INCREMENT,
    device_id           VARCHAR(64)     NOT NULL,          -- llega en cada payload
    nombre              VARCHAR(128)    NULL,              -- nombre legible
    ubicacion           VARCHAR(255)    NULL,              -- ej. "Invernadero 2, sector norte"
    latitud             DECIMAL(9,6)    NULL,
    longitud            DECIMAL(9,6)    NULL,

    -- Autenticacion
    api_key_hash        VARCHAR(255)    NOT NULL,          -- NUNCA guardar la clave en claro

    -- Operacion
    intervalo_sugerido_s INT UNSIGNED   NOT NULL DEFAULT 600,
    firmware_version    VARCHAR(16)     NULL,
    notas               TEXT            NULL,

    -- Estado
    activo              TINYINT(1)      NOT NULL DEFAULT 1,
    alta_utc            DATETIME        NOT NULL DEFAULT CURRENT_TIMESTAMP,
    ultimo_contacto_utc DATETIME        NULL,
    ultima_lectura_utc  DATETIME        NULL,

    PRIMARY KEY (id),
    UNIQUE KEY uq_device_id (device_id),
    KEY idx_activo (activo)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci;
```

> **`api_key_hash`:** guardar el hash, no la clave. La clave viaja en cada
> payload, así que comparar contra un hash (bcrypt/argon2 o SHA-256 con sal)
> evita que una copia de la base de datos exponga las credenciales de todas las
> sondas.

---

## 3. Tabla `lecturas`

Serie temporal cruda. Una fila por lectura recibida.

```sql
CREATE TABLE lecturas (
    id                  BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    dispositivo_id      INT UNSIGNED    NOT NULL,

    -- ============================================================
    --  TIEMPO — lo asigna el SERVIDOR al recibir la peticion
    -- ============================================================
    fecha_utc           DATETIME(3)     NOT NULL,
    uptime_s            INT UNSIGNED    NULL,   -- seg. desde el arranque (sonda)
    boot_count          INT UNSIGNED    NULL,   -- arranques acumulados (sonda)

    -- ============================================================
    --  TRES ESTRATOS — temperatura (C) y humedad (% HR)
    -- ============================================================
    temp_alto           DECIMAL(5,2)    NULL,
    hum_alto            DECIMAL(5,2)    NULL,
    temp_medio          DECIMAL(5,2)    NULL,
    hum_medio           DECIMAL(5,2)    NULL,
    temp_bajo           DECIMAL(5,2)    NULL,
    hum_bajo            DECIMAL(5,2)    NULL,

    -- ============================================================
    --  LUZ
    -- ============================================================
    luminosity          INT UNSIGNED    NULL,   -- lux
    infrared            SMALLINT UNSIGNED NULL, -- canal 1 crudo (0..65535)
    full_spectrum       SMALLINT UNSIGNED NULL, -- canal 0 crudo (0..65535)
    luz_saturado        TINYINT(1)      NULL,
    luz_ganancia        TINYINT UNSIGNED NULL,  -- 1 o 16
    luz_integracion_dms SMALLINT UNSIGNED NULL, -- decimas de ms (137/1010/4020)
    luz_escala          DECIMAL(8,3)    NULL,

    -- ============================================================
    --  DIAGNOSTICO (instantaneo)
    -- ============================================================
    firmware_version    VARCHAR(16)     NULL,
    reset_reason        VARCHAR(16)     NULL,
    free_heap           INT UNSIGNED    NULL,
    min_free_heap       INT UNSIGNED    NULL,
    rssi                SMALLINT        NULL,

    -- ============================================================
    --  CONTADORES ACUMULATIVOS (snapshot)
    --  Para saber cuantos eventos hubo en un periodo, restar
    --  el valor actual al anterior. Ver FRONTEND.md
    -- ============================================================
    cnt_power_on        INT UNSIGNED    NULL,
    cnt_brownout        INT UNSIGNED    NULL,
    cnt_crash_panic     INT UNSIGNED    NULL,
    cnt_wdt_reset       INT UNSIGNED    NULL,
    cnt_sw_reset        INT UNSIGNED    NULL,
    cnt_upload_ok       INT UNSIGNED    NULL,
    cnt_upload_fail     INT UNSIGNED    NULL,
    cnt_read_ok         INT UNSIGNED    NULL,
    cnt_read_fail       INT UNSIGNED    NULL,

    -- Payload crudo, por si se agrega un campo y hay que reprocesar
    payload_json        JSON            NULL,

    PRIMARY KEY (id),
    KEY idx_disp_fecha (dispositivo_id, fecha_utc),
    KEY idx_fecha (fecha_utc),
    CONSTRAINT fk_lecturas_dispositivo
        FOREIGN KEY (dispositivo_id) REFERENCES dispositivos(id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
```

### Notas de tipos

| Campo | Por qué ese tipo |
|---|---|
| `infrared`, `full_spectrum` | `SMALLINT UNSIGNED` alcanza exactamente 0–65535, que es el rango del ADC del TSL2561 |
| `DECIMAL(5,2)` temperatura | Cubre −999,99 … 999,99; el rango real es −40 … 125 |
| `fecha_utc` con `DATETIME(3)` | Resolución de milisegundos: con lecturas cada 10 s permitiría distinguir si se quisiera |
| `payload_json` | Red de seguridad: si el firmware agrega campos, se conservan sin migrar |

> `payload_json` consume espacio. Si la tabla crece mucho, se puede omitir o
> retener solo N días. Ver §6.

---

## 4. Tabla `eventos_sistema`

Registro de eventos de la sonda: arranques, cortes de luz, cuelgues. Es lo que
alimenta el reporte de frecuencia de cortes eléctricos.

Se puebla **en el servidor**, detectando cambios en los contadores entre
lecturas consecutivas de un mismo dispositivo.

```sql
CREATE TABLE eventos_sistema (
    id              BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    dispositivo_id  INT UNSIGNED    NOT NULL,
    fecha_utc       DATETIME        NOT NULL,      -- hora de recepcion en el servidor
    tipo            ENUM('power_on','brownout','crash','watchdog','sw_reset','otro')
                                    NOT NULL,
    cantidad        INT UNSIGNED    NOT NULL DEFAULT 1,
    reset_reason    VARCHAR(16)     NULL,
    boot_count      INT UNSIGNED    NULL,
    detalle         VARCHAR(255)    NULL,

    PRIMARY KEY (id),
    KEY idx_disp_fecha (dispositivo_id, fecha_utc),
    KEY idx_tipo (tipo),
    CONSTRAINT fk_eventos_dispositivo
        FOREIGN KEY (dispositivo_id) REFERENCES dispositivos(id)
        ON DELETE RESTRICT ON UPDATE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
```

### Lógica de población

Al recibir una lectura, comparar los contadores con la lectura anterior del
mismo dispositivo:

```
delta = contador_actual − contador_anterior
```

| Contador | Tipo de evento |
|---|---|
| `power_on` | `power_on` |
| `brownout` | `brownout` |
| `crash_panic` | `crash` |
| `wdt_reset` | `watchdog` |
| `sw_reset` | `sw_reset` |

Si `delta > 0`, insertar una fila con `cantidad = delta`.

**Cuidado con los reinicios del propio contador:** si `boot_count` baja respecto
del anterior, la sonda fue restaurada a valores de fábrica o cambió el
dispositivo físico. Registrar un evento `otro` con detalle y no computar deltas
negativos.

---

## 5. Tabla `lecturas_agregadas` (opcional, recomendada)

A los meses de operación, graficar un año de lecturas crudas (una cada 10 min =
52 560 filas por sonda por año) es lento. Agregar por hora resuelve los gráficos
de tendencia y deja el crudo para el detalle.

```sql
CREATE TABLE lecturas_agregadas (
    id              BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
    dispositivo_id  INT UNSIGNED    NOT NULL,
    periodo_utc     DATETIME        NOT NULL,      -- inicio del periodo (hora o dia)
    granularidad    ENUM('hora','dia') NOT NULL,
    muestras        INT UNSIGNED    NOT NULL,

    temp_alto_avg   DECIMAL(5,2) NULL,  temp_alto_min DECIMAL(5,2) NULL,  temp_alto_max DECIMAL(5,2) NULL,
    hum_alto_avg    DECIMAL(5,2) NULL,  hum_alto_min  DECIMAL(5,2) NULL,  hum_alto_max  DECIMAL(5,2) NULL,
    temp_medio_avg  DECIMAL(5,2) NULL,  temp_medio_min DECIMAL(5,2) NULL, temp_medio_max DECIMAL(5,2) NULL,
    hum_medio_avg   DECIMAL(5,2) NULL,  hum_medio_min  DECIMAL(5,2) NULL, hum_medio_max  DECIMAL(5,2) NULL,
    temp_bajo_avg   DECIMAL(5,2) NULL,  temp_bajo_min DECIMAL(5,2) NULL,  temp_bajo_max DECIMAL(5,2) NULL,
    hum_bajo_avg    DECIMAL(5,2) NULL,  hum_bajo_min  DECIMAL(5,2) NULL,  hum_bajo_max  DECIMAL(5,2) NULL,

    luminosity_avg  DECIMAL(10,2) NULL, luminosity_max INT UNSIGNED NULL,

    PRIMARY KEY (id),
    UNIQUE KEY uq_periodo (dispositivo_id, granularidad, periodo_utc),
    KEY idx_periodo (periodo_utc)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
```

Se llena con un evento programado (cron / EVENT de MySQL) una vez por hora.

---

## 6. Volumen y retención

Estimación para **una sonda a 10 minutos**:

| | Registros/día | Registros/año |
|---|---|---|
| `lecturas` | 144 | ~52 600 |
| `eventos_sistema` | pocos | pocos |

Con 5 sondas serían ~263 000 filas/año en `lecturas`. MySQL lo maneja sin
problemas con el índice `(dispositivo_id, fecha_utc)`.

Recomendaciones:

- **Particionar `lecturas` por mes** si se esperan muchas sondas o años de
  histórico:
  ```sql
  PARTITION BY RANGE (TO_DAYS(fecha_utc)) (
      PARTITION p2026_01 VALUES LESS THAN (TO_DAYS('2026-02-01')),
      ...
  );
  ```
- **Retención:** conservar el crudo al menos 12 meses; más allá de eso basta la
  agregación diaria. Borrar crudo viejo con un evento programado.
- Si `payload_json` pesa, retenerlo solo 30 días.

---

## 7. Consultas típicas

### Última lectura de cada sonda

```sql
SELECT d.device_id, l.*
FROM dispositivos d
JOIN lecturas l ON l.id = (
    SELECT l2.id FROM lecturas l2
    WHERE l2.dispositivo_id = d.id
    ORDER BY l2.fecha_utc DESC LIMIT 1
)
WHERE d.activo = 1;
```

### Serie para graficar (últimas 24 h)

```sql
SELECT fecha_utc, temp_alto, temp_medio, temp_bajo, luminosity
FROM lecturas
WHERE dispositivo_id = ? AND fecha_utc >= UTC_TIMESTAMP() - INTERVAL 24 HOUR
ORDER BY fecha_utc;
```

### Cortes de luz por mes

```sql
SELECT DATE_FORMAT(fecha_utc, '%Y-%m') AS mes, SUM(cantidad) AS cortes
FROM eventos_sistema
WHERE dispositivo_id = ? AND tipo = 'power_on'
GROUP BY mes
ORDER BY mes DESC;
```

### Sondas que dejaron de reportar

```sql
SELECT device_id, ultima_lectura_utc,
       TIMESTAMPDIFF(MINUTE, ultima_lectura_utc, UTC_TIMESTAMP()) AS minutos_silencio
FROM dispositivos
WHERE activo = 1
HAVING minutos_silencio > 30;
```

### Detección de cuelgues (para saber si el firmware falla)

```sql
SELECT d.device_id, e.fecha_utc, e.tipo, e.cantidad
FROM eventos_sistema e
JOIN dispositivos d ON d.id = e.dispositivo_id
WHERE e.tipo IN ('crash','watchdog')
ORDER BY e.fecha_utc DESC
LIMIT 50;
```

---

## 8. Reglas que la API debe garantizar al insertar

1. **Asignar `fecha_utc` en el servidor.** Nunca confiar en `timestamp` del
   payload para la fecha.
2. **Resolver `device_id` → `dispositivo_id`** y fallar con `404` si no existe
   (o darlo de alta automáticamente, según la política elegida).
3. **Actualizar** `dispositivos.ultimo_contacto_utc` y
   `dispositivos.ultima_lectura_utc` en cada recepción exitosa.
4. **Actualizar `firmware_version`** con la que llega en `diagnostics.firmware`.
5. **Calcular deltas de contadores** y poblar `eventos_sistema`.
6. **Ser tolerante a campos desconocidos**: ignorarlos sin fallar.
7. **Validar rangos** y, si un valor está fuera de rango físico, guardarlo como
   `NULL` y loguearlo en vez de rechazar todo el payload.
