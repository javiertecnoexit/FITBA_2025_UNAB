"""
enviar_comando.py — Envía un comando a la sonda y muestra la respuesta.

Uso:
    python enviar_comando.py COM10 [comando] [--no-reset] [--segundos N]

Comandos disponibles en el firmware:
    t  autotest de sensores
    i  informe de diagnostico
    p  abrir portal de configuracion
    r  reiniciar
    f  restaurar valores de fabrica (borra config Y contadores)

--no-reset  evita el pulso DTR/RTS al abrir el puerto. Cada reset se
            cuenta como corte de luz en el firmware, asi que conviene
            usarlo cuando se quiera observar sin alterar los contadores.
"""

import sys
import time
import serial


def main() -> int:
    # La consola de Windows suele ser cp1252 y revienta al imprimir los
    # acentos que manda el firmware. Se fuerza UTF-8 con reemplazo.
    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except Exception:
        pass

    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    port = args[0] if len(args) > 0 else "COM6"
    cmd  = args[1] if len(args) > 1 else "f"

    no_reset = "--no-reset" in sys.argv
    seconds  = 4.0
    if "--segundos" in sys.argv:
        try:
            i = sys.argv.index("--segundos")
            seconds = float(sys.argv[i + 1])
        except (IndexError, ValueError):
            pass

    try:
        if no_reset:
            # Abrir SIN activar DTR/RTS. pyserial aplica el estado
            # guardado recien al abrir, asi que fijarlo antes evita por
            # completo el pulso de reset. Es lo unico que permite
            # observar la sonda sin sumar un corte de luz a sus
            # contadores de telemetria.
            ser = serial.Serial()
            ser.port = port
            ser.baudrate = 115200
            ser.timeout = 0.2
            ser.dtr = False
            ser.rts = False
            ser.open()
        else:
            ser = serial.Serial(port, 115200, timeout=0.2)
    except serial.SerialException as exc:
        print(f"[!] No se pudo abrir {port}: {exc}")
        return 1

    if not no_reset:
        # Pulso DTR/RTS: reinicia la placa. Ver nota arriba.
        ser.dtr = False
        ser.rts = True
        time.sleep(0.1)
        ser.rts = False
        time.sleep(0.3)

    ser.reset_input_buffer()
    ser.write(cmd.encode("utf-8"))
    print(f"[+] Comando '{cmd}' enviado a {port}. Respuesta:\n")

    deadline = time.time() + seconds
    try:
        while time.time() < deadline:
            chunk = ser.read(4096)
            if chunk:
                sys.stdout.write(chunk.decode("utf-8", errors="replace"))
                sys.stdout.flush()
    except KeyboardInterrupt:
        pass

    print()
    ser.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
