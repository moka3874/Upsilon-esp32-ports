import argparse
import pathlib

import serial, time, struct

ap = argparse.ArgumentParser(description="Upsilon ESP32-S3 stream test")
ap.add_argument("--port", default="COM5")
args = ap.parse_args()

RAW = pathlib.Path(__file__).resolve().parent / "screen_test.raw"

ser = serial.Serial(args.port, 115200, timeout=0.1)
ser.dtr = False
ser.rts = True
time.sleep(0.1)
ser.rts = False
time.sleep(0.1)
time.sleep(11)
while ser.in_waiting:
    ser.read(ser.in_waiting)

STX, ETX, ESC = 0x02, 0x03, 0x1B
fb = bytearray(320 * 240 * 2)
stats = {"P": 0, "U": 0, "I": 0, "px": 0, "dropped": 0}
state = "idle"
ptype = 0
plen = 0
payload = bytearray()
esc = False


def apply(ptype, payload):
    global stats
    if ptype == 0x49:
        stats["I"] += 1
        print("INFO:", bytes(payload).decode("utf-8", "replace"))
    elif ptype == 0x55 and len(payload) >= 10:
        x, y, w, h, c = struct.unpack("<HHHHH", bytes(payload[:10]))
        stats["U"] += 1
        hi, lo = (c >> 8) & 0xFF, c & 0xFF
        for j in range(h):
            base = ((y + j) * 320 + x) * 2
            for i in range(w):
                fb[base + 2 * i] = hi
                fb[base + 2 * i + 1] = lo
    elif ptype == 0x50 and len(payload) >= 8:
        x, y, w, h = struct.unpack("<HHHH", bytes(payload[:8]))
        need = 8 + 2 * w * h
        if len(payload) < need or w <= 0 or h <= 0 or x + w > 320 or y + h > 240:
            stats["dropped"] += 1
            return
        stats["P"] += 1
        stats["px"] += w * h
        src = payload[8:need]
        for j in range(h):
            dst = ((y + j) * 320 + x) * 2
            fb[dst:dst + 2 * w] = src[j * 2 * w:(j + 1) * 2 * w]


print("activation stream 0x1A...")
ser.write(bytes([0x1A]))

# decode simple : on accumule tout puis on parse
t0 = time.time()
raw = b""
while time.time() - t0 < 30:
    n = ser.in_waiting
    if n:
        raw += ser.read(n)
    time.sleep(0.05)

i = 0
state = "idle"
chk = 0
escon = False
while i < len(raw):
    b = raw[i]
    i += 1
    if state == "idle":
        if b == STX:
            state = "type"
            payload = bytearray()
            esc = False
            chk = 0
    elif state == "type":
        ptype = b
        chk = b
        state = "len0"
    elif state == "len0":
        plen = b
        chk ^= b
        state = "len1"
    elif state == "len1":
        plen |= b << 8
        chk ^= b
        state = "payload" if plen > 0 else "chk"
    elif state == "payload":
        if esc:
            payload.append(b ^ 0x20)
            chk ^= b ^ 0x20
            esc = False
        elif b == ESC:
            esc = True
        else:
            payload.append(b)
            chk ^= b
        if len(payload) >= plen:
            state = "chk"
            escon = False
    elif state == "chk":
        if escon:
            cb = b ^ 0x20
            escon = False
        elif b == ESC:
            escon = True
            continue
        else:
            cb = b
        if cb == (chk & 0xFF):
            state = "etx"
        else:
            stats["dropped"] += 1
            state = "idle"
    elif state == "etx":
        if b == ETX:
            apply(ptype, payload)
        else:
            stats["dropped"] += 1
        state = "idle"

print("stats:", stats)
nonblack = sum(1 for k in range(0, len(fb), 2) if fb[k] != 0 or fb[k + 1] != 0)
print("pixels non-noirs:", nonblack, "/", 320 * 240)
# histogramme rapide des couleurs dominantes
from collections import Counter
c = Counter()
for k in range(0, len(fb), 2):
    c[(fb[k], fb[k + 1])] += 1
print("top couleurs (hi,lo):", c.most_common(8))
# echantillon lignes du haut (bandeau ?)
row0 = set()
for x in range(320):
    row0.add((fb[2 * x], fb[2 * x + 1]))
print("couleurs ligne 0:", len(row0))
RAW.write_bytes(bytes(fb))
print(f"raw sauve : {RAW}")
ser.close()
