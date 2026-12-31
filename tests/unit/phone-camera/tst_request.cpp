// The head of a request (apps/phone-camera/src/request.cpp, ADR-0119): as browsers send it, and as somebody else on the network could.
#include "bounds.h"
#include "request.h"

#include <gtest/gtest.h>

using namespace grassfield::phonecamera;

TEST(Request, OfAPhone)
{
    const auto get = parseRequest("GET /abc HTTP/1.1\r\nHost: 192.168.1.20:1764\r\nUser-Agent: Mozilla/5.0 (iPhone; CPU)\r\nAccept: text/html,*/*;q=0.8\r\nConnection: keep-alive");
    ASSERT_TRUE(get);
    EXPECT_FALSE(get->post);
    EXPECT_FALSE(get->close);
    EXPECT_EQ(get->target, "/abc");
    EXPECT_EQ(get->length, 0);
    EXPECT_EQ(get->sequence, -1);
    EXPECT_TRUE(get->agent.contains("iPhone"));

    const auto post = parseRequest("POST /abc/frame HTTP/1.1\r\nhost:x\r\nCONTENT-LENGTH: 1200\r\nContent-Type: Image/JPEG; q=1\r\nX-Session:  word \r\nX-Sequence: 42\r\nConnection: Close");
    ASSERT_TRUE(post);
    EXPECT_TRUE(post->post);
    EXPECT_TRUE(post->close);
    EXPECT_EQ(post->type, "image/jpeg");
    EXPECT_EQ(post->session, "word");
    EXPECT_EQ(post->sequence, 42);
    EXPECT_EQ(post->length, 1200);
}

TEST(Request, WhatIsNoneOfOurs)
{
    const QByteArray ok = "\r\nHost: x\r\nContent-Length: 1";
    ASSERT_TRUE(parseRequest("POST /a HTTP/1.1" + ok));
    for (const QByteArray first : {"", "POST", "POST /a", "POST /a HTTP/1.0", "POST /a HTTP/2", "POST  /a HTTP/1.1", "POST /a HTTP/1.1 ", "post /a HTTP/1.1", "PUT /a HTTP/1.1",
                                    "OPTIONS * HTTP/1.1", "CONNECT x:1 HTTP/1.1", "POST http://x/a HTTP/1.1", "POST a HTTP/1.1"})
        EXPECT_FALSE(parseRequest(first + ok)) << first.toStdString();
    EXPECT_FALSE(parseRequest("POST /" + QByteArray(300, 'a') + " HTTP/1.1" + ok));
    EXPECT_FALSE(parseRequest(QByteArray("POST /a\0b HTTP/1.1", 18) + ok));
}

TEST(Request, HostileHeaders)
{
    const QByteArray get = "GET /a HTTP/1.1\r\nHost: x", post = "POST /a HTTP/1.1\r\nHost: x";
    ASSERT_TRUE(parseRequest(get));
    // No host, two of them.
    EXPECT_FALSE(parseRequest("GET /a HTTP/1.1"));
    EXPECT_FALSE(parseRequest(get + "\r\nHost: y"));
    // A length that is missing, sent twice, signed, too long, or no number; one on a GET.
    EXPECT_FALSE(parseRequest(post));
    EXPECT_FALSE(parseRequest(post + "\r\nContent-Length: 1\r\nContent-Length: 1"));
    for (const char *length : {"", "-1", "+1", "0x10", "1 2", "1,1", "99999999999", "1e3"})
        EXPECT_FALSE(parseRequest(post + "\r\nContent-Length: " + length)) << length;
    EXPECT_FALSE(parseRequest(get + "\r\nContent-Length: 5"));
    // A body without a length known, another protocol, a question before the body.
    EXPECT_FALSE(parseRequest(post + "\r\nContent-Length: 1\r\nTransfer-Encoding: chunked"));
    EXPECT_FALSE(parseRequest(get + "\r\nUpgrade: websocket"));
    EXPECT_FALSE(parseRequest(post + "\r\nContent-Length: 1\r\nExpect: 100-continue"));
    // Two sessions, a session without end, a folded line, a name with a space, a bare line feed, no colon.
    EXPECT_FALSE(parseRequest(get + "\r\nX-Session: a\r\nX-Session: b"));
    EXPECT_FALSE(parseRequest(get + "\r\nX-Session: " + QByteArray(200, 'a')));
    EXPECT_FALSE(parseRequest(get + "\r\nX-Sequence: -4"));
    EXPECT_FALSE(parseRequest(get + "\r\n folded"));
    EXPECT_FALSE(parseRequest(get + "\r\nX-Session : a"));
    EXPECT_FALSE(parseRequest(get + "\nX-Session: a"));
    EXPECT_FALSE(parseRequest(get + "\r\nword"));
    EXPECT_FALSE(parseRequest(get + "\r\n: a"));
    EXPECT_FALSE(parseRequest(get + "\r\n"));
}

TEST(Request, Bounds)
{
    QByteArray many = "GET /a HTTP/1.1\r\nHost: x";
    for (int i = 0; i < limits::kHeaders; ++i)
        many += "\r\nA: b";
    EXPECT_FALSE(parseRequest(many));
    EXPECT_FALSE(parseRequest("GET /a HTTP/1.1\r\nHost: x\r\nA: " + QByteArray(limits::kHead, 'a')));
}

// Every beginning of a good head, and every one with a byte changed: nothing falls, and no length is ever out of its range.
TEST(Request, AnyBytes)
{
    const QByteArray good = "POST /abc/frame HTTP/1.1\r\nHost: x\r\nContent-Length: 1200\r\nX-Session: word\r\nX-Sequence: 42";
    for (qsizetype i = 0; i <= good.size(); ++i) {
        parseRequest(good.first(i));
        for (int c = 0; i < good.size() && c < 256; c += 3) {
            QByteArray other = good;
            other[i] = char(c);
            const auto read = parseRequest(other);
            if (read) {
                EXPECT_GE(read->length, 0);
                EXPECT_LE(read->length, 9999999999);
            }
        }
    }
}
