import http.client
import json
import threading
import time
import urllib.request

BASE = "http://127.0.0.1:8000"
got = {"rect": 0, "uni": 0, "info": 0, "log": 0}
stop = False


def sse():
    global stop
    c = http.client.HTTPConnection("127.0.0.1", 8000, timeout=30)
    c.request("GET", "/events", headers={"Accept": "text/event-stream"})
    r = c.getresponse()
    buf = b""
    t0 = time.time()
    while time.time() - t0 < 35 and not stop:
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
                        got[m.get("t", "?")] = got.get(m.get("t", "?"), 0) + 1
                    except Exception:
                        pass


th = threading.Thread(target=sse, daemon=True)
th.start()
time.sleep(1)
# activer le stream cote ESP32
urllib.request.urlopen(urllib.request.Request(BASE + "/key", data=bytes([0x1A]))).read()
time.sleep(12)
print("apres sync:", got)
# envoyer une touche (Home) -> doit generer des rects
urllib.request.urlopen(urllib.request.Request(BASE + "/key", data=b"h")).read()
time.sleep(6)
print("apres touche:", got)
stop = True
th.join(timeout=3)
ok = got.get("rect", 0) > 5 and got.get("uni", 0) > 2 and got.get("info", 0) >= 1
print("WEB OK" if ok else "WEB INCOMPLET", got)
