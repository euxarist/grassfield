"""A stand-in for Anthropic's service on 127.0.0.1:9999 of its own network (tests/shell/ask_agent_real.sh): writes each request it gets to LOG and
answers a question with "The sky is blue.", or with the error of the file MODE beside the log. `anthropic.py LOG`; prints "ready"."""
import fcntl
import http.server
import json
import os
import socket
import struct
import sys

log = open(sys.argv[1], "a", buffering=1, encoding="utf-8")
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

    def do_GET(self):
        log.write(json.dumps({"path": self.path, "body": ""}) + "\n")
        self.answer(404, {})

    do_HEAD = do_GET

    def event(self, kind, **more):
        self.wfile.write(("event: %s\ndata: %s\n\n" % (kind, json.dumps({"type": kind, **more}))).encode())
        self.wfile.flush()

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode("utf-8", "replace")
        log.write(json.dumps({"path": self.path, "body": body}) + "\n")
        if not self.path.startswith("/v1/messages"):
            self.answer(404, {})
            return
        mode = os.path.join(os.path.dirname(sys.argv[1]), "mode")
        if os.path.exists(mode):
            status = int(open(mode, encoding="utf-8").read())
            self.answer(status, {"type": "error", "error": {"type": {401: "authentication_error"}.get(status, "invalid_request_error"), "message": "refused"}})
            return
        model = json.loads(body)["model"]
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Connection", "close")
        self.end_headers()
        self.event("message_start", message={"id": "msg_1", "type": "message", "role": "assistant", "model": model, "content": [], "stop_reason": None, "stop_sequence": None,
                                             "usage": {"input_tokens": 3, "output_tokens": 1}})
        self.event("content_block_start", index=0, content_block={"type": "text", "text": ""})
        for words in ("The sky ", "is blue."):
            self.event("content_block_delta", index=0, delta={"type": "text_delta", "text": words})
        self.event("content_block_stop", index=0)
        self.event("message_delta", delta={"stop_reason": "end_turn", "stop_sequence": None}, usage={"output_tokens": 5})
        self.event("message_stop")
        self.close_connection = True


print("ready", flush=True)
http.server.ThreadingHTTPServer(("127.0.0.1", 9999), Handler).serve_forever()
