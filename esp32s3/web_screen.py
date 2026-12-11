#!/usr/bin/env python3
"""Web interface for Upsilon on ESP32-S3 (USB serial).

Connect the ESP32-S3 (use the board's "USB" connector, not "COM/UART"),
run the script, then open the page in a browser:

    python web_screen.py [--port COM3] [--web 8000]

It provides a live 320x240 view of the screen, keyboard control (physical
keyboard + on-screen buttons) and a serial console with leveled colors.

Protocol:
  ESP32 -> PC: plain-text console lines, plus binary frames
    STX(02) TYPE LEN16LE PAYLOAD ETX(03), escaped with ESC(1B)+xor20.
    'I' = info, 'P' = raw rect, 'R' = RLE rect, 'U' = uniform rect.
  PC -> ESP32: key bytes (see README_ESP32S3), 0x1A stream ON (idempotent),
    0x18 stream OFF, 0x19 resync, 0x1D verbose, 0x1E Poincare, 0x1C storage.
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
    raise SystemExit("pyserial is required: python -m pip install pyserial")

STX, ETX, ESC = 0x02, 0x03, 0x1B
W, H = 320, 240

sse_queues = []
sse_lock = threading.Lock()

# Every serial write (key events, commands) goes through a single lock.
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
    sse_broadcast({"t": "log", "line": line})


class Framer:
    """Decode the serial stream: plain-text lines and escaped binary frames."""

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
                        log_broadcast(self.text.decode("utf-8", "replace"))
                        self.text = bytearray()
                elif b == 9 or 32 <= b <= 126:
                    self.text.append(b)
                    if len(self.text) > 300:
                        log_broadcast(self.text.decode("utf-8", "replace"))
                        self.text = bytearray()
                # Other control bytes are ignored: binary is never sent as
                # plain text.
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
                    self.reset()  # Invalid frame length: resync.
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
                    self.reset()  # Checksum mismatch: corrupted packet, resync.
            elif self.state == "etx":
                if b == ETX:
                    self.dispatch()
                self.reset()

    def dispatch(self):
        try:
            if self.ftype == 0x49:  # 'I' info
                sse_broadcast({"t": "info", "msg": bytes(self.payload).decode("utf-8", "replace")})
            elif self.ftype == 0x55:  # 'U' uniform rect
                if len(self.payload) < 10:
                    return
                x, y, w, h, c = struct.unpack("<HHHHH", bytes(self.payload[:10]))
                if w <= 0 or h <= 0 or x + w > W or y + h > H:
                    return
                sse_broadcast({"t": "uni", "x": x, "y": y, "w": w, "h": h, "c": c})
            elif self.ftype in (0x50, 0x52):  # 'P' raw rect, 'R' RLE rect
                if len(self.payload) < 8:
                    return
                x, y, w, h = struct.unpack("<HHHH", bytes(self.payload[:8]))
                if w <= 0 or h <= 0 or x + w > W or y + h > H:
                    return
                if self.ftype == 0x50:
                    px = bytes(self.payload[8:8 + 2 * w * h])
                    if len(px) != 2 * w * h:
                        return
                else:
                    # RLE: [count u16 LE][hi][lo]...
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


PAGE = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Upsilon ESP32-S3</title>
<style>
:root{--bg:#14161a;--panel:#1e2126;--border:#2f333a;--text:#e8eaed;--muted:#8b949e;--err:#f85149;--warn:#d29922;--ok:#3fb950;--info:#58a6ff;--dbg:#6e7681}
body{font-family:system-ui,sans-serif;background:var(--bg);color:var(--text);margin:0;padding:16px}
h2{font-size:18px;font-weight:600;margin:0 0 14px}
#wrap{display:flex;gap:16px;flex-wrap:wrap;align-items:flex-start}
#screen{border:2px solid var(--border);background:#000;image-rendering:pixelated;width:640px;height:480px}
.panel{background:var(--panel);border:1px solid var(--border);border-radius:8px;padding:12px;min-width:280px;flex:1}
button{font-size:14px;margin:2px;padding:7px 12px;border-radius:6px;border:1px solid var(--border);background:#262b33;color:var(--text);cursor:pointer}
button:hover{background:#2e343e}
button:active{background:#3a4048}
#keys{display:grid;grid-template-columns:repeat(5,1fr);gap:2px;max-width:420px}
#log{background:#0b0d10;border:1px solid var(--border);border-radius:6px;color:var(--text);font-family:ui-monospace,Consolas,monospace;font-size:12px;height:220px;overflow-y:auto;padding:8px;white-space:pre-wrap}
#log .err{color:var(--err)}
#log .warn{color:var(--warn)}
#log .ok{color:var(--ok)}
#log .info{color:var(--info)}
#log .dbg{color:var(--dbg)}
#status{color:var(--muted);font-size:13px;font-weight:400;margin-left:8px}
small{color:var(--muted)}
h3{font-size:14px;margin:14px 0 6px}
</style></head><body>
<h2>Upsilon on ESP32-S3 <small id="status">connecting…</small></h2>
<div id="wrap">
<div><canvas id="screen" width="320" height="240"></canvas>
<div><small>Click on the page, then use your keyboard or the buttons below.</small></div></div>
<div class="panel">
<div>
<button id="bConnect">Connect screen</button>
<button id="bDisconnect">Disconnect</button>
<button id="bResync">Resync</button>
<button id="bRes">SD/HD</button>
<button id="bVerbose">Verbose</button>
</div>
<div id="keys" style="margin-top:8px"></div>
<div style="margin-top:8px">
<button data-k="info">Info</button><button data-k="demo">Demo</button>
<button data-k="poincare">Poincaré</button><button data-k="storage">Storage</button>
</div>
<h3>Console</h3><div id="log"></div>
</div></div>
<script>
const cv=document.getElementById('screen'),ctx=cv.getContext('2d');
const logBox=document.getElementById('log'),statusEl=document.getElementById('status');
let SW=320,SH=240,img=ctx.createImageData(SW,SH);
function clearImg(){for(let i=0;i<img.data.length;i+=4){img.data[i+3]=255;}ctx.putImageData(img,0,0);}
clearImg();
function setStatus(s){statusEl.textContent=s;}
function setSize(w,h){
  if(w===SW&&h===SH)return;
  SW=w;SH=h;cv.width=w;cv.height=h;img=ctx.createImageData(w,h);clearImg();
}
let needPaint=false;
function schedulePaint(){
  if(needPaint)return;needPaint=true;
  requestAnimationFrame(()=>{needPaint=false;ctx.putImageData(img,0,0);});
}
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
const LOG_LIMIT=400;
function classify(line){
  if(/fail|error|echec|echoue|erreur|corrupt|traceback|exception|malloc/i.test(line))return 'err';
  if(/warn|indisponible|insuffisant|non supporte|unsupported|attention/i.test(line))return 'warn';
  if(/\bOK\b|ok IP|connecte|\bstream\b|\bverbose\b|success/i.test(line))return 'ok';
  if(/^\[(rx|key)\s/.test(line))return 'dbg';
  if(/^\[(web|wifi|bt|usb)\]|^---/.test(line))return 'info';
  return '';
}
function addLog(line){
  const row=document.createElement('div');
  const lvl=classify(line);
  row.className=lvl?('ln '+lvl):'ln';
  row.textContent=line;
  logBox.appendChild(row);
  if(logBox.childElementCount>LOG_LIMIT)logBox.removeChild(logBox.firstChild);
  logBox.scrollTop=logBox.scrollHeight;
}
const es=new EventSource('/events');
es.onmessage=e=>{
  const m=JSON.parse(e.data);
  if(m.t==='info'){
    const r=/([0-9]+)x([0-9]+)/.exec(m.msg||'');
    if(r)setSize(parseInt(r[1],10),parseInt(r[2],10));
    setStatus(r?('screen live ('+r[1]+'x'+r[2]+')'):'screen live');
  }
  else if(m.t==='rect'){
    const raw=atob(m.px),px=new Uint16Array(m.w*m.h);
    for(let i=0;i<px.length;i++)px[i]=(raw.charCodeAt(2*i)<<8)|raw.charCodeAt(2*i+1);
    paintRect(m.x,m.y,m.w,m.h,px);
  }
  else if(m.t==='uni'){paintUni(m.x,m.y,m.w,m.h,m.c);}
  else if(m.t==='log'){addLog(m.line);}
};
async function send(b){await fetch('/key',{method:'POST',body:b});}
function sendStr(s){send(new TextEncoder().encode(s));}
document.getElementById('bConnect').onclick=()=>send(new Uint8Array([0x1A]));
document.getElementById('bDisconnect').onclick=()=>send(new Uint8Array([0x18]));
document.getElementById('bResync').onclick=()=>send(new Uint8Array([0x19]));
document.getElementById('bRes').onclick=()=>send(new Uint8Array([0x16]));
document.getElementById('bVerbose').onclick=()=>send(new Uint8Array([0x1D]));
document.querySelectorAll('[data-k]').forEach(b=>b.onclick=()=>{
  const k=b.dataset.k;
  if(k==='info')sendStr('info\n');else if(k==='demo')sendStr('demo\n');
  else if(k==='poincare')send(new Uint8Array([0x1E]));
  else if(k==='storage')send(new Uint8Array([0x1C]));
});
const btns=[['▲','\x1b[A'],['▼','\x1b[B'],['◀','\x1b[D'],['▶','\x1b[C'],['OK',' '],['EXE','\r'],['Home','h'],['Back','\x1b'],['+','+'],['-','-'],['×','*'],['÷','/'],['^','^'],['(','('],[')',')'],['.','.'],['0','0'],['1','1'],['2','2'],['3','3'],['4','4'],['5','5'],['6','6'],['7','7'],['8','8'],['9','9']];
const keys=document.getElementById('keys');
btns.forEach(([label,code])=>{const b=document.createElement('button');b.textContent=label;b.onclick=()=>sendStr(code);keys.appendChild(b);});
document.addEventListener('keydown',e=>{
  if(e.key==='Tab'){e.preventDefault();sendStr('\t');return;}
  if(e.key==='Enter'){sendStr('\r');return;}
  if(e.key==='Backspace'){e.preventDefault();send(new Uint8Array([127]));return;}
  if(e.key==='Escape'){send(new Uint8Array([0x1b]));return;}
  if(e.key==='ArrowUp'){sendStr('\x1b[A');return;}
  if(e.key==='ArrowDown'){sendStr('\x1b[B');return;}
  if(e.key==='ArrowLeft'){sendStr('\x1b[D');return;}
  if(e.key==='ArrowRight'){sendStr('\x1b[C');return;}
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
                    # 0x06 marks a command line (not injected as key events).
                    with serial_lock:
                        Handler.ser.write(b"\x06" + data + b"\n")
                self.send_response(204)
                self.end_headers()
            except Exception as ex:
                self.send_error(500, str(ex))
        else:
            self.send_error(404)


class Server(ThreadingHTTPServer):
    """ThreadingHTTPServer that tolerates abrupt browser disconnections.

    Browsers open speculative preconnect connections and close them right
    away, and close the SSE connection when the page is left. Without this
    guard, socketserver prints a long ConnectionAbortedError /
    ConnectionResetError traceback each time.
    """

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
            log_broadcast(f"[web] serial: {ex}")
            break


def main():
    ap = argparse.ArgumentParser(description="Upsilon ESP32-S3 web interface")
    ap.add_argument("--port", default="COM5")
    ap.add_argument("--web", type=int, default=8000)
    args = ap.parse_args()
    ser = serial.Serial(args.port, 115200, timeout=0.1)
    ser.setDTR(True); ser.setRTS(False)  # Run mode: do not hold the board in reset.
    Handler.ser = ser
    # Skip the onboarding screen (language choice) if present, before the
    # serial reader thread starts: a single reader owns the port.
    for _ in range(3):
        ser.write(b"\r")
        time.sleep(0.6)
    threading.Thread(target=serial_thread, args=(ser,), daemon=True).start()
    print(f"Serial: {args.port} | Web: http://localhost:{args.web}")
    try:
        Server(("127.0.0.1", args.web), Handler).serve_forever()
    except KeyboardInterrupt:
        print("\n[web] stopped.")
    finally:
        try:
            ser.close()
        except Exception:
            pass


if __name__ == "__main__":
    main()
