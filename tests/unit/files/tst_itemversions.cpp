// Files' door to the backups (apps/files/src/itemversions.h, ADR-0104; docs/specs/files.md "Previous versions") over a fake
// grassfield-backup that writes down its arguments and its standard input: the exact calls, what Files adds to the answers, a request
// that is dropped, and a restore that goes on without a window. The real program: tests/integration/backup.sh.
// Part of files-kio-tests (its main makes the scratch home).
#include "itemversions.h"
#include "runmode.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>

#include <gtest/gtest.h>

#include <functional>
#include <memory>

namespace
{
bool until(const std::function<bool()> &done, int ms = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(2);
    }
    return done();
}

class ItemVersionsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE(m_dir.isValid());
        m_versions = std::make_unique<ItemVersions>();
        QObject::connect(m_versions.get(), &ItemVersions::answered, m_versions.get(), [this](int id, const QVariantMap &answer) { m_answers.insert(id, answer); });
        m_versions->setTool(path("tool"));
    }
    void TearDown() override { QFile::remove(grassfield::apps::runmode::stateDir() + QStringLiteral("/backup.json")); }

    QString path(const char *name) const { return m_dir.filePath(QLatin1String(name)); }
    QByteArray read(const char *name) const
    {
        QFile f(path(name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    static void write(const QString &file, const QByteArray &text)
    {
        QFile f(file);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly)) << qPrintable(file);
        f.write(text);
    }
    // The program: writes down what it gets, runs `body`, answers with the file "answer".
    void tool(const QByteArray &answer, const QByteArray &body = QByteArray())
    {
        const QByteArray d = QFile::encodeName(m_dir.path());
        write(path("answer"), answer);
        write(path("tool"), "#!/bin/sh\nfor a in \"$@\"; do echo \"$a\" >> '" + d + "/args'; done\ncat > '" + d + "/stdin'\n" + body + "\ncat '" + d + "/answer'\n");
        ASSERT_TRUE(QFile::setPermissions(path("tool"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }
    QVariantMap wait(int id)
    {
        EXPECT_GT(id, 0);
        EXPECT_FALSE(m_answers.contains(id)) << "never before the caller has the number";
        EXPECT_TRUE(until([&] { return m_answers.contains(id); }));
        return m_answers.value(id);
    }

    QTemporaryDir m_dir;
    std::unique_ptr<ItemVersions> m_versions;
    QHash<int, QVariantMap> m_answers;
};
} // namespace

TEST_F(ItemVersionsTest, ShownOnlyOnceABackupIsSetUp)
{
    const QString state = grassfield::apps::runmode::stateDir() + QStringLiteral("/backup.json");
    QDir().mkpath(QFileInfo(state).path());
    tool("{}");
    EXPECT_FALSE(m_versions->available()) << "nothing set up";
    write(state, "{\"version\":1,\"destinations\":[]}");
    EXPECT_FALSE(m_versions->available()) << "no place";
    write(state, "not json");
    EXPECT_FALSE(m_versions->available());
    write(state, "{\"version\":1,\"destinations\":[{\"id\":\"0a1b2c3d\"}]}");
    EXPECT_TRUE(m_versions->available());
    m_versions->setTool(path("gone"));
    EXPECT_FALSE(m_versions->available()) << "no program";
}

TEST_F(ItemVersionsTest, OnlyTheHomeFolderOfThisComputer)
{
    const QString home = QDir::homePath();
    EXPECT_EQ(m_versions->pathOf(QUrl::fromLocalFile(home + QStringLiteral("/a b/ü#%.txt"))), home + QStringLiteral("/a b/ü#%.txt"));
    EXPECT_EQ(m_versions->pathOf(QUrl::fromLocalFile(home + QStringLiteral("/a/"))), home + QStringLiteral("/a"));
    EXPECT_EQ(m_versions->pathOf(QUrl::fromLocalFile(home)), home);
    for (const QUrl &url : {QUrl::fromLocalFile(QStringLiteral("/etc/hosts")), QUrl::fromLocalFile(home + QStringLiteral("-other/x")), QUrl::fromLocalFile(home + QStringLiteral("/../x")),
                            QUrl(QStringLiteral("trash:/x")), QUrl(QStringLiteral("sftp://host") + home + QStringLiteral("/x")), QUrl()})
        EXPECT_EQ(m_versions->pathOf(url), QString()) << qPrintable(url.toString());
    EXPECT_EQ(m_versions->pathOf(m_versions->urlOf(home + QStringLiteral("/50%.txt"))), home + QStringLiteral("/50%.txt"));
}

TEST_F(ItemVersionsTest, AVersionThatIsTheFileNowIsSaid)
{
    const QString file = path("it's -n.txt");
    write(file, "hello");
    const qint64 now = QFileInfo(file).lastModified().toMSecsSinceEpoch();
    const QByteArray stamp = QByteArray::number(now);
    tool("{\"ok\":true,\"path\":\"/x\",\"destinations\":[],\"versions\":[{\"type\":\"file\",\"size\":5,\"modified\":" + stamp + "},{\"type\":\"file\",\"size\":4,\"modified\":" + stamp
         + "},{\"type\":\"file\",\"size\":5,\"modified\":1000}]}");
    const QVariantMap answer = wait(m_versions->versions(file));
    EXPECT_EQ(read("args"), "versions\n" + QFile::encodeName(file) + "\n");
    EXPECT_EQ(read("stdin"), "");
    const QVariantList versions = answer.value(QStringLiteral("versions")).toList();
    ASSERT_EQ(versions.size(), 3);
    EXPECT_TRUE(versions.at(0).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_FALSE(versions.at(1).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_FALSE(versions.at(2).toMap().value(QStringLiteral("current")).toBool());
    EXPECT_EQ(m_versions->versions(QStringLiteral("relative")), 0);
}

TEST_F(ItemVersionsTest, AFoldersItemsFoldersFirstAndWhatIsGone)
{
    write(path("file10.txt"), "x");
    ASSERT_TRUE(QFile::link(QStringLiteral("/nowhere"), path("link")));
    tool("{\"ok\":true,\"items\":[{\"name\":\"file10.txt\",\"type\":\"file\"},{\"name\":\"File2.png\",\"type\":\"file\"},{\"name\":\"link\",\"type\":\"symlink\"},{\"name\":\"zoo\",\"type\":\"dir\"}]}");
    const QVariantMap answer = wait(m_versions->contents(QStringLiteral("d"), QStringLiteral("abcdef12"), QStringLiteral("/old/f"), m_dir.path()));
    EXPECT_EQ(read("args"), "list\nd\nabcdef12\n/old/f\n");
    QStringList names;
    QStringList gone;
    const QVariantList items = answer.value(QStringLiteral("items")).toList();
    for (const QVariant &v : items) {
        names << v.toMap().value(QStringLiteral("name")).toString();
        if (v.toMap().value(QStringLiteral("missing")).toBool())
            gone << names.last();
    }
    EXPECT_EQ(names, (QStringList{QStringLiteral("zoo"), QStringLiteral("File2.png"), QStringLiteral("file10.txt"), QStringLiteral("link")}));
    EXPECT_EQ(gone, (QStringList{QStringLiteral("zoo"), QStringLiteral("File2.png")})) << "a link to nothing is there";
    EXPECT_TRUE(items.at(0).toMap().value(QStringLiteral("folder")).toBool());
    EXPECT_EQ(items.at(0).toMap().value(QStringLiteral("icon")).toString(), QStringLiteral("folder"));
    EXPECT_EQ(items.at(1).toMap().value(QStringLiteral("icon")).toString(), QStringLiteral("image-png"));
}

TEST_F(ItemVersionsTest, ARestoreGoesThroughTheStandardInput)
{
    tool("{\"ok\":false,\"reason\":\"trash\"}", "echo secret-free >&2");
    const QVariantMap request{{QStringLiteral("destination"), QStringLiteral("d")}, {QStringLiteral("target"), QStringLiteral("/home/x/ü.txt")}, {QStringLiteral("mode"), QStringLiteral("replace")}};
    const QVariantMap answer = wait(m_versions->put(request));
    EXPECT_EQ(answer.value(QStringLiteral("reason")).toString(), QStringLiteral("trash")) << "the program's reason, whatever its exit status";
    EXPECT_EQ(read("args"), "put\n");
    EXPECT_EQ(QJsonDocument::fromJson(read("stdin")).object().toVariantMap(), request);
    EXPECT_EQ(m_versions->put({}), 0);
}

TEST_F(ItemVersionsTest, AProgramThatIsNotThereOrSaysNothing)
{
    m_versions->setTool(path("gone"));
    EXPECT_EQ(wait(m_versions->versions(QStringLiteral("/x"))).value(QStringLiteral("reason")).toString(), QStringLiteral("program"));
    tool("oops");
    m_versions->setTool(path("tool"));
    EXPECT_EQ(wait(m_versions->versions(QStringLiteral("/x"))).value(QStringLiteral("reason")).toString(), QStringLiteral("failed"));
}

// No picture is asked for what is no file; a file without a thumbnailer answers too (the type's icon stays).
TEST_F(ItemVersionsTest, APictureOnlyOfAFile)
{
    EXPECT_EQ(m_versions->picture(path("gone")), 0);
    EXPECT_EQ(m_versions->picture(m_dir.path()), 0);
    ASSERT_TRUE(QFile::link(QStringLiteral("/etc/hosts"), path("link")));
    EXPECT_EQ(m_versions->picture(path("link")), 0);
    write(path("blob.unknown-type"), QByteArray(64, '\0'));
    EXPECT_FALSE(wait(m_versions->picture(path("blob.unknown-type"))).value(QStringLiteral("ok")).toBool());
}

TEST_F(ItemVersionsTest, WhatNobodyWaitsForIsEndedButARestoreIsNot)
{
    const QByteArray d = QFile::encodeName(m_dir.path());
    tool("{\"ok\":true}", "echo $$ > '" + d + "/pid'\ntrap 'echo ended > \"" + d + "/ended\"; exit 1' TERM\nn=0; while [ $n -lt 100 ]; do sleep 0.05; n=$((n+1)); done");
    const int id = m_versions->take(QStringLiteral("d"), QStringLiteral("abcdef12"), QStringLiteral("/old/f"));
    ASSERT_TRUE(until([&] { return !read("pid").isEmpty(); }));
    m_versions->cancel(id);
    EXPECT_TRUE(until([&] { return read("ended") == "ended\n"; })) << "asked to stop, not killed";
    EXPECT_FALSE(m_answers.contains(id));
    // Dropped before it started: it never runs.
    QFile::remove(path("args"));
    m_versions->cancel(m_versions->versions(QStringLiteral("/x")));
    until([] { return false; }, 200);
    EXPECT_EQ(read("args"), "");
    m_versions->cancel(12345);

    // A restore: a cancel leaves it alone, and Files that quits too.
    tool("{\"ok\":true}", "sleep 0.4\necho done > '" + d + "/restored'");
    const int put = m_versions->put({{QStringLiteral("mode"), QStringLiteral("beside")}});
    ASSERT_TRUE(until([&] { return read("args").startsWith("put"); }));
    m_versions->cancel(put);
    EXPECT_TRUE(until([&] { return m_answers.contains(put); }));
    QFile::remove(path("args"));
    QFile::remove(path("restored"));
    m_versions->put({{QStringLiteral("mode"), QStringLiteral("beside")}});
    ASSERT_TRUE(until([&] { return read("args").startsWith("put"); }));
    m_versions.reset();
    EXPECT_TRUE(until([&] { return read("restored") == "done\n"; }));
}
