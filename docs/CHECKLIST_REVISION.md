# Checklist de revisión de software

Extraído de los problemas reales encontrados y resueltos en el firmware de la
sonda FITBA. **No son cosas de ESP32**: son patrones que aparecen en cualquier
sistema, y los más caros de fallar son los que se descubren en producción.

Cada entrada tiene tres partes:
- **Qué pasó acá** — el caso concreto que motivó la regla
- **La regla** — el principio general
- **Dónde mirarlo en una web** — dónde aparece el mismo problema

> **Orden sugerido:** empezar por §1 y §2. Son las que dejan el sistema
> inalcanzable o comprometido, y son baratas de auditar.

---

## 1. Recuperabilidad

> **La falla más cara de todas: que el sistema no se pueda recuperar.**
> Acá costó un viaje a campo.

### 1.1 El mecanismo de recuperación no funciona en el estado de falla

**Qué pasó acá.** El botón que abre el portal de configuración se sondeaba solo
dentro del `loop()` principal. Pero la conexión WiFi corría en `setup()`, y si
ahí fallaba, el `loop()` nunca se alcanzaba. Resultado: el botón no servía
justo cuando más hacía falta. Ni reset ni corte de alimentación lo arreglaban.

**La regla.** Todo camino de recuperación debe estar disponible **en el estado
de falla**, no solo en el estado normal. Y debe poder alcanzarse sin depender
de los componentes que pudieron haber fallado.

**Dónde mirarlo en una web.**
- ¿Se puede llegar a la pantalla de login si la base de datos está caída?
- ¿El endpoint de *health* responde cuando el servicio está saturado?
- ¿Se puede editar la configuración si la configuración está mal?
- ¿El panel de administración depende del mismo servicio que se está diagnosticando?
- **El caso clásico:** un error en el archivo de configuración que impide
  arrancar la aplicación, y la única forma de arreglarlo es editar ese archivo
  a mano. Ver §1.3.

### 1.2 Una mala configuración persistida provoca un ciclo de reinicio

**Qué pasó acá.** Al guardar la red WiFi, si las credenciales hacían fallar la
conexión, el equipo se reiniciaba, volvía a leer la misma configuración
persistida y volvía a fallar. En cada arranque. El corte de luz no lo arreglaba,
porque el problema estaba guardado.

**La regla.** Si el sistema persiste configuración y arranca en bucle con ella,
tiene que haber un modo alternativo de acceso que **no dependa de esa
configuración**.

**Dónde mirarlo en una web.**
- Configuración de conexión a BD mal cargada → la app no arranca → no se puede
  corregir desde la interfaz.
- Un *feature flag* o *locale* inválido que rompe el arranque.
- Una migración que deja datos inconsistentes y la app no puede leerlos.
- **Preguntar:** si mañana alguien guarda un valor inválido desde la UI, ¿se
  puede arreglar desde la UI?

### 1.3 Sin modo seguro tras fallos repetidos

**Qué pasó acá.** La sonda intentaba conectar, fallaba, y volvía a intentar en
el próximo arranque. Infinitamente. Parecía un cuelgue permanente.

**La regla.** Tras N intentos fallidos consecutivos, entrar en un modo
degradado y **visible** en vez de seguir insistiendo. Debe decir qué le pasa.

**Dónde mirarlo en una web.**
- ¿Qué pasa si la API externa lleva 3 días caída? ¿Se sigue reintentando a la
  misma cadencia?
- ¿Hay un *circuit breaker*?
- ¿La app muestra algo distinto cuando la dependencia está caída, o un error
  genérico de 500?
- ¿Hay un límite de reintentos y un backoff, o una tormenta de reintentos?

### 1.4 Falta de plan de reversión

**Qué pasó acá.** Se hizo backup íntegro de la flash **antes** de escribir
nada, con su hash. Varios cambios destructivos se pudieron hacer sin riesgo.

**La regla.** Toda operación destructiva tiene una reversión verificada,
probada antes de necesitarla.

**Dónde mirarlo en una web.**
- ¿Cada migración tiene su `down`?
- ¿Hay backup restaurado alguna vez como prueba, o solo tomado?
- ¿Se puede volver a la versión anterior del deploy?
- ¿El *rollback* está documentado y probado, o existe solo en teoría?

---

## 2. Validación de entradas

**Qué pasó acá.** Ninguna entrada del formulario tenía límite de longitud. Y un
campo (`device_id`) podía hacer fallar el punto de acceso WiFi, dejando el
portal de configuración inutilizable **para siempre**.

**La regla.** Toda entrada externa tiene tope de longitud, charset y formato,
validados **antes** de usarse. Y el límite se toma del **receptor más
restrictivo**, no del campo de origen.

**Dónde mirarlo en una web.**

| Qué buscar | Riesgo |
|---|---|
| Campos sin `maxLength` en el front **ni** validación en el backend | Datos basura, DoS por memoria |
| Identificadores que viajan a otros sistemas sin validar | Rompe el sistema vecino |
| Nombres de archivo, rutas, headers sin sanitizar | Path traversal, inyección |
| URLs de usuario sin validar esquema y longitud | SSRF, redirecciones abiertas |
| Consultas armadas por concatenación | Inyección SQL |
| Contenido de usuario sin escapar al renderizar | XSS |
| Fechas y números sin rango | Desbordes, resultados absurdos |

**Regla práctica:** la validación se hace en el **servidor**. El `required` y
`maxLength` del HTML son comodidad, no seguridad — cualquiera puede enviar el
POST con las manos.

> **Caso que motivó la regla:** un SSID con más de 32 caracteres hacía fallar
> `WiFi.softAP()` porque ese límite es del protocolo, no del formulario. En una
> web es igual: un campo de 255 caracteres que se guarda en una columna de 64, o
> un nombre que se convierte en nombre de archivo.

---

## 3. Lo que parece un cuelgue y no lo es

### 3.1 Operaciones largas sin feedback

**Qué pasó acá.** `setup()` se quedaba hasta 110 segundos probando la red,
sin actualizar la pantalla. Desde afuera era indistinguible de un cuelgue.

**La regla.** Toda operación que pueda tardar más de ~2 segundos muestra
progreso. Si no se puede mostrar progreso, se muestra el estado.

**Dónde mirarlo en una web.**
- Formularios sin estado de *loading*.
- Procesos por lotes sin reporte de avance.
- Peticiones sin timeout: el usuario espera a un servidor que ya no va a responder.
- *Spinners* que giran indefinidamente sin posibilidad de cancelar.

### 3.2 La respuesta se corta antes de llegar

**Qué pasó acá.** El firmware enviaba la respuesta HTTP y reiniciaba en la
misma vuelta, cerrando el socket. El navegador quedaba cargando y luego fallaba.
Parecía que se había colgado, aunque el dispositivo estaba bien.

**La regla.** Confirmar la recepción antes de destruir el estado. Si una
operación termina en un reinicio o en una redirección, dejar que la respuesta
llegue primero.

**Dónde mirarlo en una web.**
- `response.redirect()` sin esperar a que se escriba la respuesta.
- *Redirects* tras un `POST` que no confirman el guardado.
- Tareas asíncronas disparadas sin confirmación al usuario.
- Websockets o *streams* cortados por un deploy sin avisar al cliente.

### 3.3 Un cuelgue real no sobrevive a un reinicio

**Qué pasó acá.** El equipo "seguía colgado" después de cortar la luz. Eso
descartaba un cuelgue de firmware: un reinicio real siempre limpia el estado.

**La regla.** Si un reinicio completo no arregla el problema, **no es un
problema de proceso**. Es configuración persistida, estado en disco, o
infraestructura. Diagnosticar por ahí, no por el código.

**Dónde mirarlo en una web.**
- ¿El problema sobrevive a un reinicio del servicio? → mirar configuración,
  base de datos, caché persistente, DNS, certificados.
- ¿Sobrevive a un reinicio de la máquina? → mirar infraestructura, disco, red.

---

## 4. Verificaciones que no verifican

**Qué pasó acá.** El firmware imprimía `[PANT] Pantalla lista` sin comprobar
nada: la librería no reporta errores de cableado. La pantalla podía estar muerta
y el log decía que todo estaba bien. **Esta es la falla que más tiempo costó**
— se descubrió recién cuando se miró la pantalla físicamente.

**La regla.** Un chequeo que siempre pasa es **peor que ningún chequeo**, porque
genera confianza falsa. Verificar el efecto observable, no la ausencia de error.

**Dónde mirarlo en una web.**

| Falso chequeo | Verificación real |
|---|---|
| `health` que devuelve 200 siempre | Comprobar BD, dependencias y disco |
| *Test* que no tiene `assert` | El test debe poder fallar |
| `try/catch` vacío que loguea y sigue | Al menos propagar o marcar el resultado |
| `if (save()) log("guardado")` donde `save()` siempre devuelve `true` | Verificar lo escrito |
| Log de éxito escrito antes de la operación | Escribirlo después de confirmar |
| Validación de esquema que no valida nada | Casos de prueba negativos |

**Pregunta que destapa todo esto:** *¿este chequeo puede fallar alguna vez?*
Si la respuesta es "no", no está chequeando nada.

---

## 5. Configuración e identidad por instancia

**Qué pasó acá.** Dos sondas del mismo diseño tenían **el display cableado en
pines distintos**. Compilar con los valores por defecto para la unidad equivocada
daba una pantalla muerta con todo lo demás sano. Además, las dos unidades se
identificaban con el mismo `device_id`, y no se podían distinguir.

**La regla.** Lo que varía por instancia va en configuración externa, con un
registro de qué le corresponde a cada una. Nada de valores por instancia
embebidos en el código.

**Dónde mirarlo en una web.**
- URLs, claves o credenciales **hardcodeadas** en el código.
- Configuración que solo existe en la máquina de desarrollo.
- Diferencias no documentadas entre *staging* y producción.
- Comentarios que dicen "en producción cambiar esto".
- Sin `.env.example` ni documentación de las variables requeridas.
- **El síntoma clásico:** anda en local y falla en producción por una variable
  de entorno que falta.

---

## 6. Contradicciones entre fuentes de verdad

**Qué pasó acá.** El código MicroPython decía que el sensor `0x45` era el
estrato MEDIO. El diagrama más nuevo decía que era BAJO. El código quedó
desactualizado respecto de su propio documento. Se resolvió con una **prueba
física**, no con opinión.

**La regla.** Cuando dos fuentes se contradicen, no se elige por antigüedad ni
por autoridad: **se mide**. Y se deja registrado cuál quedó y por qué.

**Dónde mirarlo en una web.**
- La documentación de la API contra el código que la sirve.
- El esquema de la base de datos contra las migraciones.
- Los tipos del *frontend* contra la respuesta real del backend.
- Diagramas de arquitectura que no se actualizaron.

**Cómo resolverlo:** probar contra el sistema real, no contra el documento.
Ver §9 sobre simuladores y contratos.

---

## 7. Diagnóstico insuficiente

**Qué pasó acá.** No había forma de saber desde fuera qué le pasaba al equipo.
Solo se resolvió porque el monitor serie mostraba el motivo de cada reinicio, y
porque se agregó un informe de diagnóstico bajo demanda.

**La regla.** Todo sistema debe poder responder, sin depurar: *¿qué estado
tengo?*, *¿por qué arranqué?*, *¿cuántas veces falló?*

**Dónde mirarlo en una web.**
- Sin logs estructurados (solo `console.log` sueltos).
- Sin identificador de petición para seguir un caso entre servicios.
- Sin endpoint de *health* ni de *diagnóstico*.
- Errores que devuelven 500 sin ningún detalle usable, ni siquiera interno.
- Sin métricas: no se sabe si está fallando hasta que se queja un usuario.

---

## 8. Tiempo, desbordes y contadores

### 8.1 El tiempo no puede ser del cliente

**Qué pasó acá.** La sonda no tenía reloj y mandaba segundos desde el arranque.
Si el backend tomara eso como fecha, toda la serie temporal quedaría mal.

**La regla.** La hora de un evento la asigna el servidor. El cliente puede
mandar su referencia, pero nunca es la fuente de verdad.

**Dónde mirarlo en una web.**
- `new Date()` del navegador usado para fechas de negocio.
- Timestamps de cliente guardados como si fueran del servidor.
- Zonas horarias mezcladas (guardar en hora local).
- Relojes desincronizados entre servicios.

### 8.2 Desbordes de temporizadores y contadores

**Qué pasó acá.** `millis()` se desborda a los 49,7 días. Una comparación
`ahora >= próximo` dejaba de funcionar justo en un equipo pensado para correr
meses.

**La regla.** Restar y comparar con signo, no comparar valores absolutos.
Pensar en qué pasa en el límite del tipo de dato.

**Dónde mirarlo en una web.**
- Enteros de 32 bits para IDs, timestamps o contadores (el famoso *epochalypse*,
  o `INT` para una columna de pedidos).
- Contadores acumulativos que se restan y pueden dar negativo.
- Duraciones calculadas con `Date.now()` sin considerar el reloj del sistema.

### 8.3 Contadores acumulativos requieren deltas

**Qué pasó acá.** El firmware contaba arranques y cortes de luz de forma
acumulativa. Para saber cuántos hubo en un período había que restar. Y las
pruebas de banco contaminaban los datos si se hacían después de poner la base.

**La regla.** Los contadores acumulativos se documentan como tales y se
procesan con deltas. Y la línea de base se toma al final de las pruebas.

**Dónde mirarlo en una web.** Métricas, totales de *stock*, contadores de
facturación, *analytics*. Cualquier número que suba solo.

---

## 9. Reintentos e idempotencia

**Qué pasó acá.** La sonda reintenta hasta 3 veces un envío que pudo haber
llegado. Si el servidor no tolera duplicados, se duplican registros.

**La regla.** Toda operación reintentada debe ser **idempotente**, o llevar una
clave que permita descartar duplicados.

**Dónde mirarlo en una web.**
- Webhooks que el proveedor reintenta.
- Pasarelas de pago (el clásico: dos cobros por un doble clic).
- Envío de mails o SMS reintentado.
- Formularios sin protección contra doble submit.
- *Jobs* de cola que se reprocesan tras un reinicio del *worker*.

**Preguntas:** ¿qué pasa si este endpoint se llama dos veces con lo mismo? ¿Y
si la respuesta se pierde después de aplicar el cambio?

---

## 10. Errores que empeoran las cosas

**Qué pasó acá.** El firmware se reiniciaba cuando fallaba el **envío** a un
servidor que estaba caído. Reiniciar no arregla un servidor ajeno: solo
ensuciaba los contadores y sumaba cuelgues falsos.

**La regla.** Distinguir el fallo propio del fallo ajeno. Un sistema no debe
degradarse por problemas de una dependencia externa que no controla.

**Dónde mirarlo en una web.**
- Reiniciar el servicio porque falla una API de terceros.
- Caída total porque un servicio secundario no responde (sin *fallback*).
- *Retry storms*: reintentar más fuerte cuando el otro lado está saturado.
- Timeouts que cascadian a todo el sistema.

---

## 11. Verificaciones que dependen de la interacción humana

**Qué pasó acá.** El bug de la pantalla solo se encontró porque alguien miró la
pantalla. Todos los chequeos automáticos pasaban.

**La regla.** Lo que solo se verifica manualmente, tarde o temprano no se
verifica. Automatizar, o al menos dejarlo en un checklist obligatorio.

**Dónde mirarlo en una web.**
- Flujos que solo se prueban a mano ("probar el checkout").
- Diseño responsivo sin pruebas automáticas.
- Estados de error que nunca se prueban.
- *Checklist* de release que existe pero no se usa.

---

## 12. Secretos y repositorios

**Qué pasó acá.** El proyecto tenía credenciales reales en el código y un
*dump* de memoria que contenía la red WiFi. El repositorio era público. Se
armó una carpeta limpia para el repo, en vez de confiar en un `.gitignore`.

**La regla.** Ningún secreto en el código ni en el historial. La carpeta del
repositorio se arma con lo que sí se puede publicar, no al revés.

**Dónde mirarlo en una web.** Y ojo: en una web es **peor**, porque el secreto
viaja al navegador.

| Qué buscar | Dónde |
|---|---|
| **Claves de API o tokens en el bundle del frontend** | Los archivos `.js` compilados son públicos |
| `API_KEY`, `SECRET` hardcodeados | Cualquier archivo fuente |
| `.env` commiteado, o en el historial de git | `git log -p` |
| Credenciales en credenciales de CI/CD | Configuración del pipeline |
| Credenciales en logs | Tracing, APM, *error reporting* |
| *Backups* o *dumps* versionados | `backups/`, `*.sql`, `*.dump` |

**Punto específico de web:** cualquier variable usada por el navegador
(`process.env.NEXT_PUBLIC_*`, `VITE_*`, `REACT_APP_*`) **es pública**. Si es un
secreto, no va ahí.

---

## 13. Dependencias y versiones

**Qué pasó acá.** Una librería dejó de compilar con la versión nueva del core.
Y un instalador había actualizado el entorno sin avisar, afectando a otros
proyectos.

**La regla.** Fijar versiones, revisar el *changelog* antes de actualizar, y no
actualizar herramientas compartidas sin verificar el efecto.

**Dónde mirarlo en una web.**
- `package.json` con `^` sin `package-lock.json` versionado.
- Dependencias sin versión fija en producción.
- Actualizaciones mayores sin pruebas.
- Versiones de Node/Python/PHP sin fijar en CI.
- Dependencias con vulnerabilidades conocidas (`npm audit`, `pip-audit`).

---

## 14. Verificación antes de publicar

**Qué pasó acá.** Se publicó un repositorio público con credenciales reales
cerca. Se verificó con un escaneo explícito antes de hacer `push`.

**La regla.** Antes de publicar algo, escanearlo explícitamente. No confiar en
la memoria de "esto estaba limpio".

**Checklist de pre-publicación:**
- [ ] `git log -p` revisado, no solo el estado actual
- [ ] Búsqueda de patrones de secretos en todo el árbol
- [ ] Archivos binarios inspeccionados (pueden contener credenciales)
- [ ] Archivos temporales, logs y backups fuera del repo
- [ ] Datos personales o de clientes fuera del repo

---

## Resumen: los cinco que más cuestan

| # | Pregunta que los destapa |
|---|---|
| 1 | **¿Se puede recuperar el sistema cuando está en el estado de falla?** |
| 2 | **¿Este chequeo puede fallar alguna vez?** |
| 3 | **¿Qué pasa si esta entrada es enorme o inválida?** |
| 4 | **¿Se ve igual de bien que anda?** (progreso, estados, errores) |
| 5 | **¿Qué pasa si esta operación se ejecuta dos veces?** |

> Si solo se van a revisar tres cosas de este documento, que sean **§1.1**,
> **§4** y **§2**. Son las que convierten un problema arreglable en un viaje al
> lugar donde está instalado el equipo.
