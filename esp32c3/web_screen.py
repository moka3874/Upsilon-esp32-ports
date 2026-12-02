#!/usr/bin/env python3
"""Interface web pour Upsilon sur ESP32-C3 (USB serie).

Brancher l'ESP32-C3, lancer :
    python web_screen.py [--port COM5] [--web 8000]

Puis ouvrir http://localhost:8000 : ecran 320x240 en direct, clavier
(physique + boutons) et console serie.

Protocole :
  ESP32 -> PC : texte console en clair + trames binaires
    STX(02) TYPE LEN16LE PAYLOAD ETX(03), echappement ESC(1B)+xor20.
    'I' = info, 'P' = pushRect (x,y,w,h u16 + RGB565), 'U' = pushUniform.
  PC -> ESP32 : touches (voir README_ESP32C3) + 0x1A stream ON (idempotent),
    0x18 stream OFF, 0x19 resync, 0x1D verbose, 0x1E Poincare, 0x1C stockage.
"""
import argparse
import base64
import json
import queue
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.stderr.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

try:
    import serial
except ImportError:
    raise SystemExit("pyserial requis : python -m pip install pyserial")

STX, ETX, ESC = 0x02, 0x03, 0x1B
W, H = 320, 240

sse_queues = []
sse_lock = threading.Lock()
log_lines = []
log_lock = threading.Lock()

# Un seul proprietaire du port serie : toutes les ecritures passent par ce verrou
# (touches web, commandes).
serial_lock = threading.Lock()


def sse_broadcast(obj):
    msg = "data: " + json.dumps(obj) + "\n\n"
    with sse_lock:
        for q in list(sse_queues):
            try:
                q.put_nowait(msg)
            except queue.Full:
                pass


def log_broadcast(line):
    with log_lock:
        log_lines.append(line)
        del log_lines[:-80]
    sse_broadcast({"t": "log", "line": line})


class Framer:
    """Decode le flux serie : texte en clair + trames binaires echappees."""

    def __init__(self):
        self.reset()
        self.text = bytearray()

    def reset(self):
        self.state = "idle"  # idle | type | len0 | len1 | payload | chk | etx
        self.ftype = 0
        self.flen = 0
        self.payload = bytearray()
        self.esc = False
        self.chk = 0

    def feed(self, data):
        for b in data:
            if self.state == "idle":
                if b == STX:
                    self.state = "type"
                    self.payload = bytearray()
                    self.esc = False
                    self.chk = 0
                elif b in (10, 13):
                    if self.text:
                        line = self.text.decode("utf-8", "replace")
                        log_broadcast(line)
                        self.text = bytearray()
                elif b == 9 or 32 <= b <= 126:
                    self.text.append(b)
                    if len(self.text) > 300:
                        line = self.text.decode("utf-8", "replace")
                        log_broadcast(line)
                        self.text = bytearray()
                # autres octets de controle : ignores (jamais de binaire en clair)
            elif self.state == "type":
                self.ftype = b
                self.chk = b
                self.state = "len0"
            elif self.state == "len0":
                self.flen = b
                self.chk ^= b
                self.state = "len1"
            elif self.state == "len1":
                self.flen |= b << 8
                self.chk ^= b
                if self.flen > 4096:
                    self.reset()  # incoherent : resync
                else:
                    self.state = "payload" if self.flen > 0 else "chk"
            elif self.state == "payload":
                if self.esc:
                    self.payload.append(b ^ 0x20)
                    self.chk ^= b ^ 0x20
                    self.esc = False
                elif b == ESC:
                    self.esc = True
                else:
                    self.payload.append(b)
                    self.chk ^= b
                if len(self.payload) >= self.flen:
                    self.state = "chk"
                    self.esc = False
            elif self.state == "chk":
                if self.esc:
                    cb = b ^ 0x20
                    self.esc = False
                elif b == ESC:
                    self.esc = True
                    continue
                else:
                    cb = b
                if cb == (self.chk & 0xFF):
                    self.state = "etx"
                else:
                    self.reset()  # checksum faux : paquet corrompu, resync
            elif self.state == "etx":
                if b == ETX:
                    self.dispatch()
                self.reset()

    def dispatch(self):
        try:
            if self.ftype == 0x49:  # 'I' info
                sse_broadcast({"t": "info", "msg": bytes(self.payload).decode("utf-8", "replace")})
            elif self.ftype == 0x55:  # 'U' uniform
                if len(self.payload) < 10:
                    return
                x, y, w, h, c = struct.unpack("<HHHHH", bytes(self.payload[:10]))
                if w <= 0 or h <= 0 or x + w > 320 or y + h > 240:
                    return
                sse_broadcast({"t": "uni", "x": x, "y": y, "w": w, "h": h, "c": c})
            elif self.ftype in (0x50, 0x52):  # 'P' brut, 'R' RLE
                if len(self.payload) < 8:
                    return
                x, y, w, h = struct.unpack("<HHHH", bytes(self.payload[:8]))
                if w <= 0 or h <= 0 or x + w > 320 or y + h > 240:
                    return
                if self.ftype == 0x50:
                    px = bytes(self.payload[8:8 + 2 * w * h])
                    if len(px) != 2 * w * h:
                        return
                else:
                    # RLE : [count u16 LE][hi][lo]...
                    px = bytearray()
                    d = bytes(self.payload[8:])
                    i = 0
                    while len(px) < 2 * w * h and i + 4 <= len(d):
                        c = d[i] | (d[i + 1] << 8)
                        if c == 0 or len(px) + 2 * c > 2 * w * h:
                            return
                        px += bytes([d[i + 2], d[i + 3]]) * c
                        i += 4
                    if len(px) != 2 * w * h:
                        return
                    px = bytes(px)
                sse_broadcast({"t": "rect", "x": x, "y": y, "w": w, "h": h,
                               "px": base64.b64encode(px).decode("ascii")})
        except Exception:
            self.reset()


PAGE = """<!DOCTYPE html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Upsilon ESP32-C3</title>
<style>
body{font-family:system-ui,sans-serif;background:#14161a;color:#eee;margin:0;padding:12px}
#wrap{display:flex;gap:16px;flex-wrap:wrap}
#screen{border:2px solid #444;background:#000;image-rendering:pixelated;width:640px;height:480px}
.panel{background:#1e2126;border-radius:8px;padding:12px;min-width:280px;flex:1}
button{font-size:15px;margin:2px;padding:8px 12px;border-radius:6px;border:1px solid #555;background:#2a2e35;color:#eee;cursor:pointer}
button:active{background:#3a4048}
#keys{display:grid;grid-template-columns:repeat(5,1fr);gap:2px;max-width:420px}
#log{background:#0b0d10;color:#9fe8a9;font-family:monospace;font-size:12px;height:180px;overflow-y:auto;padding:8px;white-space:pre-wrap}
#status{color:#ffd166;font-size:13px;margin:6px 0}
small{color:#999}
</style></head><body>
<h2>Upsilon sur ESP32-C3 <small id="status">connexion…</small></h2>
<div id="wrap">
<div><canvas id="screen" width="320" height="240"></canvas>
<div><small>Cliquez sur la page puis utilisez le clavier, ou les boutons.</small></div></div>
<div class="panel">
<div>
<button id="bConnect">Connecter écran</button>
<button id="bDisconnect">Déconnecter</button>
<button id="bResync">Resync</button>
<button id="bRes">SD/HD</button>
<button id="bVerbose">Verbose</button>
<button id="bReveal">Voir mdp</button>
</div>
<div id="keys" style="margin-top:8px"></div>
<div style="margin-top:8px">
<button data-k="info">info</button><button data-k="demo">demo</button>
<button data-k="poincare">Poincaré</button><button data-k="storage">Stockage</button>
</div>
<h3>Console</h3><div id="log"></div>
</div></div>
<script>
const cv=document.getElementById('screen'),ctx=cv.getContext('2d');
let SW=320,SH=240,img=ctx.createImageData(SW,SH);
function clearImg(){for(let i=0;i<img.data.length;i+=4){img.data[i+3]=255;}ctx.putImageData(img,0,0);}
clearImg();
function setSize(w,h){
  if(w===SW&&h===SH)return;
  SW=w;SH=h;cv.width=w;cv.height=h;img=ctx.createImageData(w,h);clearImg();
}
let live=false;
let needPaint=false;
function schedulePaint(){
  if(needPaint)return;needPaint=true;
  requestAnimationFrame(()=>{needPaint=false;ctx.putImageData(img,0,0);});
}
function rgb565to888(v){return [(v>>11&31)*255/31,(v>>5&63)*255/63,(v&31)*255/31];}
function paintRect(x,y,w,h,px){
  const o=img.data;
  for(let j=0;j<h;j++)for(let i=0;i<w;i++){
    const v=px[j*w+i],k=((y+j)*SW+x+i)*4;
    o[k]=(v>>11&31)*255/31;o[k+1]=(v>>5&63)*255/63;o[k+2]=(v&31)*255/31;
  }
  schedulePaint();
}
function paintUni(x,y,w,h,c){
  const r=(c>>11&31)*255/31,g=(c>>5&63)*255/63,b=(c&31)*255/31,o=img.data;
  for(let j=0;j<h;j++)for(let i=0;i<w;i++){
    const k=((y+j)*SW+x+i)*4;o[k]=r;o[k+1]=g;o[k+2]=b;
  }
  schedulePaint();
}
const es=new EventSource('/events');
es.onmessage=e=>{
  const m=JSON.parse(e.data);
  if(m.t==='info'){
    live=true;
    const r=/([0-9]+)x([0-9]+)/.exec(m.msg||'');
    if(r)setSize(parseInt(r[1],10),parseInt(r[2],10));
    document.getElementById('status').textContent='écran live ✔ '+m.msg;
  }
  else if(m.t==='rect'){
    const raw=atob(m.px),px=new Uint16Array(m.w*m.h);
    for(let i=0;i<px.length;i++)px[i]=(raw.charCodeAt(2*i)<<8)|raw.charCodeAt(2*i+1);
    paintRect(m.x,m.y,m.w,m.h,px);live=true;
  }
  else if(m.t==='uni'){paintUni(m.x,m.y,m.w,m.h,m.c);live=true;}
  else if(m.t==='log'){
    const l=document.getElementById('log');l.textContent+=(m.line+'\\n');l.scrollTop=l.scrollHeight;
  }
};
async function send(b){await fetch('/key',{method:'POST',body:b});}
function sendStr(s){send(new TextEncoder().encode(s));}
document.getElementById('bConnect').onclick=()=>send(new Uint8Array([0x1A]));
document.getElementById('bDisconnect').onclick=()=>send(new Uint8Array([0x18]));
document.getElementById('bResync').onclick=()=>send(new Uint8Array([0x19]));
document.getElementById('bRes').onclick=()=>send(new Uint8Array([0x16]));
document.getElementById('bVerbose').onclick=()=>send(new Uint8Array([0x1D]));
document.getElementById('bReveal').onclick=()=>send(new Uint8Array([0x04]));
document.querySelectorAll('[data-k]').forEach(b=>b.onclick=()=>{
  const k=b.dataset.k;
  if(k==='info')sendStr('info\\n');else if(k==='demo')sendStr('demo\\n');
  else if(k==='poincare')send(new Uint8Array([0x1E]));
  else if(k==='storage')send(new Uint8Array([0x1C]));
});
const btns=[['▲','\\x1b[A'],['▼','\\x1b[B'],['◀','\\x1b[D'],['▶','\\x1b[C'],['OK',' '],['EXE','\\r'],['Home','h'],['Back','\\x1b'],['+','+'],['-','-'],['×','*'],['÷','/'],['^','^'],['(', '('],[')',')'],['.','.'],['0','0'],['1','1'],['2','2'],['3','3'],['4','4'],['5','5'],['6','6'],['7','7'],['8','8'],['9','9']];
const keys=document.getElementById('keys');
btns.forEach(([label,code])=>{const b=document.createElement('button');b.textContent=label;b.onclick=()=>sendStr(code);keys.appendChild(b);});
document.addEventListener('keydown',e=>{
  if(e.key==='Tab'){e.preventDefault();sendStr('\\t');return;}
  if(e.key==='Enter'){sendStr('\\r');return;}
  if(e.key==='Backspace'){e.preventDefault();send(new Uint8Array([127]));return;}
  if(e.key==='Escape'){send(new Uint8Array([0x1b]));return;}
  if(e.key==='ArrowUp'){sendStr('\\x1b[A');return;}
  if(e.key==='ArrowDown'){sendStr('\\x1b[B');return;}
  if(e.key==='ArrowLeft'){sendStr('\\x1b[D');return;}
  if(e.key==='ArrowRight'){sendStr('\\x1b[C');return;}
  if(e.key.length===1){sendStr(e.key);return;}
});
</script></body></html>
"""


class Handler(BaseHTTPRequestHandler):
    ser = None

    def log_message(self, *a):
        pass

    def do_GET(self):
        if self.path == "/":
            body = PAGE.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store, must-revalidate")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/events":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-cache")
            self.send_header("Connection", "keep-alive")
            self.end_headers()
            q = queue.Queue(maxsize=500)
            with sse_lock:
                sse_queues.append(q)
            try:
                while True:
                    msg = q.get()
                    self.wfile.write(msg.encode("utf-8"))
                    self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError, OSError):
                pass
            finally:
                with sse_lock:
                    if q in sse_queues:
                        sse_queues.remove(q)
        else:
            self.send_error(404)

    def do_POST(self):
        if self.path == "/key":
            n = int(self.headers.get("Content-Length", 0))
            data = self.rfile.read(n) if n > 0 else b""
            try:
                if Handler.ser is not None:
                    with serial_lock:
                        Handler.ser.write(data)
                self.send_response(204)
                self.end_headers()
            except Exception as ex:
                self.send_error(500, str(ex))
        elif self.path == "/cmd":
            n = int(self.headers.get("Content-Length", 0))
            data = self.rfile.read(n) if n > 0 else b""
            try:
                if Handler.ser is not None:
                    # 0x06 = marqueur commande (non jouee comme touches)
                    with serial_lock:
                        Handler.ser.write(b"\x06" + data + b"\n")
                self.send_response(204)
                self.end_headers()
            except Exception as ex:
                self.send_error(500, str(ex))
        else:
            self.send_error(404)


class Server(ThreadingHTTPServer):
    """ThreadingHTTPServer tolerant aux deconnexions brutales du navigateur.

    Le navigateur ouvre des connexions speculatives (preconnect) qu'il ferme
    aussitot, et ferme la connexion SSE en quittant la page. Sans ce
    garde-fou, socketserver imprime une longue trace ConnectionAbortedError /
    ConnectionResetError dans la console a chaque fois."""

    daemon_threads = True
    allow_reuse_address = True

    def handle_error(self, request, client_address):
        ex = sys.exc_info()[1]
        if isinstance(ex, (ConnectionError, TimeoutError)):
            return
        super().handle_error(request, client_address)


def serial_thread(ser):
    fr = Framer()
    while True:
        try:
            data = ser.read(4096)
            if data:
                fr.feed(data)
        except Exception as ex:
            log_broadcast(f"[web] serie: {ex}")
            break


def main():
    ap = argparse.ArgumentParser(description="Interface web Upsilon ESP32-C3")
    ap.add_argument("--port", default="COM5")
    ap.add_argument("--web", type=int, default=8000)
    args = ap.parse_args()
    ser = serial.Serial(args.port, 115200, timeout=0.1)
    ser.setDTR(True); ser.setRTS(False)  # mode run (ne pas tenir la carte en reset)
    Handler.ser = ser
    # Passer l'ecran d'onboarding (choix de langue) si present, avant de
    # demarrer le lecteur serie (sinon conflit de lecture).
    for _ in range(3):
        ser.write(b"\r")
        time.sleep(0.6)
    threading.Thread(target=serial_thread, args=(ser,), daemon=True).start()
    print(f"Serie : {args.port} | Web : http://localhost:{args.web}")
    try:
        Server(("127.0.0.1", args.web), Handler).serve_forever()
    except KeyboardInterrupt:
        print("\n[web] arret.")
    finally:
        try:
            ser.close()
        except Exception:
            pass


if __name__ == "__main__":
    main()
