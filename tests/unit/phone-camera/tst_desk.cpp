// What the requests of a phone do (apps/phone-camera/src/desk.cpp, ADR-0119), without a socket.
#include "bounds.h"
#include "desk.h"

#include <gtest/gtest.h>

#include <QBuffer>
#include <QImage>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace grassfield::phonecamera;

namespace {

const QString kPhone = QStringLiteral("192.168.1.30");

struct Bench {
    QTemporaryDir folder;
    qint64 now = 0;
    QStringList log;
    QList<QByteArray> frames;
    QByteArray session;
    bool shows = true;
    PhoneDesk desk;

    explicit Bench(const QByteArray &use = "camera")
        : desk("token", "<script nonce=\"NONCE\"></script>", use, "Desk", Documents(folder.path(), "Scan"),
               {[this] { log << "opened"; }, [this](const QString &kind) { log << "joined " + kind; }, [this](const QByteArray &jpeg) { frames << jpeg; return shows; }, [this] { log << "rested"; },
                [this](int pages) { log << QStringLiteral("pages %1").arg(pages); }, [this](const QStringList &names) { log << QStringLiteral("written %1").arg(names.size()); },
                [this] { log << "left"; }},
               [this] { return now; })
    {
    }

    static Request request(const QByteArray &word, const QByteArray &type = {}, const QByteArray &session = {})
    {
        Request r;
        r.post = !word.isEmpty();
        r.target = "/token" + (word.isEmpty() ? QByteArray() : '/' + word);
        r.type = type;
        r.session = session;
        r.agent = "Mozilla/5.0 (Linux; Android 15)";
        return r;
    }
    Answer ask(const QByteArray &word, const QByteArray &body = {}, const QByteArray &type = {}, qint64 sequence = -1)
    {
        Request r = request(word, type, session);
        r.sequence = sequence;
        r.length = body.size();
        return desk.roomFor(r).bytes < body.size() ? Answer{} : desk.answer(r, body, kPhone);
    }
    void join() { session = QJsonDocument::fromJson(ask("join").body).object().value("session").toString().toLatin1(); }
};

QByteArray photo()
{
    QImage image(60, 80, QImage::Format_RGB32);
    image.fill(Qt::white);
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    image.save(&out, "jpeg");
    return out.data();
}

} // namespace

TEST(Desk, NothingWithoutTheToken)
{
    Bench bench;
    for (const char *target : {"/", "/favicon.ico", "/toke", "/tokens/join", "/x/token/join", "/token/", "/token/nothing", "/token/join/"}) {
        Request r = Bench::request("join");
        r.target = target;
        EXPECT_LT(bench.desk.roomFor(r).bytes, 0) << target;
        r.post = false;
        r.target = target == QByteArray("/token/") ? QByteArray("/") : QByteArray(target);
        EXPECT_LT(bench.desk.roomFor(r).bytes, 0) << target;
    }
    EXPECT_TRUE(bench.log.isEmpty());
}

TEST(Desk, NothingWithoutTheSession)
{
    Bench bench;
    const auto refused = [&bench](const QByteArray &session) {
        for (const char *word : {"frame", "rest", "here", "page", "finish", "clear", "leave"}) {
            const Request r = Bench::request(word, "image/jpeg", session);
            EXPECT_LT(bench.desk.roomFor(r).bytes, 0) << word;
            EXPECT_EQ(bench.desk.answer(r, "x", kPhone).status, 404) << word;
        }
    };
    refused({});
    bench.join();
    ASSERT_EQ(bench.session.size(), 32);
    refused({});
    refused("token");
    refused(bench.session.chopped(1));
    EXPECT_EQ(bench.log, QStringList({"joined android"}));
    EXPECT_TRUE(bench.frames.isEmpty());
}

TEST(Desk, ThePage)
{
    Bench bench;
    const Answer one = bench.ask({}), two = bench.ask({});
    EXPECT_EQ(one.status, 200);
    EXPECT_EQ(one.body, "<script nonce=\"" + one.nonce + "\"></script>");
    EXPECT_NE(one.nonce, two.nonce);
    EXPECT_EQ(bench.log, QStringList({"opened"}));
}

TEST(Desk, OnePhoneJoins)
{
    Bench bench;
    const QJsonObject told = QJsonDocument::fromJson(bench.ask("join").body).object();
    EXPECT_EQ(told.value("use").toString(), "camera");
    EXPECT_EQ(told.value("computer").toString(), "Desk");
    EXPECT_FALSE(bench.desk.admits("192.168.1.31"));
    EXPECT_EQ(bench.desk.answer(Bench::request("join"), {}, "192.168.1.31").status, 409);
    EXPECT_EQ(bench.ask("join").status, 409);
    bench.session = told.value("session").toString().toLatin1();
    EXPECT_EQ(bench.ask("join").status, 200);
    EXPECT_EQ(bench.log, QStringList({"joined android"}));
}

TEST(Desk, TheCamera)
{
    Bench bench;
    bench.join();
    EXPECT_EQ(bench.ask("frame", "one", "image/jpeg", 5).status, 204);
    EXPECT_EQ(bench.ask("frame", "three", "image/jpeg", 7).status, 204);
    // Late: it took the slower way.
    EXPECT_EQ(bench.ask("frame", "two", "image/jpeg", 6).status, 204);
    EXPECT_EQ(bench.frames, QList<QByteArray>({"one", "three"}));
    EXPECT_EQ(bench.ask("frame", "four", "text/html", 8).status, 404);
    EXPECT_LT(bench.ask("frame", QByteArray(limits::kFrameBytes + 1, 'x'), "image/jpeg", 9).body.size(), 1);
    EXPECT_EQ(bench.frames.size(), 2);
    // Stopped on the phone: a picture sent before that and late does not start it again.
    EXPECT_EQ(bench.ask("rest", {}, {}, 12).status, 204);
    EXPECT_EQ(bench.log.last(), "rested");
    EXPECT_EQ(bench.ask("frame", "eleven", "image/jpeg", 11).status, 204);
    EXPECT_EQ(bench.frames.size(), 2);
    // No camera here to show it in: the phone is told.
    bench.shows = false;
    EXPECT_EQ(bench.ask("frame", "thirteen", "image/jpeg", 13).status, 503);
    EXPECT_TRUE(QDir(bench.folder.path()).isEmpty());
}

TEST(Desk, ADocument)
{
    Bench bench("documents");
    bench.join();
    EXPECT_EQ(bench.ask("finish", "pdf").status, 400);
    EXPECT_EQ(bench.ask("page", photo(), "image/jpeg").status, 200);
    EXPECT_EQ(bench.ask("page", "junk", "image/jpeg").status, 422);
    EXPECT_EQ(bench.ask("page", "junk", "application/pdf").status, 422);
    EXPECT_EQ(bench.ask("page", photo(), "image/png").status, 404);
    EXPECT_EQ(bench.ask("finish", "../x").status, 400);
    EXPECT_TRUE(QDir(bench.folder.path()).isEmpty());
    EXPECT_EQ(bench.ask("finish", "pdf").status, 200);
    EXPECT_EQ(QDir(bench.folder.path()).entryList({"Scan *.pdf"}).size(), 1);
    EXPECT_EQ(bench.ask("page", photo(), "image/jpeg").status, 200);
    EXPECT_EQ(QJsonDocument::fromJson(bench.ask("clear").body).object().value("pages").toInt(-1), 0);
    EXPECT_TRUE(bench.log.contains("written 1"));
}

TEST(Desk, ItsEnd)
{
    Bench bench;
    bench.join();
    bench.now = limits::kSilentCameraMs;
    EXPECT_EQ(bench.desk.over(), "");
    EXPECT_EQ(bench.ask("here").status, 204);
    bench.now += limits::kSilentCameraMs + 1;
    EXPECT_EQ(bench.desk.over(), "silent");
    EXPECT_EQ(bench.ask("frame", "x", "image/jpeg", 1).status, 404);
    EXPECT_TRUE(bench.frames.isEmpty());

    Bench other;
    other.join();
    EXPECT_EQ(other.ask("leave").status, 204);
    EXPECT_EQ(other.log.last(), "left");
}

TEST(Desk, KindsOfPhones)
{
    EXPECT_EQ(kindOf("Mozilla/5.0 (iPhone; CPU iPhone OS 26_0 like Mac OS X)"), "iphone");
    EXPECT_EQ(kindOf("Mozilla/5.0 (Linux; Android 15; Pixel 9)"), "android");
    EXPECT_EQ(kindOf("curl"), "other");
}
