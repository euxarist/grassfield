#!/usr/bin/env python3
"""A small calendar server on the loopback, for tests/integration/agenda.sh and tests/unit/agenda.

    calendar-server.py DIR [--tls CERT KEY]

Prints its port, then serves what DIR holds until it is stopped, and writes one line per request in DIR/log: the method, the path, "auth"
when it came with a password, the If-None-Match. Never a password.

DIR/calendars/NAME/*.ics       the calendars of the one account, "ewa@example.test" with the password "right"; one object a file. A
                               calendar's mark (getctag) is DIR/calendars/NAME/ctag, an object's ETag is made of its bytes.
DIR/feeds/NAME.ics             subscribed addresses, at /feeds/NAME.ics, with an ETag
DIR/mode                       one word, read at each request: "down" (closes the connection), "error" (500), "refuse" (401 for everyone),
                               "slow" (one byte a second), "html" (a page, 200), "doctype" (an answer with entities), "names" (an answer of
                               a few megabytes that takes minutes to read), "long" (names and addresses of a megabyte in what it
                               says of the account), "hold", "hold2" (as usual, once DIR/release, DIR/release2 is there), "" (as usual)
DIR/redirect                   "PATH TARGET" lines: 302 to TARGET, a whole address or a path
"""
import base64
import hashlib
import html
import re
import ssl
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

BASE = Path(sys.argv[1])
ACCOUNT = "Basic " + base64.b64encode(b"ewa@example.test:right").decode()
HEAD = '<?xml version="1.0" encoding="utf-8"?>\n<d:multistatus xmlns:d="DAV:" xmlns:cal="urn:ietf:params:xml:ns:caldav" xmlns:cs="http://calendarserver.org/ns/">'


def read(path, default=""):
    try:
        return path.read_text(encoding="utf-8")
    except OSError:
        return default


def etag(data):
    return '"' + hashlib.sha1(data).hexdigest()[:16] + '"'


def response(href, props, missing=""):
    lost = f"<d:propstat><d:prop>{missing}</d:prop><d:status>HTTP/1.1 404 Not Found</d:status></d:propstat>" if missing else ""
    return f"<d:response><d:href>{href}</d:href><d:propstat><d:prop>{props}</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat>{lost}</d:response>"


class Server(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def reply(self, code, body=b"", kind="application/xml; charset=utf-8", headers=()):
        body = body.encode() if isinstance(body, str) else body
        self.send_response(code)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def multistatus(self, parts):
        self.reply(207, HEAD + "".join(parts) + "</d:multistatus>")

    def handle_one(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        auth = self.headers.get("Authorization") or ""
        mode = read(BASE / "mode").strip()  # before the log: who sees the request there may change it
        with (BASE / "log").open("a") as log:
            log.write(" ".join(filter(None, [self.command, self.path, "auth" if auth else "", self.headers.get("If-None-Match") or ""])) + "\n")
        if mode == "down":
            self.close_connection = True
            return
        if mode == "error":
            return self.reply(500)
        if mode == "html":
            return self.reply(200, "<html><body>Sign in</body></html>", "text/html")
        if mode == "doctype":
            return self.reply(207, '<!DOCTYPE a [<!ENTITY e "' + "x" * 1000 + '">]>' + HEAD[38:] + "&e;" * 1000 + "</d:multistatus>")
        if mode == "names":
            return self.reply(207, HEAD + "<a" + "".join(f' xmlns:n{i:x}="u"' for i in range(100000)) + ">" + "<d:b/>" * 400000 + "</a></d:multistatus>")
        while mode.startswith("hold") and not (BASE / mode.replace("hold", "release")).exists():
            time.sleep(0.05)
        if mode == "slow":
            self.send_response(200)
            self.send_header("Content-Length", "1000")
            self.end_headers()
            for _ in range(1000):
                self.wfile.write(b"x")
                self.wfile.flush()
                time.sleep(1)
        for line in read(BASE / "redirect").splitlines():
            path, target = line.split(" ", 1)
            if self.path == path:
                return self.reply(302, headers=[("Location", target)])
        if self.path.startswith("/feeds/"):
            file = BASE / "feeds" / self.path.split("/")[2].split("?")[0]
            if mode == "refuse" or not file.is_file():
                return self.reply(403 if mode == "refuse" else 404)
            data = file.read_bytes()
            if self.headers.get("If-None-Match") == etag(data):
                return self.reply(304, headers=[("ETag", etag(data))])
            return self.reply(200, data, "text/calendar", [("ETag", etag(data))])
        if self.path == "/.well-known/caldav":
            return self.reply(301, headers=[("Location", "/dav/")])
        if not self.path.startswith("/dav/"):
            return self.reply(404)
        if auth != ACCOUNT or mode == "refuse":
            return self.reply(401, headers=[("WWW-Authenticate", 'Basic realm="calendars"')])
        if self.command == "PROPFIND" and self.path == "/dav/":
            return self.multistatus([response("/dav/", "<d:current-user-principal><d:href>/dav/people/ewa/</d:href></d:current-user-principal>", "<cal:calendar-home-set/>")])
        if self.command == "PROPFIND" and self.path == "/dav/people/ewa/":
            home = read(BASE / "home").strip() or "/dav/calendars/ewa/"
            return self.multistatus([response(self.path, f"<cal:calendar-home-set><d:href>{home}</d:href></cal:calendar-home-set><cal:calendar-user-address-set>"
                                              f"<d:href>mailto:Ewa@Example.test</d:href>{'<d:href>mailto:' + 'e' * 1100000 + '</d:href>' if mode == 'long' else ''}</cal:calendar-user-address-set>")])
        if self.command == "PROPFIND" and self.path == "/dav/calendars/ewa/" and self.headers.get("Depth") == "1":
            parts = [response(self.path, "<d:resourcetype><d:collection/></d:resourcetype>")]
            for folder in sorted((BASE / "calendars").iterdir()):
                kind = "VTODO" if folder.name == "tasks" else "VEVENT"
                parts.append(response(f"{self.path}{folder.name}/", f"<d:displayname>{html.escape(read(folder / 'name') or folder.name)}</d:displayname>"
                                      "<d:resourcetype><d:collection/><cal:calendar/></d:resourcetype><cal:supported-calendar-component-set>"
                                      f'<cal:comp name="{kind}"/></cal:supported-calendar-component-set><cs:getctag>{read(folder / "ctag").strip()}</cs:getctag>'))
            if mode == "long":
                parts += [response(f"{self.path}{'x' * 100000}{i}/", "<d:resourcetype><cal:calendar/></d:resourcetype>") for i in range(20)]
            parts.append(response(f"{self.path}inbox/", "<d:resourcetype><d:collection/><cal:schedule-inbox/></d:resourcetype>"))
            return self.multistatus(parts)
        found = re.fullmatch(r"/dav/calendars/ewa/([a-z]+)/", self.path)
        if self.command == "REPORT" and found and (BASE / "calendars" / found[1]).is_dir():
            files = sorted((BASE / "calendars" / found[1]).glob("*.ics"))
            if "calendar-multiget" in body:
                asked = [html.unescape(h) for h in re.findall(r"<d:href>([^<]*)</d:href>", body)]
                with (BASE / "log").open("a") as log:
                    log.write(f"asked {len(asked)}\n")
                files = [f for f in files if self.path + f.name.replace("@", "%40") in asked]
                return self.multistatus([response(self.path + f.name, f"<d:getetag>{html.escape(etag(f.read_bytes()))}</d:getetag><cal:calendar-data>{html.escape(f.read_text())}"
                                                  "</cal:calendar-data>") for f in files])
            if "time-range" in body:
                return self.multistatus([response(self.path + f.name.replace("@", "%40"), f"<d:getetag>{html.escape(etag(f.read_bytes()))}</d:getetag>") for f in files])
        return self.reply(404)

    do_GET = do_PROPFIND = do_REPORT = handle_one


server = ThreadingHTTPServer(("127.0.0.1", 0), Server)
if "--tls" in sys.argv:
    at = sys.argv.index("--tls")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(sys.argv[at + 1], sys.argv[at + 2])
    server.socket = context.wrap_socket(server.socket, server_side=True)
print(server.server_address[1], flush=True)
server.serve_forever()
