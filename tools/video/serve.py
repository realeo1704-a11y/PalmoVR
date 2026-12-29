# server locale di prova: serve build/ e salva cio' che le pagine gli mandano (immagini, pezzi di video, suono)
import http.server, os, re, sys
root, shots = sys.argv[1], sys.argv[2]; video = os.path.join(root, "video"); os.makedirs(video, exist_ok=True); os.makedirs(shots, exist_ok=True)
class H(http.server.SimpleHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def __init__(self, *a, **k): super().__init__(*a, directory=root, **k)
    def do_POST(self):
        name = os.path.basename(self.path); n = int(self.headers.get("Content-Length", 0)); img = re.fullmatch(r"[a-z0-9_-]+\.(png|jpg)", name); vid = re.fullmatch(r"[a-z0-9_-]+\.(vid|pcm|aac|json)", name)
        if not (img or vid) or n > 400_000_000: self.send_error(400); return
        with open(os.path.join(shots if img and not name.startswith("mini_") else video, name), "wb") as f:
            while n > 0:
                b = self.rfile.read(min(n, 1 << 20))
                if not b: break
                f.write(b); n -= len(b)
        self.send_response(204); self.send_header("Content-Length", "0"); self.end_headers()
    def end_headers(self): self.send_header("Cache-Control", "no-store"); super().end_headers()
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(("127.0.0.1", 8137), H).serve_forever()
