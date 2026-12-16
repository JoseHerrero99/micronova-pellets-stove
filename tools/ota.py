#!/usr/bin/env python3
"""Over-the-air firmware update for the stove controller (stdlib only).

Usage:  python tools/ota.py [--host 192.168.68.84] [--bin .pio/build/esp32dev/firmware.bin]
                            [--password XXXX] [--force]

It refuses to update while the stove is starting, shutting down or changing power
(a reboot in the middle would leave it half-way), unless --force is given. After the
upload it waits for the reboot and checks that the new build is running.
"""
import argparse
import base64
import http.client
import hashlib
import json
import os
import sys
import time
import urllib.request

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DEFAULT_BIN = os.path.join(ROOT, ".pio", "build", "esp32dev", "firmware.bin")
LAST_HOST = os.path.join(ROOT, "logs", "last_host.txt")


def auth_header(password):
    if not password:
        return {}
    return {"Authorization": "Basic " + base64.b64encode(f"admin:{password}".encode()).decode()}


def get_json(host, path, password, timeout=6):
    req = urllib.request.Request(f"http://{host}{path}", headers=auth_header(password))
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read().decode())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host")
    ap.add_argument("--bin", default=DEFAULT_BIN)
    ap.add_argument("--password", default=os.environ.get("STOVE_PASSWORD", ""))
    ap.add_argument("--force", action="store_true")
    a = ap.parse_args()

    host = a.host
    if not host and os.path.exists(LAST_HOST):
        host = open(LAST_HOST).read().strip()
    host = host or "estufa.local"

    if not os.path.exists(a.bin):
        sys.exit(f"No existe {a.bin}: compila antes con 'pio run'")
    data = open(a.bin, "rb").read()

    before = get_json(host, "/api/diag", a.password)
    local_md5 = hashlib.md5(data).hexdigest()
    print(f"Actual : fw {before['fw']} md5 {before.get('sketchMd5')} uptime {before['uptime']}s "
          f"(reset: {before['resetReason']})")
    print(f"Nuevo  : md5 {local_md5} ({len(data) // 1024} KB)")
    if before.get("sketchMd5") == local_md5 and not a.force:
        sys.exit("El dispositivo ya ejecuta exactamente este firmware.")
    if before["controller"]["busy"] and not a.force:
        sys.exit("La estufa esta ocupada (encendiendo/apagando/ajustando potencia). Reintenta o usa --force.")

    boundary = "----stoveota" + str(int(time.time()))
    head = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"fw\"; filename=\"firmware.bin\"\r\n"
            f"Content-Type: application/octet-stream\r\n\r\n").encode()
    tail = f"\r\n--{boundary}--\r\n".encode()
    body = head + data + tail

    print(f"Subiendo {len(data) // 1024} KB a {host} ...")
    headers = {"Content-Type": f"multipart/form-data; boundary={boundary}", "Content-Length": str(len(body))}
    headers.update(auth_header(a.password))
    resp = None
    for attempt in range(1, 4):
        try:
            conn = http.client.HTTPConnection(host, 80, timeout=400)
            conn.request("POST", "/update", body=body, headers=headers)
            resp = conn.getresponse()
            text = resp.read().decode("utf-8", "replace")
            conn.close()
            break
        except (OSError, http.client.HTTPException) as e:
            print(f"Intento {attempt} fallido ({type(e).__name__}); reintentando en 10 s ...")
            time.sleep(10)
    if resp is None:
        sys.exit("La subida fallo 3 veces: mira el log del dispositivo (/api/log) o usa USB.")
    if resp.status != 200:
        sys.exit(f"Actualizacion rechazada (HTTP {resp.status}): {text[:200]}")
    print("Subida correcta, esperando el reinicio ...")

    time.sleep(6)
    deadline = time.time() + 90
    while time.time() < deadline:
        try:
            after = get_json(host, "/api/diag", a.password, timeout=4)
        except Exception:
            time.sleep(2)
            continue
        print(f"Ahora  : fw {after['fw']} md5 {after.get('sketchMd5')} uptime {after['uptime']}s "
              f"(reset: {after['resetReason']})")
        if after.get("sketchMd5") == local_md5:
            print("OK: el dispositivo ejecuta el firmware nuevo.")
            return
        if after.get("sketchMd5") == before.get("sketchMd5"):
            sys.exit("AVISO: sigue el firmware anterior (¿rollback?).")
        print("AVISO: el firmware cambio pero el MD5 no coincide con el .bin local (posible padding); "
              "revisa con /api/diag.")
        return
    sys.exit("El dispositivo no ha vuelto en 90 s: revisa la estufa (puede requerir USB).")


if __name__ == "__main__":
    main()
