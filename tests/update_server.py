# Test helper: a stand-in for GitHub's contents API on 127.0.0.1, serving a folder as the builds branch.
# GET /contents/<name>?ref=builds, like a public repository: no sign-in. Surreal must never send an Authorization
# header (it has no token): the server answers 400 to any request that has one.
# GET /plain/<name> stands in for raw.githubusercontent.com. While <folder>/limited exists, /contents/ answers with the
# status written in it (403 or 429, as at GitHub's hourly limit; 0 hangs up without an answer); <folder>/limited-plain does the same for /plain/.
# latest.json is answered directly; other files redirect to /raw/<name>, GitHub's file host.
# Usage: python3 update_server.py <folder> <port>
import http.server, os, sys, urllib.parse

ROOT, PORT = sys.argv[1], int(sys.argv[2])
LOG = os.path.join(ROOT, "requests.log")

class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, code, body=b"", headers=None):
        self.send_response(code)
        for k, v in (headers or {}).items(): self.send_header(k, v)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        auth = self.headers.get("Authorization", "")
        with open(LOG, "a") as f: f.write("%s auth=%s accept=%s\n" % (u.path, "yes" if auth else "no", self.headers.get("Accept", "")))
        if auth: return self.send(400, b"an Authorization header was sent")
        for prefix, marker in (("/contents/", "limited"), ("/plain/", "limited-plain")):
            m = os.path.join(ROOT, marker)
            if u.path.startswith(prefix) and os.path.isfile(m):
                code = int(open(m).read())
                if not code: self.close_connection = True; return   # 0: no answer at all
                return self.send(code)
        if u.path.startswith(("/raw/", "/plain/")):
            p = os.path.join(ROOT, os.path.basename(u.path))
            return self.send(200, open(p, "rb").read()) if os.path.isfile(p) else self.send(404)
        if not u.path.startswith("/contents/") or urllib.parse.parse_qs(u.query).get("ref") != ["builds"]: return self.send(404)
        name = os.path.basename(u.path)
        p = os.path.join(ROOT, name)
        if not os.path.isfile(p): return self.send(404)
        if name == "latest.json": return self.send(200, open(p, "rb").read())
        return self.send(302, b"", {"Location": "http://127.0.0.1:%d/raw/%s" % (PORT, name)})

http.server.ThreadingHTTPServer(("127.0.0.1", PORT), H).serve_forever()
