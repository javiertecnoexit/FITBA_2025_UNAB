# Procedimiento de visita a campo — reemplazo de placa

Para reemplazar la placa de la sonda 1 con **un solo viaje**. La clave del
procedimiento es que todo lo que pueda salir mal tenga una salida dentro del
propio sitio, sin necesidad de volver.

---

## Antes de salir — checklist de verificación

No salir sin tildar todo esto. Es la parte que hace posible el viaje único.

### La placa nueva

- [ ] Firmware compilado con `unidades/estratos_01.h` activo
      (`identidad.h` = `estratos_01`, `TFT_DC 16`, `TFT_RST 17`)
- [ ] Flasheada y verificada en banco
- [ ] **Arranca y muestra la ventana de configuración** (4 s, con la barra)
- [ ] **La pantalla muestra lecturas legibles** — el paso que no se puede saltear
- [ ] Los 4 sensores responden en el autotest (`t`)
- [ ] Abre el portal solo al encender (sin WiFi configurado)
- [ ] Se puede guardar una configuración desde el celular sin que se caiga la red
- [ ] Contadores en cero (`f`) — línea base limpia

### Lo que hay que llevar

| Elemento | Por qué |
|---|---|
| **Notebook + cable USB** | Convierte un segundo viaje en una reparación de 5 minutos. Pesa nada. |
| Adaptador USB-serie de repuesto | Por si el CH9102 de la placa falla |
| Fuente y cable de alimentación **del sitio** (si hay repuesto) | Descartar brownout |
| `backups/sonda_flash_backup_4MB.bin` | Para restaurar si hace falta |
| Esta lista impresa | — |

> **No ir sin la notebook.** Todo el plan apuesta a poder reprogramar en el
> sitio si algo no sale como se esperaba.

### Datos que conviene tener a mano

- [ ] Credenciales WiFi del campo, **verificadas contra un dispositivo que ya
      esté conectado** (el celular). Un error de tecleo es la falla más común.
- [ ] Confirmar que la red del campo es 2,4 GHz (el ESP32 **no** soporta 5 GHz)
- [ ] La dirección de la API y la `api_key`
- [ ] El número de serie físico de la sonda para el registro

---

## En el sitio

### 1. Registrar el estado actual

Antes de tocar nada, sacar una foto de la instalación y anotar:

- Cómo está conectada la alimentación (fuente, cable, largo)
- Si hay indicadores encendidos en la placa vieja
- La hora de llegada

### 2. Revisar lo que mató a la placa vieja

**Este paso es el que evita que la nueva se muera igual.**

- [ ] Mirar si **GPIO0** tiene algo tocándolo a masa. Si la carcasa o un cable
      lo presiona, cualquier placa nueva entra en modo descarga y queda muerta.
- [ ] Revisar el cableado visualmente: cables sueltos, soldaduras frías, hilos
      pelados tocándose.
- [ ] Medir la tensión de alimentación con la sonda conectada. Debe mantenerse
      por encima de **4,8 V** en el pin `VIN`, o **3,25 V** en `3V3`.
- [ ] Si la fuente es un cargador o un cable largo/fin, **cambiarlo**: el WiFi
      pica ~350 mA al transmitir y una caída de tensión se ve exactamente como
      un cuelgue que el corte de luz no arregla.

### 3. Reemplazar la placa

- [ ] Cortar la alimentación
- [ ] Desconectar la placa vieja
- [ ] **Anotar el orden de los cables antes de desconectar** (foto)
- [ ] Conectar la placa nueva
- [ ] Verificar que **GPIO0 quede libre**, sin nada tocándolo

### 4. Primer encendido

- [ ] Alimentar. Debe verse la pantalla de arranque con la barra de 4 s.
- [ ] **Si no se ve nada en la pantalla:** revisar los pines de display.
      Con backlight encendido pero pantalla en negro, `DC` y `RST` están mal.
- [ ] Esperar a que aparezca `SONDA-estratos_01` como red WiFi temporal.

### 5. Configurar la WiFi

1. Con el celular, conectarse a **`SONDA-estratos_01`** (sin clave).
2. Abrir `http://192.168.4.1/`
3. **Antes de tocar nada**, mirar `http://192.168.4.1/status`:
   tiene que mostrar lecturas de los 4 sensores. Si algo está en cero, parar
   acá y revisar el cableado.
4. Cargar: red WiFi, clave, ID (debe decir `estratos_01`), URL y `api_key`.
5. **Verificar la clave contra el celular** — el resumen muestra cuántos
   caracteres tiene. Comparar con la clave conocida.
6. Guardar.

> **La red temporal se va a desconectar después de guardar.** Es lo esperado:
> la sonda se reinicia para conectarse a la red real.

### 6. Confirmar que conecta

- [ ] Volver a entrar a la red de la sonda, o a la red recién configurada
- [ ] `http://192.168.4.1/status` muestra la IP asignada y RSSI
- [ ] La pantalla muestra el ícono de WiFi y el contador de envíos OK
- [ ] En el backend aparece el primer registro con `device_id: estratos_01`

### 7. Registrar el estado final

- [ ] `boot_count` y contadores en cero (línea base)
- [ ] RSSI en el sitio
- [ ] Hora de instalación
- [ ] Foto del equipo terminado

---

## Si algo sale mal

| Situación | Qué hacer |
|---|---|
| **Pantalla en negro, backlight encendido** | `DC`/`RST` mal conectados. Corregir el cableado, no es la placa. |
| **No aparece la red `SONDA-estratos_01`** | Cortar y restaurar alimentación. En los primeros 4 s, **mantener BOOT** para forzar el portal. |
| **No conecta a la WiFi del campo** | Esperar 3 arranques: se abre el portal solo (**modo seguro**). Revisar que la red sea 2,4 GHz y que la clave sea correcta. |
| **La pantalla se queda en la ventana de arranque** | Mantener BOOT 4 s → se abre el portal. |
| **Nada de lo anterior** | Conectar la notebook y leer el monitor serie (`python herramientas\escuchar_serie.py COM6 30`). |
| **La placa no da señales de vida** | Medir tensión. Si hay tensión y no responde, probar con la notebook y `esptool`. Si `esptool` conecta pero no hay log, GPIO0 está a masa. |

---

## Comandos útiles

```bash
# Escuchar la sonda sin reiniciarla
python herramientas\escuchar_serie.py COM10 30 --no-reset

# Informe de diagnostico
python herramientas\enviar_comando.py COM10 i --no-reset

# Autotest de sensores
python herramientas\enviar_comando.py COM10 t --no-reset

# Abrir el portal a distancia
python herramientas\enviar_comando.py COM10 p --no-reset

# Identificar la placa
python -m esptool --port COM10 flash-id

# Flashear el firmware nuevo
python -m esptool --port COM10 --connect-attempts 10 --baud 460800 write-flash ^
    0x1000 build\sonda_estratos_v3.ino.bootloader.bin ^
    0x8000 build\sonda_estratos_v3.ino.partitions.bin ^
    0xe000 <ruta>\boot_app0.bin ^
    0x10000 build\sonda_estratos_v3.ino.bin
```

---

## Nota para el backend

Al reemplazar la placa conservando el `device_id`, el `boot_count` del equipo
nuevo **arranca desde cero** y será menor que el último registrado. Los deltas
de contadores se calculan restando, así que un salto hacia abajo no debe
interpretarse como cortes de luz. Ver
[`BASE_DE_DATOS.md`](BASE_DE_DATOS.md#4-tabla-eventos_sistema): toca registrar
un evento `otro` con detalle y no computar deltas negativos.
