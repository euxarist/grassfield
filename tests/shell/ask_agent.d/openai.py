"""A stand-in for OpenAI's service on 127.0.0.1:9999 of its own network (tests/shell/ask_agent_real.sh): writes each request it gets to LOG and answers a
question with "The sky is blue.", with the error of the file MODE beside the log, or, one after the other, with the uses of tools of the file CALLS.
`openai.py LOG`; prints "ready"."""
import fcntl
import http.server
import json
import os
import socket
import struct
import sys

log = open(sys.argv[1], "a", buffering=1, encoding="utf-8")
beside = os.path.dirname(sys.argv[1])
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
    fcntl.ioctl(s, 0x8914, struct.pack("16sh", b"lo", 0x1 | 0x40))  # SIOCSIFFLAGS: a new network namespace starts without its loopback


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def answer(self, status, body):
        data = json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    # It asks for a WebSocket first, which a stand-in need not have: it then asks as below. Nothing of the question is in that.
    def do_GET(self):
        log.write(json.dumps({"path": "GET " + self.path, "headers": dict(self.headers), "body": ""}) + "\n")
        self.answer(404, {"error": {"message": "no"}})

    def event(self, kind, **more):
        self.wfile.write(("event: %s\ndata: %s\n\n" % (kind, json.dumps({"type": kind, **more}))).encode())
        self.wfile.flush()

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode("utf-8", "replace")
        log.write(json.dumps({"path": self.path, "headers": dict(self.headers), "body": body}) + "\n")
        if not self.path.endswith("/responses"):
            self.answer(404, {})
            return
        mode, calls = os.path.join(beside, "mode"), os.path.join(beside, "calls")
        if os.path.exists(mode):
            status = int(open(mode, encoding="utf-8").read())
            self.answer(status, {"error": {"type": {429: "usage_limit_reached"}.get(status, "invalid_request_error"), "message": "refused", "code": None}})
            return
        item = {"type": "message", "role": "assistant", "id": "m1", "content": [{"type": "output_text", "text": "The sky is blue."}]}
        if os.path.exists(calls):
            left = json.load(open(calls, encoding="utf-8"))
            done = sum(1 for i in json.loads(body)["input"] if str(i.get("type", "")).endswith("_output"))
            if done < len(left):
                item = {"id": "c%d" % done, "call_id": "call%d" % done, "status": "completed", **left[done]}
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Connection", "close")
        self.end_headers()
        self.event("response.created", response={"id": "r1"})
        self.event("response.output_item.added", output_index=0, item=item)
        self.event("response.output_item.done", output_index=0, item=item)
        self.event("response.completed", response={"id": "r1", "usage": {"input_tokens": 1, "output_tokens": 1, "total_tokens": 2, "input_tokens_details": None, "output_tokens_details": None}})
        self.close_connection = True


class Server(http.server.ThreadingHTTPServer):
    # The agent is ended while it asks, in some of the tests.
    def handle_error(self, request, client_address):
        pass


server = Server(("127.0.0.1", 9999), Handler)
print("ready", flush=True)
server.serve_forever()
