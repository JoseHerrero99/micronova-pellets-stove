#!/usr/bin/env python3
"""Monitor for the stove controller (stdlib only).

Polls the device over HTTP and keeps everything in ./logs so it can be analysed later:

  logs/device.log   firmware log (including the log of the previous boot after a crash)
  logs/state.jsonl  state samples (on change, and at least once a minute)
  logs/diag.jsonl   full diagnostics once a minute (heap, stacks, serial link counters...)
  logs/alerts.log   things that deserve attention (reboots, link lost, alarms, low memory...)
  logs/status.txt   one-screen summary of the latest data (overwritten every cycle)

Usage:  python tools/stovemon.py [--host 192.168.68.84] [--interval 20] [--password XXXX]

The device serves one HTTP client at a time over WiFi, so keep the interval gentle
(20 s by default, full diagnostics every 2 min); polling every few seconds made the
local web UI slow.
"""
import argparse
import base64
import json
import os
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
LOGS = os.path.join(ROOT, "logs")
LAST_HOST = os.path.join(LOGS, "last_host.txt")


def now():
    return datetime.now().strftime("%Y-%m-%d %H:%M:%S")


class Device:
    def __init__(self, host, password):
        self.host = host
        self.password = password

    def get(self, path, timeout=8):
        req = urllib.request.Request(f"http://{self.host}{path}")
        if self.password:
            tok = base64.b64encode(f"admin:{self.password}".encode()).decode()
            req.add_header("Authorization", "Basic " + tok)
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read().decode("utf-8", "replace"), r.headers


def append(name, text):
    with open(os.path.join(LOGS, name), "a", encoding="utf-8") as f:
        f.write(text)


def alert(msg):
    line = f"{now()} {msg}"
    print("ALERT", line, flush=True)
    append("alerts.log", line + "\n")


def candidates(arg):
    out = []
    if arg:
        out.append(arg)
    if os.path.exists(LAST_HOST):
        out.append(open(LAST_HOST).read().strip())
    out.append("estufa.local")
    seen = []
    for h in out:
        if h and h not in seen:
            seen.append(h)
    return seen


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host")
    ap.add_argument("--interval", type=float, default=20.0)
    ap.add_argument("--password", default=os.environ.get("STOVE_PASSWORD", ""))
    a = ap.parse_args()
    os.makedirs(LOGS, exist_ok=True)

    dev = None
    log_next = 0
    last_state_key = None
    last_state_write = 0.0
    last_diag = 0.0
    last_uptime = None
    last_comm_bad = None
    last_event_id = None
    reachable = None        # None = unknown, True/False
    comm_ok = True
    offline_since = None
    last_diag_obj = {}

    while True:
        if dev is None:
            for h in candidates(a.host):
                try:
                    d = Device(h, a.password)
                    d.get("/api/state", timeout=4)
                    dev = d
                    open(LAST_HOST, "w").write(h)
                    break
                except Exception:
                    continue
            if dev is None:
                if reachable is not False:
                    offline_since = now()
                    alert("controlador NO alcanzable")
                reachable = False
                time.sleep(max(a.interval, 5))
                continue
            if reachable is False:
                alert(f"controlador de nuevo alcanzable en {dev.host} (caido desde {offline_since})")
            reachable = True

        try:
            body, _ = dev.get("/api/state")
            st = json.loads(body)

            key = (st["state"], st["raw"], st["on"], st["power"], st["comm"], st["timerMin"], st["alarm"],
                   st["schedEnabled"], round(float(st["temp"]), 1), st["adjusting"])
            t = time.time()
            if key != last_state_key or t - last_state_write >= 60:
                append("state.jsonl", json.dumps({"t": now(), **st}, ensure_ascii=False) + "\n")
                last_state_key, last_state_write = key, t

            ev = st.get("event", {})
            if last_event_id is not None and ev.get("id") != last_event_id and ev.get("msg"):
                alert(f"evento del dispositivo [{ev.get('level')}]: {ev['msg']}")
            last_event_id = ev.get("id")

            if last_uptime is not None and st["uptime"] < last_uptime:
                alert(f"REINICIO detectado (uptime {last_uptime}s -> {st['uptime']}s)")
            last_uptime = st["uptime"]

            txt, hdr = dev.get(f"/api/log?since={log_next}")
            if txt:
                stamp = datetime.now().strftime("%H:%M:%S")
                if hdr.get("X-Truncated") == "1":
                    append("device.log", f"{stamp} | ... (lineas perdidas) ...\n")
                for line in txt.splitlines():
                    append("device.log", f"{stamp} | {line}\n")
            log_next = int(hdr.get("X-Next", log_next))

            if t - last_diag >= 120 or not last_diag_obj:
                last_diag = t
                dg = json.loads(dev.get("/api/diag")[0])
                last_diag_obj = dg
                append("diag.jsonl", json.dumps({"t": now(), **dg}, ensure_ascii=False) + "\n")
                mem = dg["memory"]
                if mem["heapMin"] < 20000:
                    alert(f"memoria libre minima baja: {mem['heapMin']} bytes")
                for name, free in mem["stackFreeBytes"].items():
                    if free and free < 512:
                        alert(f"pila casi agotada en la tarea {name}: {free} bytes libres")
                bad = dg["comm"]["badChecksum"]
                if last_comm_bad is not None and bad > last_comm_bad:
                    alert(f"checksums erroneos en el enlace con la estufa: +{bad - last_comm_bad}")
                last_comm_bad = bad

            if not st["comm"] and comm_ok:
                alert("SIN comunicacion con la estufa (cable/circuito)")
            elif st["comm"] and not comm_ok:
                alert("comunicacion con la estufa restablecida")
            comm_ok = bool(st["comm"])

            c = last_diag_obj.get("comm", {})
            summary = [
                f"actualizado {now()}  host {dev.host}",
                f"estado {st['state']} '{st['stateName']}' (raw {st['raw']})  encendida={st['on']}  alarma={st['alarm']}",
                f"temperatura {st['temp']} C  potencia {st['power']}  ajustando={st['adjusting']}  temporizador {st['timerMin']} min",
                f"enlace estufa ok={st['comm']}  lecturas {c.get('reads')} ok {c.get('ok')} reintentos {c.get('retries')} "
                f"sin_respuesta {c.get('timeouts')} checksum_malo {c.get('badChecksum')}",
                f"firmware {st['fw']} build {last_diag_obj.get('build')}  uptime {st['uptime']}s  wifi {st['rssi']} dBm  heap {st['heap']}",
                f"ultimo evento: {ev.get('msg')}",
            ]
            with open(os.path.join(LOGS, "status.txt"), "w", encoding="utf-8") as f:
                f.write("\n".join(summary) + "\n")
        except (urllib.error.URLError, OSError, ValueError, KeyError) as e:
            if reachable is not False:
                offline_since = now()
                alert(f"conexion perdida con el controlador ({e})")
            reachable = False
            dev = None
            time.sleep(max(a.interval, 5))
            continue

        time.sleep(a.interval)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
