import http.client
import json
import threading
import time
import urllib.request

BASE = "http://127.0.0.1:8000"
lines = []
stop = False


def sse():
    c = http.client.HTTPConnection("127.0.0.1", 8000, timeout=60)
    c.request("GET", "/events", headers={"Accept": "text/event-stream"})
    r = c.getresponse()
    buf = b""
    t0 = time.time()
    while time.time() - t0 < 60 and not stop:
        chunk = r.read(1)
        if not chunk:
            break
        buf += chunk
        while b"\n\n" in buf:
            msg, buf = buf.split(b"\n\n", 1)
            for line in msg.split(b"\n"):
                if line.startswith(b"data: "):
                    try:
                        m = json.loads(line[6:])
                        if m.get("t") == "log":
                            lines.append(m["line"])
                    except Exception:
                        pass


th = threading.Thread(target=sse, daemon=True)
th.start()
time.sleep(1)


def cmd(s):
    urllib.request.urlopen(urllib.request.Request(BASE + "/cmd", data=s.encode())).read()


cmd("wifi scan")
time.sleep(18)
aps = [l for l in lines if l.startswith("[wifi] ap ")]
print("AP WiFi detectes:", len(aps))
for a in aps:
    print("  ", a)
cmd("bt scan")
time.sleep(4)
bt = [l for l in lines if l.startswith("[bt]")]
print("BT:", [b for b in bt][:2], "...")
cmd("wifi status")
time.sleep(3)
print("WIFI status lines:", [l for l in lines if l.startswith("[wifi] status")][-1:])
stop = True
th.join(timeout=2)
ok = len(aps) >= 1 and any("indisponible" in b for b in bt)
print("RESEAU OK" if ok else "RESEAU INCOMPLET")
