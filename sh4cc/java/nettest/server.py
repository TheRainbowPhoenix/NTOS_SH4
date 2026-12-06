#!/usr/bin/env python3
"""A small HTTP server for the java.net tests: prints its port, then serves until killed."""
import http.server, socketserver, sys

class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def send(self, code, body, ctype="text/plain", extra=(), length=True):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        for k, v in extra: self.send_header(k, v)
        if length: self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        if self.command != "HEAD": self.wfile.write(body)
    def do_HEAD(self): self.do_GET()
    def do_GET(self):
        p = self.path
        if p == "/hello": self.send(200, b"Hello from server\n", extra=[("X-Test", "yes"), ("Set-Cookie", "a=1"), ("Set-Cookie", "b=2")])
        elif p == "/big": self.send(200, bytes((i * 7 + (i >> 8)) & 255 for i in range(100000)), "application/octet-stream")
        elif p == "/chunked":
            self.send_response(200); self.send_header("Transfer-Encoding", "chunked"); self.send_header("Connection", "close"); self.end_headers()
            for c in (b"one ", b"two ", b"three" * 300): self.wfile.write(b"%x\r\n" % len(c) + c + b"\r\n")
            self.wfile.write(b"0\r\nTrailer: x\r\n\r\n")
        elif p == "/eof":
            self.send_response(200); self.send_header("Connection", "close"); self.end_headers(); self.wfile.write(b"until the end of the connection")
        elif p == "/redir": self.send(302, b"", extra=[("Location", "/hello")])
        elif p == "/redir2": self.send(301, b"", extra=[("Location", "http://127.0.0.1:%d/redir" % self.server.server_address[1])])
        elif p.startswith("/q?"): self.send(200, p.encode())
        elif p == "/err500": self.send(500, b"server broke\n")
        else: self.send(404, b"not found\n")
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(n)
        self.send(200, body.upper(), extra=[("X-Type", self.headers.get("Content-Type", "")), ("X-Len", str(n))])

class S(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True; allow_reuse_address = True
s = S(("127.0.0.1", 0), H)
print(s.server_address[1], flush=True)
s.serve_forever()
