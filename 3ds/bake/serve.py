# Bake server: serves the repo with caching off and accepts PUT /3ds/data/<file>
# so 3ds/bake/strip.html can write its exports.
import http.server, sys, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
os.chdir(ROOT)
class H(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()
    def do_PUT(self):
        name = os.path.basename(self.path)
        n = int(self.headers['Content-Length'])
        with open(os.path.join(ROOT, '3ds', 'data', name), 'wb') as f:
            f.write(self.rfile.read(n))
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'ok')
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1]) if len(sys.argv) > 1 else 8798), H).serve_forever()
