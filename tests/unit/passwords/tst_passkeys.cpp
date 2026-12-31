// The passkeys' part of Grassfield Passwords against a pretend grassfield-passkeys (docs/specs/passkeys.md, "The commands"): what it is asked, what its
// answers become, and that a program that says too much, too late or nothing does no harm.
#include "fakevault.h"
#include "passkeys.h"
#include "passwordsapp.h"
#include "tool.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstdio>

using namespace passwords;

namespace {

bool until(const std::function<bool()> &done, int ms = 10000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
}

} // namespace

class PasskeysTest : public testing::Test
{
protected:
    // The program: what it is called with goes to a file, and the rest is the case of the test. A new one takes the place of the one before and never its
    // content: nobody waits for a status, a run of it may be starting still, and the kernel lets nobody write in a file that is being started.
    void program(const char *cases)
    {
        QFile file(path() + s(".new"));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate)) << qPrintable(file.errorString());
        file.write("#!/usr/bin/bash\necho \"$*\" >>'" + dir.filePath(s("asked")).toUtf8() + "'\ncase $1 in\n" + cases + "\nesac\n");
        ASSERT_TRUE(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        file.close();
        ASSERT_EQ(::rename(qPrintable(file.fileName()), qPrintable(path())), 0);
    }
    QString path() const { return dir.filePath(s("grassfield-passkeys")); }
    QStringList asked() const
    {
        QFile file(dir.filePath(s("asked")));
        if (!file.open(QIODevice::ReadOnly))
            return {};
        QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        lines.sort();
        return lines;
    }
    std::unique_ptr<Passkeys> make()
    {
        auto out = std::make_unique<Passkeys>(path());
        out->dateText = [](qint64 seconds) { return QStringLiteral("day %1").arg(seconds); };
        QObject::connect(out.get(), &Passkeys::failed, [this](const QString &message) { said.append(message); });
        QObject::connect(out.get(), &Passkeys::told, [this](const QString &message) { said.append(message); });
        return out;
    }

    QTemporaryDir dir;
    QStringList said;
};

TEST_F(PasskeysTest, TheListAndTheSwitch)
{
    program("--status) echo '{\"state\":\"done\",\"on\":false,\"running\":false,\"device\":false}';;\n"
            "--on) echo '{\"state\":\"done\",\"on\":true,\"running\":true,\"device\":false}';;\n"
            "--off) echo '{\"state\":\"done\",\"on\":false,\"running\":false,\"device\":false}';;\n"
            "--list) echo '{\"state\":\"done\",\"passkeys\":[{\"id\":\"AbC-_9\",\"site\":\"example.org\",\"account\":\"ewa@example.org (Ewa)\",\"name\":\"\",\"created\":1767090000},"
            "{\"id\":\"second\",\"site\":\"shop.example\",\"account\":\"\",\"name\":\"\",\"created\":0},{\"id\":\"--on\",\"site\":\"bad\"},{\"id\":\"a b\",\"site\":\"bad\"},"
            "{\"id\":\"turned\",\"site\":\"evil\\u202e.example\\n\",\"account\":\"a\\tb\"}]}';;");
    const auto keys = make();
    // Nothing runs before the part is opened.
    EXPECT_EQ(keys->state(), s("opening"));
    EXPECT_FALSE(keys->known());
    until([] { return false; }, 50);
    EXPECT_TRUE(asked().isEmpty());

    keys->refresh();
    ASSERT_TRUE(until([&] { return keys->state() == s("ready") && keys->known(); }));
    EXPECT_EQ(asked(), (QStringList{s("--list"), s("--status")}));
    EXPECT_FALSE(keys->on());
    // An identifier that could be read as an order, or is none, is no passkey.
    ASSERT_EQ(keys->total(), 3);
    const QVariantMap row = keys->entries()->at(0);
    EXPECT_EQ(row.value(s("title")).toString(), s("example.org"));
    EXPECT_EQ(row.value(s("user")).toString(), s("ewa@example.org (Ewa)"));
    EXPECT_EQ(keys->entries()->at(2).value(s("title")).toString(), s("evil.example"));
    EXPECT_EQ(keys->entries()->at(2).value(s("user")).toString(), s("ab"));
    keys->setCurrent(s("AbC-_9"));
    EXPECT_EQ(keys->entry(), (QVariantMap{{s("key"), s("AbC-_9")}, {s("site"), s("example.org")}, {s("account"), s("ewa@example.org (Ewa)")}, {s("added"), s("day 1767090000")}}));
    keys->setQuery(s("SHOP"));
    EXPECT_EQ(keys->entries()->count(), 1);
    EXPECT_FALSE(keys->entry().isEmpty()) << "the one chosen stays while the list is searched";
    keys->setQuery(QString());
    keys->setCurrent(s("nobody"));
    EXPECT_TRUE(keys->entry().isEmpty());

    keys->turn(true);
    EXPECT_TRUE(keys->busy());
    keys->turn(false); // (one at a time)
    ASSERT_TRUE(until([&] { return !keys->busy(); }));
    EXPECT_TRUE(keys->on());
    EXPECT_FALSE(keys->broken());
    keys->turn(false);
    ASSERT_TRUE(until([&] { return !keys->busy(); }));
    EXPECT_FALSE(keys->on());
    EXPECT_EQ(asked(), (QStringList{s("--list"), s("--off"), s("--on"), s("--status")}));
    EXPECT_TRUE(said.isEmpty());
}

TEST_F(PasskeysTest, RemoveSaysWhatCameOfIt)
{
    const auto list = [](const char *end) {
        return QByteArray("--list) echo '{\"state\":\"done\",\"passkeys\":[{\"id\":\"one\",\"site\":\"example.org\",\"account\":\"ewa\",\"created\":1}]}';;\n--forget) ") + end + ";;";
    };
    std::unique_ptr<Passkeys> keys;
    for (const auto &[end, kept, words] : std::initializer_list<std::tuple<const char *, bool, const char *>>{{"echo '{\"state\":\"locked\"}'; exit 5", true, "The Vault is locked."},
                                                                                                                {"echo '{\"state\":\"failed\"}'; exit 1", true, "The passkey could not be removed."},
                                                                                                                {"echo '{\"state\":\"done\"}'; sed -i 's/{\"id\".*1}//' \"$0\"", false, "Passkey removed."}}) {
        program(list(end).constData());
        // (another one for each case, which knows nothing yet: what it is asked is over once it knows both)
        keys = make();
        keys->refresh();
        ASSERT_TRUE(until([&] { return keys->state() == s("ready") && keys->known(); }));
        ASSERT_EQ(keys->total(), 1);
        keys->setCurrent(s("one"));
        said.clear();
        QFile::remove(dir.filePath(s("asked")));
        keys->forget();
        EXPECT_TRUE(keys->busy());
        ASSERT_TRUE(until([&] { return !said.isEmpty(); }));
        EXPECT_EQ(said, QStringList{s(words)});
        EXPECT_TRUE(asked().contains(s("--forget one")));
        ASSERT_TRUE(until([&] { return asked().contains(s("--list")) && keys->total() == (kept ? 1 : 0); }));
        EXPECT_EQ(keys->current().isEmpty(), !kept);
    }
    QFile::remove(dir.filePath(s("asked")));
    keys->forget(); // nothing is chosen
    until([] { return false; }, 50);
    EXPECT_TRUE(asked().isEmpty());
}

TEST_F(PasskeysTest, WhatGoesWrongIsAState)
{
    const auto keys = make();
    // It is not there.
    keys->refresh();
    ASSERT_TRUE(until([&] { return keys->state() == s("failed"); }));
    EXPECT_FALSE(keys->known());
    // The Vault is locked: nothing is listed.
    program("--status) echo '{\"state\":\"done\",\"on\":true,\"running\":false,\"device\":false}';;\n--list) echo '{\"state\":\"locked\",\"passkeys\":[]}'; exit 5;;\n--off) exit 1;;");
    keys->refresh();
    ASSERT_TRUE(until([&] { return keys->state() == s("locked") && keys->known(); }));
    EXPECT_TRUE(keys->on());
    EXPECT_TRUE(keys->broken());
    // The switch goes back to what is.
    keys->turn(false);
    ASSERT_TRUE(until([&] { return !keys->busy(); }));
    EXPECT_EQ(said.size(), 1);
    EXPECT_TRUE(keys->on());
    // Too much, nothing that is JSON, and too slow.
    program("--list) head -c 3000000 /dev/zero;;");
    keys->refresh();
    ASSERT_TRUE(until([&] { return keys->state() == s("failed"); }));
    program("--list) echo nothing;;");
    keys->refresh();
    ASSERT_TRUE(until([&] { return keys->state() == s("ready"); }));
    EXPECT_EQ(keys->total(), 0);
    program("--list) sleep 30;;");
    keys->readMs = 200;
    keys->refresh();
    ASSERT_TRUE(until([&] { return keys->state() == s("failed"); }, 5000));
}

TEST_F(PasskeysTest, AnAnswerComesOnce)
{
    program("quick) echo a;;\nslow) sleep 30;;\nloud) head -c 3000000 /dev/zero; sleep 30;;");
    QObject owner;
    QStringList answers;
    for (const char *one : {"quick", "slow", "loud"})
        runTool(&owner, path(), {s(one)}, 1500, [&, one](int code, const QByteArray &output) { answers.append(s(one) + QStringLiteral(" %1 %2").arg(code).arg(output.size())); });
    runTool(&owner, s("/nowhere/at/all"), {}, 1500, [&](int code, const QByteArray &) { answers.append(s("none ") + QString::number(code)); });
    EXPECT_TRUE(answers.isEmpty()) << "never from inside the call";
    until([] { return false; }, 2500);
    answers.sort();
    EXPECT_EQ(answers, (QStringList{s("loud -1 0"), s("none -1"), s("quick 0 2"), s("slow -1 0")}));
}

// The window closes while a program runs: it is stopped, and nobody hears of it.
TEST_F(PasskeysTest, NoAnswerWithoutItsOwner)
{
    const QString pid = dir.filePath(s("pid"));
    program(QByteArray("slow) echo $$ >'" + pid.toUtf8() + "'; exec sleep 30;;").constData());
    auto owner = std::make_unique<QObject>();
    int answers = 0;
    runTool(owner.get(), path(), {s("slow")}, 20000, [&](int, const QByteArray &) { ++answers; });
    ASSERT_TRUE(until([&] { return QFileInfo(pid).size() > 0; }));
    owner.reset();
    EXPECT_EQ(answers, 0);
    QFile in(pid);
    ASSERT_TRUE(in.open(QIODevice::ReadOnly));
    EXPECT_FALSE(QFileInfo::exists(s("/proc/") + QString::fromLatin1(in.readAll().trimmed()))) << "it does not go on without the window";
}
