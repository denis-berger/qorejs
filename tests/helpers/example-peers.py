"""The other ends for test-examples-peers.sh: an HTTP server, a TCP echo, a TCP and a UDP
listener. Prints their ports in one line; what the listeners got goes to stderr."""
import http.server
import socket
import sys
import threading


class Web(http.server.BaseHTTPRequestHandler):
    def answer(self, code, body=b""):
        self.send_response(code)
        self.send_header("ETag", '"1"')
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self.answer(304) if self.headers.get("If-None-Match") else self.answer(200, b"page")

    def do_POST(self):
        self.answer(200, b"got " + self.rfile.read(int(self.headers["Content-Length"])))

    def log_message(self, *args):
        pass


def echo(listener):
    peer, _ = listener.accept()
    peer.sendall(peer.recv(1000))
    peer.close()


def hear(listener):
    peer, _ = listener.accept()
    while data := peer.recv(1000):
        print(data.decode(), file=sys.stderr, flush=True)


web = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Web)
tcp = [socket.create_server(("127.0.0.1", 0)) for _ in range(2)]
for work, args in ((web.serve_forever, ()), (echo, (tcp[0],)), (hear, (tcp[1],))):
    threading.Thread(target=work, args=args, daemon=True).start()
print(web.server_port, *(t.getsockname()[1] for t in tcp), flush=True)
sys.stdin.read()
