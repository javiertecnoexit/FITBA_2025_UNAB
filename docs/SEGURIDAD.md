# Seguridad

Requisitos de hardening para la API. **Leer antes de exponer el endpoint.**

---

## 1. El repositorio es público

Eso significa que cualquiera puede ver:

- La URL por defecto del endpoint (`https://…/api_recibir.php`)
- El formato exacto del payload
- La estructura del sistema

**La URL no es un secreto** — también está en el binario del firmware, que
cualquiera puede extraer del dispositivo. Pero **sí la conoce ahora un bot que
escanee GitHub**, así que el endpoint estará bajo sondeo.

La seguridad no puede depender de que nadie sepa la URL.

---

## 2. Autenticación

### Estado actual

La clave viaja **en el cuerpo del JSON**:

```json
{ "device_id": "estratos_01", "api_key": "…", … }
```

### Problemas de ese enfoque

| Problema | Riesgo |
|---|---|
| La clave queda en el cuerpo, que suele loguearse completo | Fuga accidental en logs de acceso, proxies, APM |
| Rotar la clave requiere cambiarla en cada sonda (portal) | Proceso lento, se procrastina |
| Una sola clave para todo | Si se filtra, todo queda expuesto |
| Sin expiración | Una clave filtrada sigue sirviendo para siempre |

### Recomendación

Mover la autenticación a **header**:

```
POST /api_recibir.php
X-API-Key: <clave>
X-Device-Id: estratos_01
```

Y mantener **compatibilidad**: aceptar también el `api_key` del cuerpo mientras
haya sondas con firmware viejo. Deprecar el body después.

### Almacenamiento en la base de datos

**Nunca guardar la clave en claro.** Usar hash:

```php
$hash = password_hash($clave, PASSWORD_ARGON2ID);   // o bcrypt
password_verify($claveRecibida, $hash);              // al autenticar
```

Si se necesita validar en cada request sin costo alto, SHA-256 con sal es
aceptable para claves de máquina:

```php
$esperado = hash_hmac('sha256', $clave, $sal);
hash_equals($esperado, hash_hmac('sha256', $recibida, $sal));
```

### Claves por dispositivo

Cada sonda debe tener **su propia clave**. Si se filtra una, se revoca sin
afectar al resto. El campo `device_id` se valida además de la clave: una clave
no debe poder reportar datos como si fuera otro dispositivo.

---

## 3. Transporte

- **HTTPS obligatorio.** La petición incluye credenciales y datos de la
  instalación.
- No aceptar HTTP plano, ni redirigir con `301` (el cliente podría seguir la
  redirección enviando el body).

> **Nota del firmware:** hoy el firmware **cifra pero no verifica el certificado**
> del servidor (`setInsecure()` en `NetworkClientSecure`). Es decir: protegido
> contra espionaje, pero no contra suplantación activa del servidor.
>
> Existe un hook en el firmware para activar la verificación real
> (`API_ROOT_CA` en `config.h`), pero fijar el emisor implica que si el servidor
> cambia de certificado la sonda deja de poder subir datos hasta reflashearla.
>
> **Consecuencia para la API:** como el cliente no valida el certificado, es
> especialmente importante que el servidor no acepte downgrade a HTTP y que el
> certificado esté vigente (un certificado vencido no rompe al cliente actual,
> pero sí al que valide).

---

## 4. Validación de entrada

La sonda es un dispositivo de campo: puede enviar basura si se corrompe, si se
flasheó un firmware malo, o si alguien lo suplanta.

### Obligatorio

| Control | Por qué |
|---|---|
| Validar que el body sea JSON válido | Payload truncado por corte de luz a mitad del envío |
| Validar tipos y rangos | Ver [`SENSORES.md`](SENSORES.md#4-validación-sugerida-en-la-api) |
| Limitar el tamaño del body (≤ 32 KB) | Un payload real ocupa ~1,5 KB |
| Escapar todo antes de SQL | Un `device_id` es texto de usuario |
| Limitar la longitud de `device_id` (≤ 64) | Evita abuso |
| No confiar en `timestamp` para nada de seguridad | Es uptime, se resetea |

### Ejemplo de validación

```php
$raw = file_get_contents('php://input');
if (strlen($raw) > 32768) { responder(413); }

$payload = json_decode($raw, true);
if (json_last_error() !== JSON_ERROR_NONE) { responder(400, 'json_invalido'); }

$deviceId = $payload['device_id'] ?? '';
if (!preg_match('/^[A-Za-z0-9_-]{1,64}$/', $deviceId)) { responder(400, 'device_id_invalido'); }

// Consultas siempre con prepared statements
$stmt = $pdo->prepare('SELECT id, api_key_hash FROM dispositivos WHERE device_id = ?');
$stmt->execute([$deviceId]);
```

> **Nunca** construir SQL con concatenación. Aunque `device_id` parezca
> controlado, el payload llega de la red.

---

## 5. Límite de peticiones

Una sonda a 10 minutos genera ~144 requests/día. Un atacante puede generar
millones.

| Nivel | Límite sugerido |
|---|---|
| Por dirección IP | 60 req/min |
| Por `device_id` | 10 req/min (con margen sobre el intervalo normal) |
| Por clave | 30 req/min |

Responder `429` con `Retry-After`. La sonda ya reintenta con espera, así que un
`429` se maneja naturalmente.

> **Atención al caso legítimo:** tras un corte de luz, varias sondas se reconectan
> **al mismo tiempo** y todas reintentan. El límite debe tolerar ese pico.

---

## 6. No loguear secretos

| ❌ Nunca en logs | ✅ Sí se puede loguear |
|---|---|
| `api_key` completa | `api_key` enmascarada (`abc***`) |
| Cuerpo del payload completo si contiene la clave | Payload sin la clave |
| Credenciales WiFi | `device_id` |
| — | Código de respuesta, tamaño, latencia |

---

## 7. Respuesta del servidor

- **No devolver stack traces** ni mensajes de error internos al cliente.
- Devolver errores **genéricos** al exterior y detalles **al log interno**.
- No revelar si un `device_id` existe (evitar enumeración): devolver `401` tanto
  para clave incorrecta como para dispositivo inexistente, o `404` para ambos,
  pero ser consistente y no filtrar.

---

## 8. Gestión de credenciales de desarrollo

Ningún secreto real debe estar en el repositorio. La configuración real va en
variables de entorno o en un archivo fuera de control de versiones.

```bash
# .env (NO se versiona)
DB_HOST=localhost
DB_NAME=fitba
DB_USER=fitba_app
DB_PASS=…
API_MASTER_KEY=…
```

Ver [`.gitignore`](../.gitignore) en la raíz del repositorio.

---

## 9. Checklist antes de ir a producción

- [ ] HTTPS activo y HTTP redirigido **sin** reenviar body
- [ ] API key validada **antes** de procesar
- [ ] Claves guardadas con hash, no en claro
- [ ] Una clave por dispositivo
- [ ] Prepared statements en todas las consultas
- [ ] Límite de peticiones por IP y por dispositivo
- [ ] Logs sin secretos
- [ ] Errores genéricos hacia el exterior
- [ ] Backup de la base de datos con cifrado
- [ ] Revisión de permisos del usuario de base de datos (solo lo necesario)
