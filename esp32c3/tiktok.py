#!/usr/bin/env python3
"""TikTok pour Upsilon sur ESP32-C3 (pont PC).

Le PC fait tout le travail lourd : il telecharge les videos TikTok (yt-dlp),
les decode (ffmpeg via imageio-ffmpeg), compose l'habillage TikTok (like,
commentaire, partage, pseudo, legende) puis envoie les images RGB565 a la
calculatrice par le port serie. La carte se contente d'afficher et de remonter
les commandes (swipe haut/bas, like).

Utilisation :
    python tiktok.py --port COM5 --url https://www.tiktok.com/@user/video/123
    python tiktok.py --port COM5 --user @somebody
    python tiktok.py --port COM5 --demo            # video animee locale (sans reseau)

Prerequis : pip install pyserial yt-dlp imageio-ffmpeg pillow

Sur la calculatrice, ouvrir l'app "TikTok" (icone en fin de menu). Le PC doit
tourner en meme temps. Fleches haut/bas = video suivante/precedente, OK = j'aime.
"""
import argparse
import collections
import glob
import json
import math
import os
import queue
import random
import re
import struct
import subprocess
import sys
import tempfile
import threading
import time

try:  # eviter les crashs d'encodage cp1252 sur les titres avec emoji
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.stderr.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

try:
    import serial
except ImportError:
    raise SystemExit("pyserial requis : python -m pip install pyserial")
try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    raise SystemExit("pillow requis : python -m pip install pillow")

W, H = 320, 222          # zone video (sous la barre de titre, hauteur 18)
Y0 = 18
FRAME_MARKER_565 = 0x13   # RGB565 big-endian (2 octets/pixel)
FRAME_MARKER_332 = 0x14   # RGB332 (1 octet/pixel, ~2x plus rapide)
FRAME_ACK = 0x11

FONT = ImageFont.load_default()


# --------------------------------------------------------------------------
# Habillage TikTok
# --------------------------------------------------------------------------
def _heart(d, cx, cy, s, fill):
    r = s / 2.0
    d.ellipse([cx - r, cy - r, cx, cy + r * 0.2], fill=fill)
    d.ellipse([cx, cy - r, cx + r, cy + r * 0.2], fill=fill)
    d.polygon([(cx - r, cy), (cx + r, cy), (cx, cy + r * 1.25)], fill=fill)


def _comment(d, cx, cy, s, fill):
    d.rounded_rectangle([cx - s, cy - s * 0.8, cx + s, cy + s * 0.5], radius=3, fill=fill)
    d.polygon([(cx - s * 0.3, cy + s * 0.5), (cx + s * 0.1, cy + s * 0.5),
               (cx - s * 0.25, cy + s * 1.0)], fill=fill)


def _share(d, cx, cy, s, fill):
    d.polygon([(cx - s, cy), (cx + s * 0.2, cy - s), (cx + s * 0.2, cy - s * 0.4),
               (cx + s, cy - s * 0.4), (cx + s, cy + s * 0.4),
               (cx + s * 0.2, cy + s * 0.4), (cx + s * 0.2, cy + s),
               (cx - s, cy)], fill=fill)


def overlay(img, state):
    """Ajoute l'habillage TikTok sur une image RGB (320x222). Renvoie img."""
    d = ImageDraw.Draw(img)
    liked = state.get("liked", False)
    user = state.get("user", "@tiktok")
    caption = state.get("caption", "")
    likes = state.get("likes", 0) + (1 if liked else 0)
    comments = state.get("comments", 0)
    shares = state.get("shares", 0)

    # Bandeau haut
    d.rectangle([0, 0, W, 16], fill=(0, 0, 0))
    d.text((W / 2 - 40, 3), "Abonnements   Pour toi", font=FONT, fill=(200, 200, 200))
    # Raison de la recommandation (algorithme)
    reason = state.get("reason")
    if reason:
        d.rectangle([0, 16, W, 28], fill=(0, 0, 0))
        d.text((6, 18), reason, font=FONT, fill=(150, 200, 255))

    # Colonne droite (like / commentaire / partage / disque)
    x = W - 26
    y = H - 118
    _heart(d, x, y, 13, (254, 44, 85) if liked else (255, 255, 255))
    d.text((x - 8, y + 12), _fmt(likes), font=FONT, fill=(255, 255, 255))
    y += 42
    _comment(d, x, y, 12, (255, 255, 255))
    d.text((x - 6, y + 12), _fmt(comments), font=FONT, fill=(255, 255, 255))
    y += 42
    _share(d, x, y, 12, (255, 255, 255))
    d.text((x - 6, y + 12), _fmt(shares), font=FONT, fill=(255, 255, 255))
    y += 40
    d.ellipse([x - 12, y - 12, x + 12, y + 12], fill=(40, 40, 40), outline=(90, 90, 90))
    d.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(230, 230, 230))

    # Bas : pseudo + legende + musique
    d.rectangle([0, H - 54, W, H], fill=(0, 0, 0))
    d.text((6, H - 50), user, font=FONT, fill=(255, 255, 255))
    cap = caption[:52]
    d.text((6, H - 36), cap, font=FONT, fill=(230, 230, 230))
    d.text((6, H - 20), "\u266a son original - TikTok", font=FONT, fill=(200, 200, 200))
    # Barre de progression animee
    p = int((state.get("t", 0) * 60) % (W - 12))
    d.rectangle([6, H - 5, 6 + p, H - 3], fill=(254, 44, 85))
    return img


def _fmt(n):
    n = int(n)
    if n >= 1_000_000:
        return f"{n/1_000_000:.1f}M"
    if n >= 1_000:
        return f"{n/1_000:.1f}k"
    return str(n)


# --------------------------------------------------------------------------
# Sources de frames
# --------------------------------------------------------------------------
def ffmpeg_exe():
    try:
        import imageio_ffmpeg
        return imageio_ffmpeg.get_ffmpeg_exe()
    except Exception:
        return "ffmpeg"


def download(url, directory):
    import glob
    import yt_dlp
    for f in glob.glob(os.path.join(directory, "video.*")):
        try:
            os.remove(f)
        except OSError:
            pass
    opts = {
        "outtmpl": os.path.join(directory, "video.%(ext)s"),
        "format": "mp4/bestvideo*+bestaudio/best",
        "merge_output_format": "mp4",
        "quiet": True,
        "no_warnings": True,
        "noplaylist": True,
        **_impersonate_opt(),
        **cookies_opt(),
    }
    with yt_dlp.YoutubeDL(opts) as ydl:
        info = ydl.extract_info(url, download=True)
    cands = glob.glob(os.path.join(directory, "video.*"))
    path = cands[0] if cands else None
    return info, path


def list_user(url, limit=10):
    """Recupere les URLs des dernieres videos d'un utilisateur (sans telecharger)."""
    import yt_dlp
    opts = {"quiet": True, "no_warnings": True, "extract_flat": True,
            "playlistend": limit}
    with yt_dlp.YoutubeDL(opts) as ydl:
        info = ydl.extract_info(url, download=False)
    urls = []
    for e in (info.get("entries") or [info]):
        u = e.get("url") or e.get("webpage_url")
        if u:
            urls.append(u)
    return urls


def pass_onboarding(ser, tries=8):
    """Passe l'ecran d'onboarding (choix de langue) si present.

    Detecte via la commande 'app' : pendant l'onboarding l'app active a l'id 0
    (nom vide) ; apres, c'est une vraie app (ex. Calculation). N'envoie des EXE
    que si necessaire (sinon on togglerait 'j'aime' sur l'app TikTok)."""
    def query():
        while ser.in_waiting:
            ser.read(ser.in_waiting)
        ser.write(bytes([0x06]) + b"app\n")
        t0 = time.time(); out = b""
        while time.time() - t0 < 0.6:
            n = ser.in_waiting
            if n:
                out += ser.read(n)
            time.sleep(0.03)
        return out.decode("utf-8", "replace")
    for _ in range(tries):
        resp = query()
        if "[app]" in resp and "id=0 " not in resp:
            return True
        ser.write(b"\r")
        time.sleep(0.6)
    return False


def extract_tags(text):
    return re.findall(r"#(\w+)", text or "")


def _impersonate_opt():
    """yt-dlp : imite un navigateur (via curl_cffi) pour eviter les blocages TikTok."""
    try:
        from yt_dlp.networking.impersonate import ImpersonateTarget
        return {"impersonate": ImpersonateTarget.from_str("chrome")}
    except Exception:
        return {}


# --- Connexion au compte TikTok (cookies pour yt-dlp) ---
_COOKIEFILE = None
_COOKIES_BROWSER = None
_COOKIE_ENTRIES = []  # [(domain, path, secure, expires, name, value)]


def _write_cookies_netscape(entries):
    """entries : liste de (domain, path, secure(bool), expires(int), name, value)."""
    path = os.path.join(tempfile.gettempdir(), "tiktok_cookies.txt")
    with open(path, "w", encoding="utf-8") as f:
        f.write("# Netscape HTTP Cookie File\n")
        for dom, cpath, secure, expires, name, value in entries:
            include_sub = "TRUE" if dom.startswith(".") else "FALSE"
            f.write("%s\t%s\t%s\t%s\t%d\t%s\t%s\n" %
                    (dom, include_sub, cpath or "/", "TRUE" if secure else "FALSE",
                     expires, name, value))
    return path


def _cookies_from_header(header):
    entries = []
    for part in re.split(r"[;\n\r]", header):
        part = part.strip()
        if "=" in part:
            n, v = part.split("=", 1)
            n, v = n.strip(), v.strip()
            if n and n.lower() != "cookie":
                entries.append((".tiktok.com", "/", True, 0, n, v))
    return entries


def _cookies_from_json(data):
    """Accepte un export JSON de cookies (Cookie-Editor / Firefox 'raw' / Playwright)."""
    entries = []
    for c in data:
        name = c.get("Name raw") or c.get("name")
        value = c.get("Content raw")
        if value is None:
            value = c.get("value")
        if not name or value is None:
            continue
        host = c.get("Host raw") or c.get("domain") or ".tiktok.com"
        if "://" in host:
            host = host.split("://", 1)[1]
        dom = host.rstrip("/") or ".tiktok.com"
        cpath = c.get("Path raw") or c.get("path") or "/"
        secure = str(c.get("Send for raw", c.get("secure", "true"))).lower() == "true"
        expires = c.get("Expires raw", c.get("expirationDate", 0))
        try:
            expires = int(float(expires))
        except (TypeError, ValueError):
            expires = 0
        entries.append((dom, cpath, secure, expires, name, str(value)))
    return entries


def set_cookies(header=None, browser=None, json_text=None, path=None):
    """Definit les cookies TikTok utilises par yt-dlp.

    - header   : header Cookie complet ('sessionid=...; ttwid=...').
    - json_text: contenu JSON d'un export de cookies.
    - path     : chemin d'un fichier (cookies.txt ou export JSON).
    - browser  : 'chrome'/'edge'/'firefox' pour lire les cookies du navigateur.
    Sans argument : deconnecte."""
    global _COOKIEFILE, _COOKIES_BROWSER, _COOKIE_ENTRIES
    _COOKIEFILE = None
    _COOKIES_BROWSER = None
    _COOKIE_ENTRIES = []
    if browser:
        _COOKIES_BROWSER = browser.strip().lower()
        return True
    if path:
        try:
            json_text = open(path, encoding="utf-8").read()
        except OSError:
            return False
    if json_text is not None:
        try:
            data = json.loads(json_text)
        except ValueError:
            return False
        if isinstance(data, dict):
            data = data.get("cookies", [])
        entries = _cookies_from_json(data)
    else:
        entries = _cookies_from_header((header or "").strip())
    if not entries:
        return False
    _COOKIE_ENTRIES = entries
    _COOKIEFILE = _write_cookies_netscape(entries)
    return True


_UA = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
       "(KHTML, like Gecko) Chrome/124 Safari/537.36")


def _cookie_dict():
    return {n: v for (_, _, _, _, n, v) in _COOKIE_ENTRIES}


def _http_get_json(url):
    """GET JSON avec les cookies + impersonation navigateur (contre les 403)."""
    hdr = {"User-Agent": _UA, "Referer": "https://www.tiktok.com/",
           "Accept": "application/json, text/plain, */*"}
    try:
        from curl_cffi import requests as creq
        r = creq.get(url, headers=hdr, cookies=_cookie_dict(),
                     impersonate="chrome", timeout=20)
        return json.loads(r.text)
    except Exception:
        import urllib.request
        h = dict(hdr)
        h["Cookie"] = "; ".join("%s=%s" % (k, v) for k, v in _cookie_dict().items())
        return json.loads(urllib.request.urlopen(
            urllib.request.Request(url, headers=h), timeout=20).read().decode("utf-8", "replace"))


def fetch_account():
    """Infos du compte connecte : {'username','secUid','userId'} ou None."""
    if not _COOKIE_ENTRIES:
        return None
    try:
        data = _http_get_json(
            "https://www.tiktok.com/passport/web/account/info/?aid=1459&app_name=tiktok_web")
        d = data.get("data", {})
        if not d.get("username"):
            return None
        return {"username": d.get("username"), "secUid": d.get("sec_user_id"),
                "userId": d.get("user_id_str")}
    except Exception:
        return None


def fetch_username():
    acc = fetch_account()
    return acc["username"] if acc else None


def fetch_liked(secUid, count=30, max_pages=2):
    """Videos aimees de l'utilisateur (API web favorite/item_list). Necessite cookies."""
    import urllib.parse
    items = []
    cursor = "0"
    for _ in range(max_pages):
        params = {
            "aid": "1988", "app_language": "en", "app_name": "tiktok_web",
            "browser_language": "en-US", "browser_name": "Mozilla",
            "browser_online": "true", "browser_platform": "Win32",
            "channel": "tiktok_web", "cookie_enabled": "true", "count": str(count),
            "cursor": cursor, "device_platform": "web_pc", "focus_state": "true",
            "from_page": "favorite", "history_len": "1", "is_fullscreen": "false",
            "is_page_visible": "true", "language": "en", "os": "windows",
            "priority_region": "", "referer": "", "region": "US",
            "screen_height": "1080", "screen_width": "1920", "secUid": secUid,
            "tz_name": "UTC", "webcast_language": "en",
        }
        url = "https://www.tiktok.com/api/favorite/item_list/?" + urllib.parse.urlencode(params)
        try:
            data = _http_get_json(url)
        except Exception as e:
            print("[tk] liked:", e)
            break
        lst = data.get("itemList") or []
        for it in lst:
            au = it.get("author", {})
            stats = it.get("stats", {})
            tags = [t.get("hashtagName") for t in (it.get("textExtra") or [])
                    if t.get("hashtagName")]
            items.append({
                "id": str(it.get("id")),
                "url": "https://www.tiktok.com/@%s/video/%s" % (au.get("uniqueId"), it.get("id")),
                "author": "@" + (au.get("uniqueId") or "tiktok"),
                "title": it.get("desc") or "",
                "tags": tags,
                "likes": stats.get("diggCount") or 0,
                "comments": stats.get("commentCount") or 0,
                "shares": stats.get("shareCount") or 0,
            })
        if not data.get("hasMore"):
            break
        cursor = str(data.get("cursor") or "")
        if not cursor or not lst:
            break
    return items


def is_logged_in():
    return _COOKIEFILE is not None or _COOKIES_BROWSER is not None


def cookies_opt():
    if _COOKIEFILE:
        return {"cookiefile": _COOKIEFILE}
    if _COOKIES_BROWSER:
        return {"cookiesfrombrowser": (_COOKIES_BROWSER, None, None, None)}
    return {}


def list_entries(url, limit=15):
    """Liste les entrees (videos) d'une page TikTok (user, ...) sans telecharger."""
    import yt_dlp
    opts = {"quiet": True, "no_warnings": True, "extract_flat": True,
            "playlistend": limit, **_impersonate_opt(), **cookies_opt()}
    with yt_dlp.YoutubeDL(opts) as ydl:
        info = ydl.extract_info(url, download=False)
    out = []
    for e in (info.get("entries") or [info]):
        u = e.get("url") or e.get("webpage_url")
        if not u:
            continue
        title = e.get("title") or e.get("description") or ""
        out.append({
            "id": str(e.get("id") or u),
            "url": u,
            "author": "@" + (e.get("uploader") or e.get("creator") or "tiktok"),
            "title": title,
            "tags": extract_tags(title),
            "likes": e.get("like_count") or 0,
            "comments": e.get("comment_count") or 0,
            "shares": e.get("repost_count") or 0,
        })
    return out


def demo_catalog(n=40, seed=1):
    """Catalogue synthetique (auteurs/hashtags varies) pour tester l'algo hors ligne."""
    rng = random.Random(seed)
    authors = [f"@creator{i}" for i in range(1, 9)]
    tags = ["dance", "cuisine", "football", "chats", "musique", "voyage",
            "gaming", "mode", "science", "humour", "art", "sport", "cuisine"]
    items = []
    for i in range(n):
        a = rng.choice(authors)
        t = rng.sample(tags, rng.choice([1, 1, 2, 2, 3]))
        items.append({
            "id": f"demo{i}", "demo": True, "author": a, "tags": t,
            "title": f"clip {i} " + " ".join("#" + x for x in t),
            "likes": rng.randint(100, 900000),
            "comments": rng.randint(10, 50000),
            "shares": rng.randint(0, 20000),
        })
    return items


def is_pool_token(s):
    """Vrai si le jeton designe un flux/catalogue (pas une URL unique)."""
    return s.startswith(("demo", "dir:", "file:", "@", "#")) or s in ("liked", "meslikes")


def build_catalog(sources, demo_n=40):
    """Construit le catalogue depuis des sources : demo, dir:<chemin>,
    file:<json>, @utilisateur, #hashtag, ou URL directe."""
    items = []
    for s in sources:
        s = (s or "").strip()
        if not s:
            continue
        if s in ("demo", "#demo"):
            items += demo_catalog(demo_n)
        elif s in ("liked", "@me", "@moi", "meslikes"):
            acc = fetch_account()
            if acc and acc.get("secUid"):
                got = fetch_liked(acc["secUid"])
                print("[tk] liked : %d videos aimees de @%s" % (len(got), acc["username"]))
                items += got
            else:
                print("[tk] source 'liked' : connecte-toi d'abord (cookies)")
        elif s.startswith("dir:"):
            for f in glob.glob(os.path.join(s[4:], "*")):
                if f.lower().endswith((".mp4", ".mov", ".webm", ".mkv", ".avi")):
                    base = os.path.basename(f)
                    tags = extract_tags(base) or [w for w in re.split(r"[^A-Za-z0-9]+", base) if w][:3]
                    items.append({"id": f, "path": f, "author": "@local",
                                  "tags": tags, "title": base, "likes": 0})
        elif s.startswith("file:"):
            try:
                with open(s[5:], encoding="utf-8") as fh:
                    data = json.load(fh)
                for d in data:
                    d.setdefault("id", d.get("url") or d.get("path"))
                    d.setdefault("author", "@tiktok")
                    d.setdefault("tags", extract_tags(d.get("title", "")))
                    items.append(d)
            except Exception as e:
                print(f"[tk] catalogue {s}: {e}")
        elif s.startswith("@"):
            items += list_entries(f"https://www.tiktok.com/{s}", 15)
        elif s.startswith("#"):
            items += list_entries(f"https://www.tiktok.com/tag/{s[1:]}", 15)
        elif s.startswith("http"):
            items.append({"id": s, "url": s, "author": "@tiktok", "tags": [],
                          "title": ""})
    if not items:
        items = demo_catalog(demo_n)
    seen, out = set(), []
    for it in items:
        if it["id"] in seen:
            continue
        seen.add(it["id"])
        out.append(it)
    return out


class Recommender:
    """Algorithme 'Pour toi' simple : nouveaute + affinite auteur/hashtag +
    popularite + exploration aleatoire. Apprend des like/dislike/visionnage."""

    def __init__(self, catalog, seed=None):
        self.catalog = catalog
        self.rng = random.Random(seed)
        self.seen = collections.defaultdict(int)
        self.author = collections.defaultdict(float)
        self.tag = collections.defaultdict(float)
        self.liked = set()
        self.disliked = set()
        self.history = []

    def _score(self, it):
        s = 1.0 / (1 + self.seen[it["id"]])                 # nouveaute
        s += 0.8 * self.author[it.get("author", "?")]       # affinite auteur
        s += 0.5 * sum(self.tag[t] for t in it.get("tags", []))  # affinite hashtag
        s += 0.3 * math.log1p(it.get("likes", 0)) / 12      # popularite
        s += self.rng.uniform(0, 1.2)                       # exploration / aleatoire
        if it["id"] in self.disliked:
            s -= 6
        return s

    def next(self):
        if not self.catalog:
            return None
        scored = sorted(self.catalog, key=self._score, reverse=True)
        k = max(3, len(scored) // 3)
        it = self.rng.choice(scored[:k])  # tirage pondere parmi les mieux notes
        self.seen[it["id"]] += 1
        self.history.append(it["id"])
        return it

    def reason(self, it):
        tags = it.get("tags", [])
        best = max(tags, key=lambda t: self.tag[t], default=None)
        if best and self.tag[best] > 0:
            return f"Parce que tu aimes #{best}"
        if self.author.get(it.get("author", "?"), 0) > 0:
            return f"Populaire chez {it['author']}"
        if self.seen[it["id"]] > 1:
            return "Deja vu"
        return "Pour toi"

    def reward(self, it, kind, watched=0.0):
        if it is None:
            return
        if kind == "like":
            self.liked.add(it["id"])
            self.author[it.get("author", "?")] += 1.5
            for t in it.get("tags", []):
                self.tag[t] += 1.0
        elif kind == "dislike":
            self.disliked.add(it["id"])
            self.author[it.get("author", "?")] -= 1.0
            for t in it.get("tags", []):
                self.tag[t] -= 0.7
        elif kind == "watch":
            if watched > 0.8:
                self.author[it.get("author", "?")] += 0.4
                for t in it.get("tags", []):
                    self.tag[t] += 0.3
            elif watched < 0.2:
                self.author[it.get("author", "?")] -= 0.2
                for t in it.get("tags", []):
                    self.tag[t] -= 0.15
        # decroissance douce : evite la sur-specialisation, reste adaptable
        for k in list(self.author):
            self.author[k] *= 0.985
        for k in list(self.tag):
            self.tag[k] *= 0.985


def meta_of(it):
    return {"user": it.get("author", "@tiktok"), "caption": it.get("title", ""),
            "likes": it.get("likes", 0), "comments": it.get("comments", 0),
            "shares": it.get("shares", 0)}


def demo_item_frames(item, max_seconds=20):
    """Clip synthetique deterministe (par id) : rend visible le choix de l'algo."""
    rng = random.Random(hash(item["id"]) & 0xFFFF)
    base = (rng.randint(40, 200), rng.randint(40, 200), rng.randint(40, 200))
    shapes = [(rng.random(), rng.random(), rng.randint(10, 40)) for _ in range(7)]
    total = int(max_seconds * 20)
    for t in range(total):
        img = Image.new("RGB", (W, H), base)
        d = ImageDraw.Draw(img)
        for k, (fx, fy, r) in enumerate(shapes):
            cx = int(W * fx + 50 * math.sin((t + k * 7) * 0.08))
            cy = int(H * fy + 40 * math.cos((t + k * 5) * 0.10))
            col = (int(128 + 127 * math.sin(k + t * 0.05)),
                   int(128 + 127 * math.sin(k + 2 + t * 0.05)),
                   int(128 + 127 * math.sin(k + 4 + t * 0.05)))
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=col)
        d.text((10, 10), item["id"], font=FONT, fill=(255, 255, 255))
        d.text((10, H - 70), " ".join("#" + x for x in item.get("tags", [])),
               font=FONT, fill=(255, 255, 255))
        yield img


def item_source(item):
    """Renvoie (generateur d'images, metadonnees) pour un element du catalogue."""
    if item.get("demo"):
        return demo_item_frames(item), meta_of(item)
    if item.get("path"):
        return video_frames(item["path"], max_seconds=20), meta_of(item)
    if item.get("url"):
        info, path = download(item["url"], tempfile.mkdtemp(prefix="tk_"))
        if not path:
            raise RuntimeError("telechargement echoue")
        item["author"] = "@" + (info.get("uploader") or item.get("author", "tiktok")).lstrip("@")
        item["title"] = (info.get("title") or item.get("title") or "")[:60]
        item["likes"] = info.get("like_count") or item.get("likes", 0)
        item["comments"] = info.get("comment_count") or 0
        item["shares"] = info.get("repost_count") or 0
        item["tags"] = item.get("tags") or extract_tags(item["title"])
        return video_frames(path, max_seconds=20), meta_of(item)
    return demo_frames(), meta_of(item)


def video_frames(path, target_h=H, target_fps=20, max_seconds=30):
    """Genere des images PIL RGB (letterbox vertical) depuis une video."""
    ff = ffmpeg_exe()
    # Sonde les dimensions
    probe = subprocess.run(
        [ff, "-i", path], capture_output=True, text=True)
    m = re.search(r"(\d{2,5})x(\d{2,5})", probe.stderr)
    vw, vh = (int(m.group(1)), int(m.group(2))) if m else (720, 1280)
    sc = f"scale=-2:{target_h}"
    cmd = [ff, "-loglevel", "quiet", "-i", path, "-t", str(max_seconds),
           "-r", str(target_fps), "-vf", sc, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    fw = int(round(target_h * vw / vh / 2) * 2)
    fsize = fw * target_h * 3
    while True:
        buf = proc.stdout.read(fsize)
        if not buf or len(buf) < fsize:
            break
        im = Image.frombytes("RGB", (fw, target_h), buf)
        canvas = Image.new("RGB", (W, H), (0, 0, 0))
        canvas.paste(im, ((W - fw) // 2, 0))
        yield canvas
    proc.stdout.close()
    proc.wait()


def demo_frames():
    """Video animee locale (sans reseau) pour tester la chaine complete."""
    t = 0
    while True:
        img = Image.new("RGB", (W, H))
        d = ImageDraw.Draw(img)
        for yy in range(0, H, 4):
            r = int(128 + 100 * math.sin((yy + t * 3) * 0.05))
            g = int(128 + 100 * math.sin((yy + t * 3) * 0.05 + 2))
            b = int(128 + 100 * math.sin((yy + t * 3) * 0.05 + 4))
            d.rectangle([0, yy, W, yy + 4], fill=(r, g, b))
        cx = int(W / 2 + 90 * math.sin(t * 0.08))
        cy = int(H / 2 + 60 * math.cos(t * 0.11))
        d.ellipse([cx - 30, cy - 30, cx + 30, cy + 30], fill=(255, 255, 255))
        d.text((8, 8), f"DEMO t={t}", font=FONT, fill=(0, 0, 0))
        yield img
        t += 1


# --------------------------------------------------------------------------
# Transport serie
# --------------------------------------------------------------------------
class Device:
    def __init__(self, port):
        self.ser = serial.Serial(port, 115200, timeout=0.02)
        self.ser.setDTR(True); self.ser.setRTS(False)  # mode run
        pass_onboarding(self.ser)  # avant de demarrer le lecteur (pas de conflit)
        self.cmds = queue.Queue()
        self.ack = threading.Event()
        self.active = False
        self.lock = threading.Lock()
        self._buf = b""
        self._stop = False
        threading.Thread(target=self._reader, daemon=True).start()

    def _reader(self):
        while not self._stop:
            try:
                data = self.ser.read(4096)
            except Exception:
                break
            for b in data:
                if b == FRAME_ACK:
                    self.ack.set()
                else:
                    self._buf += bytes([b])
                    if b in (10, 13):
                        line = self._buf.decode("utf-8", "replace").strip()
                        self._buf = b""
                        if line.startswith("[tk] "):
                            self._on_cmd(line[5:])

    def _on_cmd(self, cmd):
        if cmd == "start":
            self.active = True
            print("[tk] carte: app ouverte -> flux")
        elif cmd == "stop":
            self.active = False
            print("[tk] carte: app quittee -> arret")
        else:
            self.cmds.put(cmd)

    def cmd(self, line):
        self.ser.write(bytes([0x06]) + line.encode() + b"\n")

    def open_app(self, index):
        self.cmd(f"open {index}")
        time.sleep(1.5)

    def probe(self):
        self.cmd("tk")

    def send_frame(self, payload, marker=FRAME_MARKER_565, x=0, y=Y0, w=W, h=H,
                   timeout=2.0):
        hdr = bytes([marker]) + struct.pack("<HHHH", x, y, w, h)
        with self.lock:
            self.ack.clear()
            self.ser.write(hdr + payload)
            return self.ack.wait(timeout)

    def close(self):
        self._stop = True
        try:
            self.ser.close()
        except Exception:
            pass


def rgb565_be(img):
    """Convertit une image PIL RGB 320x222 en octets RGB565 big-endian."""
    raw = img.tobytes()
    out = bytearray(len(raw) // 3 * 2)
    j = 0
    for i in range(0, len(raw), 3):
        r = raw[i] >> 3
        g = raw[i + 1] >> 2
        b = raw[i + 2] >> 3
        v = (r << 11) | (g << 5) | b
        out[j] = (v >> 8) & 0xFF
        out[j + 1] = v & 0xFF
        j += 2
    return bytes(out)


def rgb332_bytes(img):
    """Convertit une image PIL RGB en octets RGB332 (1 octet/pixel)."""
    raw = img.tobytes()
    out = bytearray(len(raw) // 3)
    j = 0
    for i in range(0, len(raw), 3):
        out[j] = (raw[i] & 0xE0) | ((raw[i + 1] >> 3) & 0x1C) | (raw[i + 2] >> 6)
        j += 1
    return bytes(out)


# --------------------------------------------------------------------------
# Boucle principale
# --------------------------------------------------------------------------
def _sources_from_args(args):
    src = []
    src += list(args.url)
    for u in args.user:
        src.append(u if (u.startswith("@") or u.startswith("http")) else "@" + u)
    for t in args.tag:
        src.append(t if t.startswith("#") else "#" + t)
    for d in args.dir:
        src.append("dir:" + d)
    for c in args.catalog:
        src.append("file:" + c)
    for s in getattr(args, "sources", []) or []:
        src.append(s)
    if getattr(args, "liked", False):
        src.append("liked")
    if args.demo:
        src.append("demo")
    return src


def dry_run(catalog, seed=None, n=25):
    """Simule le flux 'Pour toi' sans la carte, pour verifier l'algorithme."""
    rec = Recommender(catalog, seed=seed)
    print(f"[tk] DRY-RUN sur {len(catalog)} videos")
    for i in range(n):
        it = rec.next()
        print(f"{i:3d}  {it['id']:<10} {it.get('author','?'):<12} "
              f"{' '.join('#'+t for t in it.get('tags', [])):<30} | {rec.reason(it)}")
        if rec.rng.random() < 0.4:
            rec.reward(it, "like")
        else:
            rec.reward(it, "watch", watched=rec.rng.random())
    top = sorted(rec.tag.items(), key=lambda x: -x[1])[:5]
    print("[tk] hashtags preferes :", ", ".join(f"#{k}({v:.1f})" for k, v in top))
    ta = sorted(rec.author.items(), key=lambda x: -x[1])[:5]
    print("[tk] auteurs preferes  :", ", ".join(f"{k}({v:.1f})" for k, v in ta))


def feed_iter(rec, items):
    """Genere (item, frames, meta, raison) en boucle (algo ou playlist)."""
    idx = 0
    while True:
        if rec is not None:
            item = rec.next()
        else:
            item = items[idx % len(items)]
            idx += 1
        try:
            gen, meta = item_source(item)
        except Exception as e:
            print(f"[tk] erreur source {item.get('id')}: {e}")
            continue
        reason = rec.reason(item) if rec else "Playlist"
        yield item, gen, meta, reason


def main():
    ap = argparse.ArgumentParser(description="TikTok -> Upsilon ESP32-C3")
    ap.add_argument("--port", default="COM5")
    ap.add_argument("--url", action="append", default=[], help="URL video (repetable)")
    ap.add_argument("--user", action="append", default=[], help="@utilisateur (repetable)")
    ap.add_argument("--tag", action="append", default=[], help="#hashtag (repetable)")
    ap.add_argument("--dir", action="append", default=[], help="dossier de videos locales")
    ap.add_argument("--catalog", action="append", default=[], help="fichier JSON de videos")
    ap.add_argument("--sources", action="append", default=[],
                    help="jetons de source : liked, @user, dir:..., URL (repetable)")
    ap.add_argument("--liked", action="store_true",
                    help="flux de TES videos aimees (necessite --cookies)")
    ap.add_argument("--demo", action="store_true", help="catalogue synthetique (sans reseau)")
    ap.add_argument("--algo", action="store_true", help="force le flux 'Pour toi'")
    ap.add_argument("--pool", type=int, default=40, help="taille du catalogue demo")
    ap.add_argument("--seed", type=int, default=None, help="graine aleatoire")
    ap.add_argument("--fps", type=float, default=0, help="images/s max (0 = max)")
    ap.add_argument("--rgb565", action="store_true",
                    help="qualite max (2 octets/pixel, ~3 img/s) au lieu de RGB332 (~5)")
    ap.add_argument("--open-app", type=int, default=13, help="index app TikTok (-1 = non)")
    ap.add_argument("--dry-run", action="store_true", help="simule l'algo sans la carte")
    ap.add_argument("--cookies", default=None,
                    help="export cookies TikTok (JSON/cookies.txt) : source 'liked' + acces authentifie")
    args = ap.parse_args()

    if args.cookies:
        if set_cookies(path=args.cookies):
            print(f"Compte TikTok connecte : @{fetch_username() or '?'}")
        else:
            print(f"Cookies illisibles : {args.cookies}")

    encoder = rgb565_be if args.rgb565 else rgb332_bytes
    marker = FRAME_MARKER_565 if args.rgb565 else FRAME_MARKER_332
    src = _sources_from_args(args)
    pool = [s for s in src if is_pool_token(s)]
    algo = args.algo or bool(pool) or not src

    if algo:
        default = ["liked"] if is_logged_in() else ["@tiktok"]
        catalog = build_catalog(src or default, args.pool)
        rec = Recommender(catalog, seed=args.seed)
        print(f"[tk] algorithme 'Pour toi' : {len(catalog)} videos")
        if args.dry_run:
            dry_run(catalog, args.seed)
            return
        items = None
    else:
        rec = None
        items = [{"id": u, "url": u, "author": "@tiktok", "tags": [], "title": ""}
                 for u in src] or demo_catalog(1)
        if args.dry_run:
            for it in items:
                print(it["id"])
            return

    if any(s.startswith("http") for s in src) and "yt_dlp" not in sys.modules:
        try:
            import yt_dlp  # noqa
        except ImportError:
            raise SystemExit("yt-dlp requis : pip install yt-dlp")

    dev = Device(args.port)
    print(f"[tk] port {args.port} | Ctrl+C pour quitter")
    time.sleep(0.3)
    if args.open_app >= 0:
        dev.open_app(args.open_app)
    dev.probe()

    state = {"liked": False, "t": 0.0, "reason": ""}
    period = (1.0 / args.fps) if args.fps > 0 else 0.0
    last = 0.0
    sent = 0
    ft0 = time.time()
    feed = feed_iter(rec, items)
    item, gen, meta, reason = next(feed)
    played = 0
    state.update(meta)
    state["reason"] = reason
    state["liked"] = False

    def advance():
        nonlocal item, gen, meta, reason, played
        if rec is not None and item is not None:
            rec.reward(item, "watch", watched=min(1.0, played / 24.0))
        item, gen, meta, reason = next(feed)
        played = 0
        state.update(meta)
        state["reason"] = reason
        state["liked"] = False
        print(f"[tk] -> {meta['user']} ({reason})")

    try:
        while True:
            try:
                while True:
                    cmd = dev.cmds.get_nowait()
                    if cmd in ("next", "dislike"):
                        if cmd == "dislike" and rec is not None and item is not None:
                            rec.reward(item, "dislike")
                        advance()
                    elif cmd == "like":
                        state["liked"] = not state["liked"]
                        if rec is not None and item is not None and state["liked"]:
                            rec.reward(item, "like")
                        print(f"[tk] like = {state['liked']}")
                    elif cmd == "prev" and rec is not None:
                        # re-servir la video precedente (historique)
                        if len(rec.history) >= 2:
                            item = next((x for x in rec.catalog if x["id"] == rec.history[-2]), item)
                            gen, meta = item_source(item)
                            state.update(meta)
                            state["reason"] = "Re-visionnage"
                            played = 0
            except queue.Empty:
                pass

            if not dev.active:
                time.sleep(0.1)
                continue

            try:
                frame = next(gen)
            except StopIteration:
                advance()
                continue

            overlay(frame, state)
            state["t"] += 0.05
            dev.send_frame(encoder(frame), marker=marker)
            played += 1
            sent += 1
            if time.time() - ft0 > 3.0:
                print(f"[tk] {sent/(time.time()-ft0):.1f} img/s | {state.get('reason','')}")
                sent = 0
                ft0 = time.time()

            if period:
                dt = time.time() - last
                if dt < period:
                    time.sleep(period - dt)
                last = time.time()
    except KeyboardInterrupt:
        print("\n[tk] arret")
    finally:
        dev.close()


if __name__ == "__main__":
    main()
