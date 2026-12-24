#!/usr/bin/env python3
"""A connection that breaks on demand, for the SSH tests of AutoFileSync.

Stands between the program and the SSH test server: whatever arrives on the
proxy port is passed on to the server and back, unread - the traffic is
encrypted. What the proxy can do is what a bad line does: end the connection
after so many bytes, and stay away afterwards.

Listens on the loopback interface with two ports and prints the port of its
control side as its first line. The paths there are for the tests alone:
GET /__test/port tells the proxy port an SSH account has to name.
PUT /__test/cut[?up=N][&down=N][&stay=1] ends every connection once N more
bytes went to the server (up) or came from it (down), at once without a number;
with stay=1 the proxy then turns every new connection away until
PUT /__test/heal.

Usage: sshFaultProxy.py [--host HOST] [--port PORT]
"""
import argparse
import socket
import sys
import threading
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

CHUNK = 16384


class Line:
    def __init__(self, server):
        self.server = server
        self.lock = threading.Lock()
        self.budget = {"up": None, "down": None}
        self.stay = False
        self.away = False
        self.sockets = set()

    def plan_cut(self, up, down, stay):
        with self.lock:
            self.stay = stay
            if up is None and down is None:
                return self.cut()
            self.budget = {"up": up, "down": down}

    def heal(self):
        with self.lock:
            self.budget = {"up": None, "down": None}
            self.stay = self.away = False

    def cut(self):
        self.budget = {"up": None, "down": None}
        self.away = self.stay
        for connection in self.sockets:
            try:
                connection.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
        self.sockets.clear()

    def allowed(self, direction, size):
        """How many of the bytes may still pass; a cut follows a short answer."""
        with self.lock:
            left = self.budget[direction]
            if left is None:
                return size
            if size < left:
                self.budget[direction] = left - size
                return size
            return left

    def pump(self, source, sink, direction):
        try:
            while data := source.recv(CHUNK):
                passing = self.allowed(direction, len(data))
                sink.sendall(data[:passing])
                if passing < len(data):
                    with self.lock:
                        self.cut()
                    break
        except OSError:
            pass
        for connection in (source, sink):
            try:
                connection.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

    def join(self, client):
        with self.lock:
            away = self.away
        if away:
            return client.close()
        try:
            server = socket.create_connection(self.server)
        except OSError:
            return client.close()
        with self.lock:
            self.sockets.update((client, server))
        for source, sink, direction in ((client, server, "up"), (server, client, "down")):
            threading.Thread(target=self.pump, args=(source, sink, direction), daemon=True).start()

    def listen(self, listener):
        while True:
            client, _ = listener.accept()
            self.join(client)


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, status, body=b""):
        self.send_response(status)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/__test/port":
            return self.reply(200, str(self.server.proxy_port).encode())
        self.reply(404)

    def do_PUT(self):
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        address = urllib.parse.urlsplit(self.path)
        query = urllib.parse.parse_qs(address.query)
        if address.path == "/__test/cut":
            self.server.line.plan_cut(*(int(query[d][0]) if d in query else None for d in ("up", "down")),
                                      "stay" in query)
            return self.reply(204)
        if address.path == "/__test/heal":
            self.server.line.heal()
            return self.reply(204)
        self.reply(404)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=22)
    args = parser.parse_args()
    listener = socket.create_server(("127.0.0.1", 0))
    control = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    control.daemon_threads = True
    control.line = Line((args.host, args.port))
    control.proxy_port = listener.getsockname()[1]
    threading.Thread(target=control.line.listen, args=(listener,), daemon=True).start()
    print(control.server_address[1], flush=True)
    control.serve_forever()


if __name__ == "__main__":
    sys.exit(main())
