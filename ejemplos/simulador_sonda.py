#!/usr/bin/env python3
"""
simulador_sonda.py — Simula una sonda FITBA enviando datos a la API.

Permite desarrollar y probar la API y el frontend SIN tener el hardware.
Genera lecturas realistas: ciclo día/noche de luz, gradiente térmico entre
los tres estratos, humedad decreciente hacia arriba.

Uso básico:
    python simulador_sonda.py --url https://tu-host/api_recibir.php \
                              --device estratos_01 --key MI_CLAVE

Solo imprimir el payload sin enviarlo:
    python simulador_sonda.py --dry-run

Simular un corte de luz cada 10 lecturas:
    python simulador_sonda.py --url ... --scenario corte_luz

Escenarios disponibles:
    normal        funcionamiento normal
    corte_luz     reinicio por corte electrico cada N lecturas
    cuelgue       reinicio por panic/watchdog cada N lecturas
    luz_saturada  sensor de luz saturado siempre
    sensor_roto   sensor de luz caido (los tres canales en cero)
    sin_wifi      la sonda no logra enviar (timeout simulado)

Dependencias: solo la libreria estandar de Python 3.
"""

import argparse
import json
import math
import random
import sys
import time
import urllib.error
import urllib.request


# ------------------------------------------------------------
#  Constantes que replican el firmware real
# ------------------------------------------------------------
FIRMWARE_VERSION = "3.0.0"

# El campo "integration" del firmware esta en DECIMAS de milisegundo.
INTEGRACIONES_DMS = (137, 1010, 4020)


# ------------------------------------------------------------
#  Modelo de lectura realista
# ------------------------------------------------------------
class SondaSimulada:
    """Genera lecturas plausibles para un invernadero."""

    def __init__(self, device_id: str, intervalo_s: int):
        self.device_id = device_id
        self.intervalo_s = intervalo_s
        self.boot_count = 1
        self.power_on = 0
        self.brownout = 0
        self.crash_panic = 0
        self.wdt_reset = 0
        self.sw_reset = 0
        self.upload_ok = 0
        self.upload_fail = 0
        self.read_ok = 0
        self.read_fail = 0
        self.uptime_s = 0
        self.reset_reason = "POWERON"
        self._paso = 0

    # --- Reinicio simulado ---
    def reiniciar(self, motivo: str) -> None:
        self.boot_count += 1
        self.uptime_s = 0
        self.reset_reason = motivo
        if motivo == "POWERON":
            self.power_on += 1
        elif motivo == "BROWNOUT":
            self.brownout += 1
        elif motivo == "PANIC":
            self.crash_panic += 1
        elif motivo in ("TASK_WDT", "INT_WDT", "WDT"):
            self.wdt_reset += 1
        elif motivo == "SW_RESET":
            self.sw_reset += 1

    # --- Luz segun la hora del dia ---
    def _lux_base(self) -> float:
        """Curva de luz con pico al mediodia."""
        # Se usa el paso como aproximacion de hora del dia para que la
        # demo sea deterministica y se pueda repetir.
        hora = (self._paso * self.intervalo_s / 3600.0) % 24.0
        if hora < 6.0 or hora > 19.5:
            return random.uniform(0, 4)          # noche
        # Dia: seno recortado entre 06:00 y 19:30
        fase = (hora - 6.0) / 13.5
        pico = math.sin(fase * math.pi) ** 1.4
        return 50 + pico * random.uniform(32000, 42000)

    def leer(self, escenario: str) -> dict:
        self._paso += 1
        self.uptime_s += self.intervalo_s

        lux = self._lux_base()

        # Temperatura base segun la hora, mas gradiente vertical:
        # el aire caliente asciende => alto > medio > bajo
        hora = (self._paso * self.intervalo_s / 3600.0) % 24.0
        calor = 18.0 + 8.0 * math.sin(max(0.0, (hora - 6.0) / 13.5) * math.pi)

        t_alto  = calor + random.uniform(1.2, 2.6)
        t_medio = calor + random.uniform(0.0, 0.8)
        t_bajo  = calor - random.uniform(0.6, 1.8)

        # La humedad suele hacer lo contrario: mas cerca del suelo, mas humedad
        h_bajo  = 78.0 + random.uniform(-4, 4)
        h_medio = 72.0 + random.uniform(-4, 4)
        h_alto  = 66.0 + random.uniform(-4, 4)

        # Canales del TSL2561 (ADC de 16 bits SIN signo: 0..65535).
        def canal(valor: float) -> int:
            return int(max(0, min(65535, round(valor))))

        full = canal(lux * 0.125 + random.uniform(-2, 2))
        ir   = canal(full * random.uniform(0.18, 0.32)) if full > 0 else 0
        if full < ir:
            full = ir      # CH0 (compuesta) siempre incluye CH1 (infrarrojo)

        # Coherencia fisica: el lux se calcula A PARTIR de los dos canales.
        # Si los dos estan en cero, el lux tambien lo esta. Sin esto el
        # simulador ensena a la API patrones que en la realidad no existen.
        if full == 0 and ir == 0:
            lux = 0

        saturado = False
        ganancia = 16
        integracion = 1010
        escala = 1.0

        if escenario == "luz_saturada":
            saturado = True
            ganancia = 1
            integracion = 137
            ir = 65535
            full = 65535
            lux = 40000

        if escenario == "sensor_roto":
            ir = 0
            full = 0
            lux = 0

        self.read_ok += 1

        return {
            "estrato_alto":  {"temperature": round(t_alto, 1),  "humidity": round(h_alto, 1)},
            "estrato_medio": {"temperature": round(t_medio, 1), "humidity": round(h_medio, 1)},
            "estrato_bajo":  {"temperature": round(t_bajo, 1),  "humidity": round(h_bajo, 1)},

            "luminosity": int(lux),
            "infrared": ir,
            "full_spectrum": full,

            "light_sensor": {
                "saturated": saturado,
                "gain": ganancia,
                "integration": integracion,
                "scale": escala,
            },

            "timestamp": self.uptime_s,
            "uptime_s": self.uptime_s,

            "diagnostics": {
                "firmware": FIRMWARE_VERSION,
                "reset_reason": self.reset_reason,
                "boot_count": self.boot_count,
                "power_on": self.power_on,
                "brownout": self.brownout,
                "crash_panic": self.crash_panic,
                "wdt_reset": self.wdt_reset,
                "sw_reset": self.sw_reset,
                "upload_ok": self.upload_ok,
                "upload_fail": self.upload_fail,
                "read_ok": self.read_ok,
                "read_fail": self.read_fail,
                "free_heap": random.randint(175000, 195000),
                "min_free_heap": random.randint(160000, 175000),
                "rssi": random.randint(-75, -45),
            },
        }

    def payload(self, escenario: str) -> dict:
        return {
            "device_id": self.device_id,
            "api_key": self.api_key,
            "sensor_readings": [self.leer(escenario)],
        }


# ------------------------------------------------------------
#  Envio
# ------------------------------------------------------------
def enviar(url: str, payload: dict, timeout: float) -> tuple[int, str]:
    """Devuelve (codigo_http, texto_respuesta)."""
    cuerpo = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=cuerpo,
        method="POST",
        headers={
            "Content-Type": "application/json",
            "Content-Length": str(len(cuerpo)),
            "User-Agent": f"FITBA-simulador/{FIRMWARE_VERSION}",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return resp.status, resp.read().decode("utf-8", errors="replace")
    except urllib.error.HTTPError as exc:
        return exc.code, exc.read().decode("utf-8", errors="replace")
    except (urllib.error.URLError, TimeoutError, OSError) as exc:
        return 0, str(exc)


# ------------------------------------------------------------
def main() -> int:
    ap = argparse.ArgumentParser(description="Simulador de sonda FITBA")
    ap.add_argument("--url", required=False,
                    help="URL del endpoint (ej. https://host/api_recibir.php)")
    ap.add_argument("--device", default="estratos_01", help="device_id")
    ap.add_argument("--key", default="REEMPLAZAR_POR_CLAVE_REAL", help="api_key")
    ap.add_argument("--interval", type=int, default=10,
                    help="segundos entre lecturas simuladas (defecto 10)")
    ap.add_argument("--count", type=int, default=20,
                    help="cuantas lecturas generar (defecto 20)")
    ap.add_argument("--scenario", default="normal",
                    choices=["normal", "corte_luz", "cuelgue", "luz_saturada",
                             "sensor_roto", "sin_wifi"],
                    help="escenario a simular")
    ap.add_argument("--every", type=int, default=10,
                    help="en escenarios de reinicio, cada cuantas lecturas ocurre")
    ap.add_argument("--timeout", type=float, default=10.0)
    ap.add_argument("--dry-run", action="store_true",
                    help="imprime los payloads sin enviarlos")
    args = ap.parse_args()

    if not args.dry_run and not args.url:
        ap.error("--url es obligatorio salvo con --dry-run")

    sonda = SondaSimulada(args.device, args.interval)
    sonda.api_key = args.key

    print(f"[SIM] Sonda {args.device} · firmware {FIRMWARE_VERSION}")
    print(f"[SIM] Escenario: {args.scenario} · {args.count} lecturas · "
          f"intervalo {args.interval}s")
    print("-" * 64)

    exitosos = 0
    fallidos = 0

    for i in range(1, args.count + 1):
        payload = sonda.payload(args.scenario)

        if args.dry_run:
            print(json.dumps(payload, indent=2, ensure_ascii=False))
            print("-" * 64)
            exitosos += 1
            continue

        codigo, cuerpo = enviar(args.url, payload, args.timeout)

        if codigo == 200:
            sonda.upload_ok += 1
            exitosos += 1
            estado = "OK"
        else:
            sonda.upload_fail += 1
            fallidos += 1
            estado = f"ERR {codigo}"

        lect = payload["sensor_readings"][0]
        print(f"[{i:3}/{args.count}] {estado:8} "
              f"T_alto={lect['estrato_alto']['temperature']:5} "
              f"T_med={lect['estrato_medio']['temperature']:5} "
              f"T_baj={lect['estrato_bajo']['temperature']:5} "
              f"lux={lect['luminosity']:6} "
              f"boot={sonda.boot_count} uptime={sonda.uptime_s}s")

        if codigo not in (0, 200) and cuerpo:
            print(f"          respuesta: {cuerpo[:120]}")

        # Reinicios simulados
        if not args.dry_run and args.every > 0 and i % args.every == 0:
            if args.scenario == "corte_luz":
                print("          >>> corte de luz: la sonda se apaga y vuelve")
                sonda.reiniciar("POWERON")
            elif args.scenario == "cuelgue":
                motivo = random.choice(["PANIC", "TASK_WDT", "INT_WDT"])
                print(f"          >>> cuelgue simulado ({motivo}): reinicio")
                sonda.reiniciar(motivo)

        if not args.dry_run:
            time.sleep(min(args.interval, 3))

    print("-" * 64)
    print(f"[SIM] Fin. {exitosos} OK, {fallidos} fallidos.")
    if not args.dry_run:
        print(f"[SIM] Contadores finales: boot={sonda.boot_count} "
              f"cortes_luz={sonda.power_on} cuelgues="
              f"{sonda.crash_panic + sonda.wdt_reset}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
