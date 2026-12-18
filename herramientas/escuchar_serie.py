"""
escuchar_serie.py — Escucha el puerto serie del ESP32 y guarda el log.

Uso:
    python escuchar_serie.py COM6 [segundos]

Es 100% NO destructivo: solo abre el puerto y lee bytes.
Al abrir el puerto se activa DTR/RTS, lo que suele resetear la placa
y hace que el firmware imprima su banner de arranque.

Si el firmware no imprime nada, probamos forzar un reset por hardware
mediante DTR/RTS (circuito auto-reset de la DevKit).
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
    seconds = float(args[1]) if len(args) > 1 else 12.0

    # --no-reset: escuchar sin tocar la placa.
    #
    # Al abrir el puerto se activa DTR/RTS y eso suele resetear la
    # sonda. Cada reset se cuenta como "corte de luz" en el firmware,
    # asi que usar esta opcion cuando se quiera observar sin alterar
    # los contadores de telemetria.
    no_reset = "--no-reset" in sys.argv

    print(f"[+] Abriendo {port} a 115200 baud...")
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
            ser = serial.Serial(port=port, baudrate=115200, timeout=0.2)
    except serial.SerialException as exc:
        print(f"[!] No se pudo abrir {port}: {exc}")
        return 1

    # --- Forzar reset via DTR/RTS (DevKit: DTR=IO0, RTS=EN) ---
    # IO0 alto + pulso en EN => arranque normal desde flash.
    if no_reset:
        print("[+] Sin reset: la placa sigue corriendo sin interrupcion.")
    else:
        try:
            ser.dtr = False
            ser.rts = True
            time.sleep(0.1)
            ser.rts = False
            print("[+] Reset por DTR/RTS enviado.")
        except Exception as exc:
            print(f"[!] No se pudo togglear DTR/RTS: {exc}")

    print(f"[+] Escuchando {seconds:.0f} segundos... (Ctrl+C para cortar)\n")
    print("=" * 60)

    raw = bytearray()
    deadline = time.time() + seconds
    try:
        while time.time() < deadline:
            chunk = ser.read(4096)
            if chunk:
                raw.extend(chunk)
                sys.stdout.write(chunk.decode("utf-8", errors="replace"))
                sys.stdout.flush()
    except KeyboardInterrupt:
        print("\n[+] Interrumpido por el usuario.")

    print("\n" + "=" * 60)
    ser.close()

    if raw:
        out = "log_serie.txt"
        with open(out, "w", encoding="utf-8", errors="replace") as fh:
            fh.write(raw.decode("utf-8", errors="replace"))
        print(f"[+] {len(raw)} bytes capturados. Guardado en {out}")
    else:
        print("[!] No llego ningun byte. Posibles causas:")
        print("    - El firmware no imprime por serie (probable si no es nuestro codigo)")
        print("    - TX/RX del adaptador no conectados al GPIO1/GPIO3")
        print("    - La placa esta en deep sleep")
    return 0


if __name__ == "__main__":
    sys.exit(main())
