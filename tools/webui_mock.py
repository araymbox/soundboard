"""Local mock of the soundboard web API (firmware/soundboard/web.cpp) for testing firmware/webui/index.html
in a desktop browser without the device.

Usage:  py -I tools/webui_mock.py [port]        (default 8765)  ->  http://localhost:8765/

Reads the SD content from SD/ (read-only). Uploads, renames and deletes go to an overlay folder
(logs/webui_mock_sd/) so the repo copy of the card stays untouched. State lives in memory.
No third-party packages.
"""
import json, os, re, shutil, sys, urllib.parse
from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SD = os.path.join(ROOT, "SD")
OVL = os.path.join(ROOT, "logs", "webui_mock_sd")
UI = os.path.join(ROOT, "firmware", "webui", "index.html")
DIRS = ["/sounds", "/images", "/images/gif/150x149", "/images/gif/124x110", "/themes"]
SND = (".mp3", ".wav", ".m4a", ".aac", ".ogg", ".flac", ".opus")

S = dict(volume=60, grid="5x3", retrigger="restart", fade=True, brightness=80, lang="de", gif=True, anim=True,
         labels=False, fit="cover", shape="round", frame=True, design="dark", accent="#f5c400", screensaver=0,
         pack="std", pagecolor=False, imageborder=False, press="glow", progress="bar", eq=False, idle=False, apoff=10, rotate=0)
PACKS = [dict(key=k, name=n) for k, n in [("std", "Standard"), ("bau", "Baustelle"), ("arc", "Arcade"), ("term", "Terminal"), ("comic", "Comic")]]
buttons, pages, counts, log = [], [], {}, []


def real(p):  # card path -> file on disk (overlay wins; deleted marker = .del file)
    o = os.path.join(OVL, p.lstrip("/"))
    if os.path.exists(o + ".del"):
        return None
    if os.path.exists(o):
        return o
    s = os.path.join(SD, p.lstrip("/"))
    return s if os.path.exists(s) else None


def listing():
    out = []
    for d in DIRS:
        names = set()
        for base in (SD, OVL):
            full = os.path.join(base, d.lstrip("/"))
            if os.path.isdir(full):
                names |= {n for n in os.listdir(full) if os.path.isfile(os.path.join(full, n)) and not n.endswith(".del")}
        for n in sorted(names):
            r = real(d + "/" + n)
            if r:
                out.append(dict(path=d + "/" + n, size=os.path.getsize(r)))
    return out


def find(d, base, exts):
    for e in exts:
        if real(f"{d}/{base}{e}"):
            return f"{d}/{base}{e}"
    return ""


def resolve(b):
    b["sound"] = "/sounds/" + b["soundFile"] if b["soundFile"] and real("/sounds/" + b["soundFile"]) else find("/sounds", b["id"], SND)
    b["image"] = "/images/" + b["imageFile"] if b["imageFile"] and real("/images/" + b["imageFile"]) else find("/images", b["id"], (".png", ".jpg", ".jpeg"))
    ib = (b["imageFile"] or b["id"]).rsplit(".", 1)[0]
    b["gif"] = f"/images/{ib}.gif" if real(f"/images/{ib}.gif") else ""
    return b


def make(id_):
    lbl = re.sub(r"^\d+_", "", id_).replace("_", " ")
    return resolve(dict(id=id_, label=lbl[:1].upper() + lbl[1:], custom=False, db=0, rate=100, chain=[], soundFile="", imageFile=""))


def sound_ids():
    return [f["path"][8:].rsplit(".", 1)[0] for f in listing() if f["path"].startswith("/sounds/")]


def state():
    for b in buttons:
        resolve(b)
        b["count"] = counts.get(b["id"], 0)
    have = {b["id"] for b in buttons}
    return dict(fw="mock", schema=1, ssid="Soundboard-MOCK", clients=1, settings=S, pages=pages, buttons=buttons,
                newSounds=[i for i in sound_ids() if i not in have], missing=sum(1 for b in buttons if not b["sound"] or not (b["image"] or b["gif"])),
                packs=PACKS, statsSince="2026-12-01", statsTotal=sum(counts.values()), hasBackup=False, files=listing(),
                sdTotal=960 * 2**20, sdUsed=sum(f["size"] for f in listing()), sdMHz=40)


def edit(b, o):
    if "label" in o:
        lbl = o["label"].strip()
        b["custom"] = bool(lbl)
        b["label"] = lbl or make(b["id"])["label"]
    for k, lo, hi in (("db", -12, 6), ("rate", 50, 200)):
        if k in o:
            b[k] = max(lo, min(hi, int(o[k])))
    if "trim" in o:
        if o["trim"] and len(o["trim"]) == 2:
            b["trim"] = o["trim"]
        else:
            b.pop("trim", None)
    if "chain" in o:
        b["chain"] = [c for c in o["chain"] if c != b["id"]][:3]
    for k in ("soundFile", "imageFile"):
        if k in o:
            b[k] = o[k]
    resolve(b)


class H(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, code, body, ctype="application/json"):
        if isinstance(body, (dict, list)):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def q(self):
        u = urllib.parse.urlparse(self.path)
        return u.path, {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def do_GET(self):
        p, _ = self.q()
        log.append("GET " + p)
        if p.startswith("/api/state"):
            return self.send(200, state())
        if p.startswith("/api/ping"):
            return self.send(200, {"ok": True})
        if p.startswith("/api/log"):
            return self.send(200, log[-200:])
        if p.startswith("/sd/"):
            cp = urllib.parse.unquote(p[3:])
            r = real(cp)
            if not r:
                return self.send(404, {"error": "not found"})
            ext = cp.rsplit(".", 1)[-1].lower()
            ct = dict(png="image/png", jpg="image/jpeg", gif="image/gif", mp3="audio/mpeg", wav="audio/wav", json="application/json").get(ext, "application/octet-stream")
            return self.send(200, open(r, "rb").read(), ct)
        return self.send(200, open(UI, "rb").read(), "text/html; charset=utf-8")

    def do_POST(self):
        p, a = self.q()
        raw = self.body()
        log.append(f"POST {p} {json.dumps(a)} {len(raw)}B")
        j = None
        if self.headers.get("Content-Type", "").startswith("application/json"):
            j = json.loads(raw or b"null")
        if p == "/api/settings":
            S.update(j)
            return self.send(200, {"ok": True})
        if p == "/api/button":
            b = next((x for x in buttons if x["id"] == a.get("id")), None)
            if not b:
                return self.send(404, {"error": "button"})
            edit(b, j)
            return self.send(200, {"ok": True})
        if p == "/api/button/new":
            if any(x["id"] == j["id"] for x in buttons):
                return self.send(409, {"error": "id"})
            b = make(j["id"])
            edit(b, j)
            buttons.append(b)
            return self.send(200, {"ok": True})
        if p == "/api/button/delete":
            buttons[:] = [x for x in buttons if x["id"] != a.get("id")]
            return self.send(200, {"ok": True})
        if p == "/api/order":
            if sorted(j) != sorted(x["id"] for x in buttons):
                return self.send(409, {"error": "id"})
            m = {x["id"]: x for x in buttons}
            buttons[:] = [m[i] for i in j]
            return self.send(200, {"ok": True})
        if p == "/api/pages":
            pages[:] = [s.strip()[:40] for s in j]
            return self.send(200, {"ok": True})
        if p == "/api/play":
            b = next((x for x in buttons if x["id"] == a.get("id")), None)
            if b:
                counts[b["id"]] = counts.get(b["id"], 0) + 1
            return self.send(200 if b else 404, {"ok": True})
        if p == "/api/upload":
            dest = a["path"]
            m = re.search(rb"\r\n\r\n", raw)
            bnd = raw.split(b"\r\n", 1)[0]
            data = raw[m.end():raw.rfind(bnd) - 2]
            o = os.path.join(OVL, dest.lstrip("/"))
            os.makedirs(os.path.dirname(o), exist_ok=True)
            open(o, "wb").write(data)
            if os.path.exists(o + ".del"):
                os.remove(o + ".del")
            return self.send(200, {"ok": True})
        if p == "/api/delete":
            o = os.path.join(OVL, a["path"].lstrip("/"))
            os.makedirs(os.path.dirname(o), exist_ok=True)
            if os.path.exists(o):
                os.remove(o)
            open(o + ".del", "w").close()
            return self.send(200, {"ok": True})
        if p == "/api/rename":
            src, dst = real(a["from"]), os.path.join(OVL, a["to"].lstrip("/"))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(src, dst)
            o = os.path.join(OVL, a["from"].lstrip("/"))
            if os.path.exists(o):
                os.remove(o)
            open(o + ".del", "w").close()
            for b in buttons:  # buttons follow the file (like the firmware)
                for k, d in (("soundFile", "/sounds/"), ("imageFile", "/images/")):
                    if b[k.replace("File", "")] == a["from"]:
                        b[k] = a["to"][len(d):]
            return self.send(200, {"ok": True})
        if p == "/api/stats/reset":
            counts.clear()
        return self.send(200, {"ok": True})


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    shutil.rmtree(OVL, ignore_errors=True)
    for i in sound_ids():
        buttons.append(make(i))
    buttons.pop()  # leave one "new sound" for the banner
    print(f"mock on http://localhost:{port}/  ({len(buttons)} buttons, overlay {OVL})", flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
