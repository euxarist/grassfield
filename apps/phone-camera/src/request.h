#pragma once

// The head of a request, as a phone's browser sends it: read strictly, before one byte of its body is (docs/specs/phone-camera.md).

#include <QByteArray>

#include <optional>

namespace grassfield::phonecamera {

struct Request {
    bool post = false;
    QByteArray target;  // the path as it was sent, "/token/word"
    QByteArray type;    // Content-Type in lower case, without its parameters
    QByteArray session; // X-Session
    QByteArray agent;   // User-Agent
    qint64 sequence = -1; // X-Sequence
    qint64 length = 0;    // Content-Length
    bool close = false;   // Connection: close
};

// `head`: the bytes up to the empty line, without it. nullopt for anything that is not a plain HTTP/1.1 GET or POST: another version, a
// header sent twice where that matters, a body of an unknown length (chunked), a folded line, a control character.
std::optional<Request> parseRequest(const QByteArray &head);

} // namespace grassfield::phonecamera
