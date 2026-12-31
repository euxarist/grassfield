#!/usr/bin/env python3
"""A Quickshell Socket's error handler must not act from inside the signal.

  python3 -I tests/ci/socket_errors.py            check every QML file of the tree (shell/, ui/, apps/), exit 1 on any miss
  python3 -I tests/ci/socket_errors.py --selftest the scanner on fixed samples

Quickshell 0.3.2's Socket::onSocketError emits `error`, then deletes its QLocalSocket when it is not connected. A handler
that closes the socket from inside the signal (`connected = false`, directly or through a function that does) makes
Quickshell delete it in setConnected's disconnect path first, then call deleteLater on the null pointer: SIGSEGV. Every
request socket the shell opens to Hyprland met it at each start, and the shell restarted in a loop after the system
update to 0.3.2 (owner's session, 2026-10-29). A handler must therefore only schedule its work: its body is a
`Qt.callLater(...)` call, or a block whose statements are const reads followed by one `Qt.callLater(...)`.

Three ways to write such a handler are seen (stability audit ST-C16: the first version saw the first two, and only on an
object written `Socket {`):
  - `<id>.error.connect(<handler>)`, on any object;
  - `onError: <handler>` in an object of a socket type: `Socket`, and every type of the tree that is one (a QML file
    whose root object is a socket type, as shell/platform/HyprQuery.qml; an inline `component Name: Socket`);
  - `function onError() {...}` or `onError: ...` in a `Connections` object, unless its target is an object of this file
    whose type is known not to be a socket (a PamContext, a Process).
"""
import re
import subprocess
import sys
from pathlib import Path

ROOTS = ("shell", "ui", "apps")
# `<id>.error.connect(<handler>)` (in QML and JS files; any object, a deliberate over-approximation: no error signal of the
# tree needs to act synchronously).
CONNECT = re.compile(r"\b[A-Za-z_][A-Za-z0-9_]*\.error\.connect\(")
# An object: `Type {`, qualified (`Io.Socket {`) or not; group 1 is the type's own name.
OBJECT = re.compile(r"(?<![A-Za-z0-9_.])(?:[A-Za-z_][A-Za-z0-9_]*\.)*([A-Z][A-Za-z0-9_]*)\s*\{")
INLINE = re.compile(r"\bcomponent\s+([A-Z][A-Za-z0-9_]*)\s*:\s*(?:[A-Za-z_][A-Za-z0-9_]*\.)*([A-Z][A-Za-z0-9_]*)\s*\{")
SOCKET_TYPE = "Socket"
ON_ERROR_FUNCTION = re.compile(r"^\s*function\s+onError\s*\(", re.M)
ID = re.compile(r"^\s*id\s*:\s*([A-Za-z_][A-Za-z0-9_]*)", re.M)
TARGET = re.compile(r"^\s*target\s*:\s*([A-Za-z_][A-Za-z0-9_]*)\s*;?\s*$", re.M)
# A read the deferred work may need: `const name = a.b.c` (no call, so no side effect before the deferral).
CONST_READ = re.compile(r"^const\s+[A-Za-z_][A-Za-z0-9_]*\s*=\s*[A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)*$")
ON_ERROR = re.compile(r"^\s*onError\s*:", re.M)


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def balanced(text, start, opener, closer):
    """The index just after the closer that matches the opener at text[start]."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == opener:
            depth += 1
        elif text[i] == closer:
            depth -= 1
            if depth == 0:
                return i + 1
    return len(text)


def deferred(handler):
    """True when the handler's body only schedules its work with Qt.callLater."""
    body = handler.strip()
    arrow = re.match(r"^(?:\([^)]*\)|[A-Za-z_][A-Za-z0-9_]*)\s*=>\s*", body)
    if arrow:
        body = body[arrow.end():].strip()
    elif re.match(r"^function\b", body):
        body = body[body.find("{"):].strip()
    if body.startswith("{") and body.endswith("}"):
        statements = [s.strip() for s in body[1:-1].split(";") if s.strip()]
        reads = [s for s in statements if CONST_READ.match(s)]
        rest = [s for s in statements if s not in reads]
        return len(rest) == 1 and rest[0].startswith("Qt.callLater(")
    return body.startswith("Qt.callLater(") or bool(re.match(r"^Qt\.callLater\b", body))


def objects(text):
    """Every object of the text: (its type's name, its block from the opening brace to the closing one)."""
    out = []
    for m in OBJECT.finditer(text):
        open_at = m.end() - 1
        out.append((m.group(1), text[open_at:balanced(text, open_at, "{", "}")]))
    return out


def own(block):
    """The block without the blocks inside it: what the object says of itself."""
    out = []
    depth = 0
    for c in block:
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif depth == 1:
            out.append(c)
    return "".join(out)


def root_type(source):
    """The type of a QML file's root object, "" for none."""
    m = OBJECT.search(strip_comments(source))
    return m.group(1) if m else ""


def socket_types(sources):
    """The names of the socket types of `sources` ({file name: text}): Socket, and what is one by its root object."""
    names = {SOCKET_TYPE}
    roots = {Path(name).stem: root_type(text) for name, text in sources.items() if name.endswith(".qml")}
    while True:
        more = {name for name, base in roots.items() if base in names} - names
        if not more:
            return names
        names |= more


def handlers(block):
    """The error handlers written in the block: (as text for the report, the handler)."""
    out = []
    for e in ON_ERROR.finditer(block):
        line = block[e.end():].split("\n", 1)[0].strip()
        if line.startswith("{"):
            start = block.index("{", e.end())
            line = block[start:balanced(block, start, "{", "}")]
        out.append(("onError: " + line, line))
    for e in ON_ERROR_FUNCTION.finditer(block):
        start = block.index("{", balanced(block, e.end() - 1, "(", ")"))
        body = block[start:balanced(block, start, "{", "}")]
        out.append(("function onError() " + body, body))
    return out


def misses(source, sockets=frozenset({SOCKET_TYPE})):
    """Returns the handlers (as text) that act from inside the error signal. `sockets`: the names of the socket types."""
    text = strip_comments(source)
    out = []
    for m in CONNECT.finditer(text):
        open_at = m.end() - 1
        end = balanced(text, open_at, "(", ")")
        handler = text[open_at + 1:end - 1]
        if not deferred(handler):
            out.append(text[m.start():end].strip())
    # The inline components of this file that are sockets, and the type of every object that has an id.
    sockets = set(sockets)
    inline = INLINE.findall(text)
    while True:
        more = {name for name, base in inline if base in sockets} - sockets
        if not more:
            break
        sockets |= more
    found = objects(text)
    types = {}
    for kind, block in found:
        named = ID.search(own(block))
        if named:
            types[named.group(1)] = kind
    for kind, block in found:
        if kind == "Connections":
            target = TARGET.search(own(block))
            # A target that is not a plain id of this file may be a socket: it is checked.
            if target and types.get(target.group(1), SOCKET_TYPE) not in sockets:
                continue
        elif kind not in sockets:
            continue
        for shown, handler in handlers(block):
            if not deferred(handler):
                out.append(shown)
    return out


def tracked_qml(root):
    out = subprocess.run(["git", "-C", str(root), "ls-files", "--", *[f"{r}/**.qml" for r in ROOTS], *[f"{r}/**.js" for r in ROOTS]],
                         check=True, capture_output=True, text=True).stdout
    return [root / line for line in out.splitlines() if line]


def check(root):
    bad = []
    sources = {str(path.relative_to(root)): path.read_text(encoding="utf-8") for path in tracked_qml(root)}
    sockets = socket_types(sources)
    for name, text in sources.items():
        for handler in misses(text, sockets):
            bad.append(f"{name}: {handler}")
    return bad


def selftest():
    cases = [
        ("sock.error.connect(() => sock.finish());", 1),
        ("sock.error.connect(() => Qt.callLater(sock.finish));", 0),
        ("sock.error.connect(() => root.socketClosed(sock.serial, \"socket error\"))", 1),
        ("sock.error.connect(() => {\n const serial = sock.serial;\n Qt.callLater(() => root.socketClosed(serial, \"x\"));\n})", 0),
        ("sock.error.connect(() => {\n const serial = sock.serial;\n root.fail(serial);\n})", 1),
        ("sock.error.connect(function() { sock.connected = false; })", 1),
        ("sock.error.connect(function() { Qt.callLater(sock.finish); })", 0),
        ("Socket {\n id: s\n onError: s.connected = false\n}", 1),
        ("Socket {\n id: s\n onError: Qt.callLater(s.finish)\n}", 0),
        ("Socket {\n id: s\n onError: {\n s.connected = false;\n }\n}", 1),
        ("Socket {\n id: s\n onError: {\n Qt.callLater(s.finish);\n }\n}", 0),
        ("Io.Socket {\n id: s\n onError: s.connected = false\n}", 1),
        ("WebSocket {\n onError: s.close()\n}", 0),
        ("sock.error.connect(() => {\n const serial = take(sock);\n Qt.callLater(() => root.closed(serial));\n})", 1),
        # A non-Socket onError (PamContext, a Process) is not this rule's business.
        ("PamContext {\n onError: controller.pamError()\n}", 0),
        ("// sock.error.connect(() => sock.finish());", 0),
        # Stability audit ST-C16: a Connections object on a socket, in both ways of writing a handler.
        ("Socket {\n id: s\n}\nConnections {\n target: s\n function onError() {\n s.connected = false;\n }\n}", 1),
        ("Socket {\n id: s\n}\nConnections {\n target: s\n function onError(error) {\n Qt.callLater(s.finish);\n }\n}", 0),
        ("Socket {\n id: s\n}\nConnections {\n target: s\n onError: s.connected = false\n}", 1),
        ("Socket {\n id: s\n}\nConnections {\n target: s\n function onError() {\n const n = s.serial;\n Qt.callLater(() => root.closed(n));\n }\n}", 0),
        # A target this file does not name, or that is not a plain id, may be a socket.
        ("Connections {\n target: root.link\n function onError() {\n root.link.connected = false;\n }\n}", 1),
        ("Connections {\n target: elsewhere\n function onError() { elsewhere.connected = false; }\n}", 1),
        ("PamContext {\n id: pam\n}\nConnections {\n target: pam\n function onError() {\n controller.pamError();\n }\n}", 0),
        # Another signal of a socket may act at once.
        ("Socket {\n id: s\n}\nConnections {\n target: s\n function onConnectedChanged() {\n s.flush();\n }\n}", 0),
        # A handler inside a socket's child is not the socket's, and a socket inside another object is still one.
        ("Item {\n Socket {\n id: s\n onError: s.connected = false\n }\n}", 1),
        # The types that are sockets: by an inline component, and by another one made from it.
        ("component Query: Socket {\n}\nQuery {\n id: q\n onError: q.connected = false\n}", 1),
        ("component Query: Io.Socket {\n}\ncomponent Asked: Query {\n}\nAsked {\n id: q\n onError: q.connected = false\n}", 1),
        ("component Query: Socket {\n}\nQuery {\n id: q\n onError: Qt.callLater(q.finish)\n}", 0),
        ("component Query: Socket {\n}\nQuery {\n id: q\n}\nConnections {\n target: q\n function onError() { q.connected = false; }\n}", 1),
    ]
    failed = 0
    for source, want in cases:
        got = len(misses(source))
        ok = got == want
        failed += not ok
        print(f"{'PASS' if ok else 'FAIL'}: {source.splitlines()[0][:70]!r} -> {got} (want {want})")
    # ... and by the root object of a file of the tree, through as many files as it takes.
    tree = {
        "shell/platform/HyprQuery.qml": "import Quickshell.Io\n// A request.\nSocket {\n id: sock\n}\n",
        "shell/platform/Asked.qml": "HyprQuery {\n}\n",
        "shell/platform/Other.qml": "QtObject {\n property Socket link: Socket {}\n}\n",
        "shell/platform/Logic.js": "function f() {}\n",
    }
    sockets = socket_types(tree)
    ok = sockets == {"Socket", "HyprQuery", "Asked"}
    failed += not ok
    print(f"{'PASS' if ok else 'FAIL'}: the socket types of a tree -> {sorted(sockets)}")
    for source, want in (("HyprQuery {\n id: q\n onError: q.connected = false\n}", 1), ("Asked {\n id: q\n onError: q.finish(false)\n}", 1),
                         ("Asked {\n id: q\n onError: Qt.callLater(q.lost)\n}", 0), ("Other {\n onError: x.close()\n}", 0),
                         ("HyprQuery {\n id: q\n}\nConnections {\n target: q\n function onError() {\n q.connected = false;\n }\n}", 1)):
        got = len(misses(source, sockets))
        ok = got == want
        failed += not ok
        print(f"{'PASS' if ok else 'FAIL'}: {source.splitlines()[0][:70]!r} with the tree's types -> {got} (want {want})")
    return failed


def main():
    if "--selftest" in sys.argv:
        sys.exit(1 if selftest() else 0)
    root = Path(__file__).resolve().parents[2]
    bad = check(root)
    for line in bad:
        print(f"socket_errors: {line}: the error handler acts inside the signal; schedule it with Qt.callLater")
    print(f"socket_errors: {'FAIL' if bad else 'ok'} ({len(bad)} handler(s) act inside the signal)")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
