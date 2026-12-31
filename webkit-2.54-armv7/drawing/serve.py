"""Serves the test pages on this computer only: ports 8801 and 8802 (the second counts as another site)."""
import base64, http.server, os, sys, threading, time, functools
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
    def end_headers(self):
        if 'store' in self.path: self.send_header('Cache-Control', 'no-store')
        super().end_headers()
    def do_GET(self):
        p = self.path.split('?')[0]
        if p == '/secret':
            if self.headers.get('Authorization') != 'Basic ' + base64.b64encode(b'me:open').decode():
                self.send_response(401); self.send_header('WWW-Authenticate', 'Basic realm="Shack"'); self.send_header('Content-Length', '0'); self.end_headers(); return
            self.say(b'<title>Inside</title><h1>Inside</h1>')
        elif p == '/file.bin':
            self.send_response(200); self.send_header('Content-Type', 'application/octet-stream'); self.send_header('Content-Disposition', 'attachment; filename="../a b.bin"')
            self.send_header('Content-Length', '5000'); self.end_headers(); self.wfile.write(b'x' * 5000)
        elif p == '/slow':
            time.sleep(3); self.say(b'<title>Slow</title><h1>Slow</h1>')
        else: super().do_GET()
    def say(self, b):
        self.send_response(200); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'pages')
s = [http.server.ThreadingHTTPServer(('127.0.0.1', p), functools.partial(H, directory=here)) for p in (8801, 8802)]
for x in s[1:]: threading.Thread(target=x.serve_forever, daemon=True).start()
s[0].serve_forever()
