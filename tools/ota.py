#!/usr/bin/env python3
"""Over-the-air firmware update for the stove controller (stdlib only).

Usage:  python tools/ota.py [--host 192.168.68.84] [--bin .pio/build/esp32dev/firmware.bin]
                            [--password XXXX] [--force] [--chunked] [--chunk 2048]

Two modes:
  * normal  : one HTTP upload (fast, needs a decent WiFi link)
  * chunked : many small independent requests with resume (slow but survives a weak link).
              Used automatically when the normal upload fails, or forced with --chunked.
              Needs firmware >= 2.2 already running on the device.

It refuses to update while the stove is starting, shutting down or changing power
(a reboot in the middle would leave it half-way), unless --force is given. After the
update it waits for the reboot and checks the MD5 of the new firmware.
"""
import argparse
import base64
import hashlib
import http.client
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


def multipart(data):
    boundary = "----stoveota" + str(int(time.time() * 1000))
    head = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"fw\"; filename=\"firmware.bin\"\r\n"
            f"Content-Type: application/octet-stream\r\n\r\n").encode()
    tail = f"\r\n--{boundary}--\r\n".encode()
    return boundary, head + data + tail


def post(host, path, password, body=b"", ctype=None, timeout=20):
    headers = {"Content-Length": str(len(body))}
    if ctype:
        headers["Content-Type"] = ctype
    headers.update(auth_header(password))
    conn = http.client.HTTPConnection(host, 80, timeout=timeout)
    try:
        conn.request("POST", path, body=body, headers=headers)
        resp = conn.getresponse()
        text = resp.read().decode("utf-8", "replace")
        return resp.status, text
    finally:
        conn.close()


def upload_normal(host, data, password):
    boundary, body = multipart(data)
    for attempt in range(1, 3):
        try:
            status, text = post(host, "/update", password, body, f"multipart/form-data; boundary={boundary}", timeout=400)
            if status == 200:
                return True
            print(f"Rechazada (HTTP {status}): {text[:160]}")
            if status == 409:
                return False
        except (OSError, http.client.HTTPException) as e:
            print(f"Intento {attempt} fallido ({type(e).__name__})")
            time.sleep(8)
    return False


def upload_chunked(host, data, md5, password, chunk):
    size = len(data)

    def status():
        return get_json(host, "/api/ota/status", password, timeout=8)

    def begin():
        code, text = post(host, f"/api/ota/begin?size={size}&md5={md5}", password, timeout=20)
        if code != 200:
            raise RuntimeError(f"begin rechazado (HTTP {code}): {text[:120]}")

    try:
        st = status()
    except Exception as e:
        print(f"Este firmware no admite actualizacion por trozos ({type(e).__name__}). Hace falta USB una vez.")
        return False
    if st.get("busy"):
        print("La estufa esta ocupada; reintenta mas tarde.")
        return False

    begin()
    off, fails, t0, last_print = 0, 0, time.time(), -1
    print(f"Subiendo por trozos de {chunk} bytes (se reanuda solo si el enlace falla) ...")
    while off < size:
        piece = data[off:off + chunk]
        boundary, body = multipart(piece)
        try:
            code, text = post(host, f"/api/ota/chunk?offset={off}", password, body,
                              f"multipart/form-data; boundary={boundary}", timeout=15)
            js = json.loads(text) if text.startswith("{") else {}
            if code == 200:
                off, fails = js["offset"], 0
            elif code == 409:
                # out of sync (a previous chunk landed partially) or update lost: ask the device
                if not js.get("active", True):
                    begin(); off = 0
                else:
                    off = js["offset"]
            else:
                raise RuntimeError(f"HTTP {code}")
        except Exception:
            fails += 1
            if fails > 80:
                print("Demasiados fallos seguidos: abandono.")
                return False
            time.sleep(min(1 + fails * 0.5, 8))
            try:
                st = status()
                if st["active"]:
                    off = st["offset"]
                else:
                    begin(); off = 0
            except Exception:
                pass
            continue
        pct = off * 100 // size
        if pct // 5 != last_print:
            last_print = pct // 5
            rate = off / max(time.time() - t0, 1) / 1024
            print(f"  {pct:3d}%  {off // 1024} KB  ({rate:.1f} KB/s)", flush=True)

    for attempt in range(6):
        try:
            code, text = post(host, "/api/ota/finish", password, timeout=30)
            if code == 200:
                return True
            print(f"finish rechazado (HTTP {code}): {text[:160]}")
            if code == 500:
                return False
        except Exception as e:
            print(f"finish intento {attempt + 1}: {type(e).__name__}")
        time.sleep(3)
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host")
    ap.add_argument("--bin", default=DEFAULT_BIN)
    ap.add_argument("--password", default=os.environ.get("STOVE_PASSWORD", ""))
    ap.add_argument("--force", action="store_true")
    ap.add_argument("--chunked", action="store_true", help="skip the normal upload, go straight to chunked mode")
    ap.add_argument("--chunk", type=int, default=2048, help="chunk size in bytes for chunked mode")
    a = ap.parse_args()

    host = a.host
    if not host and os.path.exists(LAST_HOST):
        host = open(LAST_HOST).read().strip()
    host = host or "estufa.local"

    if not os.path.exists(a.bin):
        sys.exit(f"No existe {a.bin}: compila antes con 'pio run'")
    data = open(a.bin, "rb").read()
    local_md5 = hashlib.md5(data).hexdigest()

    before = get_json(host, "/api/diag", a.password)
    print(f"Actual : fw {before['fw']} md5 {before.get('sketchMd5')} uptime {before['uptime']}s "
          f"(reset: {before['resetReason']}) rssi {before['wifi']['rssi']} dBm")
    print(f"Nuevo  : md5 {local_md5} ({len(data) // 1024} KB)")
    if before.get("sketchMd5") == local_md5 and not a.force:
        sys.exit("El dispositivo ya ejecuta exactamente este firmware.")
    if before["controller"]["busy"] and not a.force:
        sys.exit("La estufa esta ocupada (encendiendo/apagando/ajustando potencia). Reintenta o usa --force.")

    ok = False
    if not a.chunked:
        print(f"Subiendo {len(data) // 1024} KB a {host} ...")
        ok = upload_normal(host, data, a.password)
        if not ok:
            print("La subida normal ha fallado: paso al modo por trozos.")
    if not ok:
        ok = upload_chunked(host, data, local_md5, a.password, a.chunk)
    if not ok:
        sys.exit("La actualizacion no se ha completado. El firmware anterior sigue activo.")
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
