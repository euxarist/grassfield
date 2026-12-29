#!/usr/bin/env python3
"""A stand-in for grassfield-connect (connect/1, docs/specs/connect.md) that writes every line it is sent, for tests/shell/search_call.sh.

service.py SOCKET LOG. One phone's calls come here, with four people in its contacts; once "112" was typed a second phone comes, and once it called, both go."""
import json
import os
import socket
import sys

path, log_path = sys.argv[1:3]
PIXEL, IPHONE = "AA:BB:CC:DD:EE:0F", "AA:BB:CC:DD:EE:10"
PEOPLE = [("Ewa Mensah", "+237699123456"), ("Ewald", "699000001"), ("Ewald", "699000002"), ("Ama", "+33611299900")]
NICKNAMES = {"maman": "Ama"}
server = socket.socket(socket.AF_UNIX)
server.bind(path)
server.listen(4)
with open(os.path.join(os.path.dirname(path), "connect-ready"), "w", encoding="utf-8") as ready:
    ready.write("connect/1\n")
log = open(log_path, "a", encoding="utf-8", buffering=1)
print("ready", flush=True)
while True:
    conn, _ = server.accept()

    def send(**message):
        conn.sendall((json.dumps(message) + "\n").encode())

    def state(*callers):
        send(type="state", v="connect/1", devices=[], callers=[{"phone": phone, "name": name} for phone, name in callers])

    for line in conn.makefile(encoding="utf-8"):
        log.write(line)
        message = json.loads(line)
        if message["type"] == "hello":
            state((PIXEL, "Pixel 9"))
        elif message["type"] == "people":
            words = message["words"].lower()
            send(type="people", seq=message["seq"], people=[{"name": n, "number": t, "phone": PIXEL} for n, t in PEOPLE if n.lower().startswith(words) or words.isdigit() and words in t or NICKNAMES.get(words) == n])
            if words == "112":
                state((PIXEL, "Pixel 9"), (IPHONE, "iPhone"))
        elif message["type"] == "call" and message["number"] == "112":
            state()
