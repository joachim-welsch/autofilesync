#!/usr/bin/env python3
"""A small WebDAV server for the integration tests of AFS_Core.

Serves one directory over HTTP on the loopback interface and prints the chosen
port as its first line. It speaks just what WebDav.cpp uses: PROPFIND with
depth 0 and 1, GET, PUT, MKCOL, DELETE and MOVE, with Basic authentication.
With --keep-mtime it honours the X-OC-Mtime header the way Nextcloud does;
without it an uploaded file gets the time of the upload, like a plain server.

With --prefix the directory is served below that path only and every other
address answers 405, the way the front page of a Nextcloud does.

PUT /__test/answer[?status=N][&method=M][&after=K][&token=1] takes a body the
next request (of method M, if given; the one after K such requests; the token
request instead of the others) is answered with, whatever it asks, once: a
server that talks nonsense.

Usage: webdavTestServer.py ROOT [--keep-mtime] [--user NAME --password SECRET] [--prefix PATH]
"""
import argparse
import base64
import email.utils
import os
import shutil
import sys
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from xml.sax.saxutils import escape


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def local(self, url_path=None):
        path = urllib.parse.unquote(urllib.parse.urlsplit(url_path or self.path).path)
        prefix = self.server.prefix
        if path != prefix and not path.startswith(prefix + "/"):
            return None
        path = path[len(prefix):]
        parts = [part for part in path.split("/") if part not in ("", ".")]
        if ".." in parts:
            return None
        return os.path.join(self.server.root, *parts)

    def reply(self, status, body=b"", headers=()):
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def reply_ranged(self, data, headers=()):
        span = self.headers.get("Range", "")
        if not span.startswith("bytes=") or not getattr(self.server, "ranges", True):
            return self.reply(200, data, headers)
        first, _, last = span[6:].partition("-")
        first, last = int(first), min(int(last) if last else len(data) - 1, len(data) - 1)
        if first > last:
            return self.reply(416, headers=[("Content-Range", "bytes */%d" % len(data))])
        self.reply(206, data[first:last + 1], list(headers) + [("Content-Range", "bytes %d-%d/%d" % (first, last, len(data)))])

    def body(self):
        wanted = int(self.headers.get("Content-Length", 0))
        data = self.rfile.read(wanted)
        if len(data) < wanted:
            raise ConnectionError("the request ended before its body was complete")
        return data

    def authorised(self):
        expected = self.server.credentials
        if expected is None:
            return True
        given = self.headers.get("Authorization", "")
        if given == "Basic " + base64.b64encode(expected.encode()).decode():
            return True
        self.body()
        self.reply(401, headers=[("WWW-Authenticate", 'Basic realm="test"')])
        return False

    def target(self):
        if not self.authorised():
            return None
        path = self.local()
        if path is None:
            self.body()
            self.reply(405 if self.server.prefix else 403)
        return path

    def properties(self, path, href):
        info = os.stat(path)
        is_dir = os.path.isdir(path)
        if is_dir and not href.endswith("/"):
            href += "/"
        kind = "<D:collection/>" if is_dir else ""
        length = "" if is_dir else "<D:getcontentlength>%d</D:getcontentlength>" % info.st_size
        modified = email.utils.formatdate(int(info.st_mtime), usegmt=True)
        return ("<D:response><D:href>%s</D:href><D:propstat><D:prop><D:resourcetype>%s</D:resourcetype>%s"
                "<D:getlastmodified>%s</D:getlastmodified></D:prop><D:status>HTTP/1.1 200 OK</D:status>"
                "</D:propstat></D:response>") % (escape(href), kind, length, modified)

    def answered_as_told(self):
        told = getattr(self.server, "told", None)
        if told is None or self.path.startswith("/__test"):
            return False
        if told["method"] not in ("", self.command) or told["token"] != self.path.endswith("/token"):
            return False
        told["after"] -= 1
        if told["after"] >= 0:
            return False
        self.server.told = None
        self.body()
        self.reply(told["status"], told["body"])
        return True

    def told(self):
        url = urllib.parse.urlsplit(self.path)
        if url.path != "/__test/answer":
            return False
        query = urllib.parse.parse_qs(url.query)
        first = lambda name, default: query.get(name, [default])[0]
        self.server.told = {"status": int(first("status", "200")), "body": self.body(), "method": first("method", ""),
                            "after": int(first("after", "0")), "token": first("token", "") == "1"}
        self.reply(204)
        return True

    def do_PROPFIND(self):
        if self.answered_as_told():
            return
        path = self.target()
        if path is None:
            return
        self.body()
        if not os.path.exists(path):
            return self.reply(404)
        href = urllib.parse.urlsplit(self.path).path
        items = [self.properties(path, href)]
        if os.path.isdir(path) and self.headers.get("Depth", "1") != "0":
            for name in sorted(os.listdir(path)):
                items.append(self.properties(os.path.join(path, name), href.rstrip("/") + "/" + urllib.parse.quote(name)))
        xml = '<?xml version="1.0" encoding="utf-8"?><D:multistatus xmlns:D="DAV:">%s</D:multistatus>' % "".join(items)
        self.reply(207, xml.encode("utf-8"), [("Content-Type", "application/xml; charset=utf-8")])

    def do_GET(self):
        if self.answered_as_told():
            return
        path = self.target()
        if path is None:
            return
        if not os.path.isfile(path):
            return self.reply(404)
        with open(path, "rb") as source:
            data = source.read()
        self.reply_ranged(data, [("Last-Modified", email.utils.formatdate(int(os.stat(path).st_mtime), usegmt=True))])

    def do_PUT(self):
        if self.told():
            return
        path = self.target()
        if path is None:
            return
        data = self.body()
        if not os.path.isdir(os.path.dirname(path)):
            return self.reply(409)
        if os.path.isdir(path):
            return self.reply(405)
        created = not os.path.exists(path)
        with open(path, "wb") as target:
            target.write(data)
        headers = []
        mtime = self.headers.get("X-OC-Mtime")
        if self.server.keep_mtime and mtime is not None:
            os.utime(path, (int(mtime), int(mtime)))
            headers.append(("X-OC-Mtime", "accepted"))
        self.reply(201 if created else 204, headers=headers)

    def do_MKCOL(self):
        path = self.target()
        if path is None:
            return
        self.body()
        if os.path.exists(path):
            return self.reply(405)
        if not os.path.isdir(os.path.dirname(path)):
            return self.reply(409)
        os.mkdir(path)
        self.reply(201)

    def do_DELETE(self):
        path = self.target()
        if path is None:
            return
        self.body()
        if not os.path.exists(path):
            return self.reply(404)
        if os.path.isdir(path):
            shutil.rmtree(path)
        else:
            os.remove(path)
        self.reply(204)

    def do_MOVE(self):
        path = self.target()
        if path is None:
            return
        self.body()
        destination = self.local(self.headers.get("Destination", ""))
        if destination is None or not os.path.exists(path):
            return self.reply(404)
        if os.path.exists(destination) and self.headers.get("Overwrite", "T") == "F":
            return self.reply(412)
        os.replace(path, destination)
        self.reply(201)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("root")
    parser.add_argument("--keep-mtime", action="store_true")
    parser.add_argument("--user")
    parser.add_argument("--password", default="")
    parser.add_argument("--prefix", default="")
    parser.add_argument("--no-ranges", action="store_true")
    args = parser.parse_args()
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.daemon_threads = True
    server.root = os.path.abspath(args.root)
    server.keep_mtime = args.keep_mtime
    server.ranges = not args.no_ranges
    server.prefix = args.prefix.rstrip("/")
    server.credentials = None if args.user is None else args.user + ":" + args.password
    print(server.server_address[1], flush=True)
    server.serve_forever()


if __name__ == "__main__":
    sys.exit(main())
