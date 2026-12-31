// The one-time codes in the window's backend (docs/specs/passwords.md section "One-time codes"; ADR-0121): no key is read without the person's answer, the setup key
// has a question of its own, the digits follow the clock and leave with the keyboard, and a code goes where its login goes.
#include "fakeconfirmation.h"
#include "fakevault.h"
#include "passwordsapp.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QTemporaryDir>

#include <gtest/gtest.h>
#include <memory>

using namespace passwords;
using Answer = Confirmation::Answer;
using What = Confirmation::What;

namespace {
const char kKey[] = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"; // the one of RFC 6238
const char kKept[] = "otpauth://totp/Mail:old?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer=Mail";
} // namespace

class CodesTest : public testing::Test
{
protected:
    void SetUp() override
    {
        QGuiApplication::clipboard()->setText(s("before"));
        mail = vault.login("https://mail.example", "ana", "gT7-qLm9pXe2");
        shop = vault.login("https://shop.example", "ana", "vR2-wNk8tYb4");
        code = vault.keep(codeAttributes(QString(), s("https://mail.example"), s("ana")), kKept);
        alone = vault.keep(codeAttributes(s("Forge"), s("ana@example.org")), "otpauth://totp/Forge:ana%40example.org?secret=JBSWY3DPEHPK3PXPJBSWY3DP&issuer=Forge&digits=8&period=60");
        app = std::make_unique<PasswordsApp>(&vault, &confirmation);
        codes = app->codes();
        codes->clock = [this] { return now; };
        QObject::connect(app.get(), &PasswordsApp::failed, [this](const QString &message) { said.append(message); });
        QObject::connect(app.get(), &PasswordsApp::told, [this](const QString &message) { said.append(message); });
        QObject::connect(app.get(), &PasswordsApp::codeKept, [this](bool file) { kept.append(file); });
        QObject::connect(codes, &Codes::drafted, [this] { ++drafted; });
        QObject::connect(codes, &Codes::refused, [this](const QString &message) { said.append(message); });
        QObject::connect(codes, &Codes::ticked, [this] { ++ticks; });
        app->setFront(true);
        settle();
        ASSERT_EQ(app->state(), s("ready"));
        vault.log.clear();
    }
    static void settle()
    {
        for (int i = 0; i < 50; ++i)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
    }
    static bool until(const std::function<bool()> &done)
    {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < 10000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        return done();
    }
    void answer(Answer what)
    {
        app->setFront(false);
        confirmation.answer(what);
        app->setFront(true);
        settle();
    }
    void sessionLock(bool locked)
    {
        QMetaObject::invokeMethod(app.get(), "onSessionChanged", Q_ARG(QString, s("org.freedesktop.login1.Session")), Q_ARG(QVariantMap, (QVariantMap{{s("LockedHint"), locked}})));
    }
    // What the Vault keeps under these names, "" when nothing.
    QByteArray at(const Attributes &attributes) const
    {
        for (const auto &one : vault.kept)
            if (one.item.attributes == attributes)
                return one.secret;
        return {};
    }
    QStringList titles() const
    {
        QStringList out;
        for (int i = 0; i < app->entries()->count(); ++i)
            out.append(app->entries()->at(i).value(s("title")).toString());
        return out;
    }
    static QString clipboard() { return QGuiApplication::clipboard()->text(); }

    FakeVault vault;
    FakeConfirmation confirmation;
    std::unique_ptr<PasswordsApp> app;
    Codes *codes = nullptr;
    QStringList said;
    QList<bool> kept;
    QString mail, shop, code, alone;
    qint64 now = 59 * 1000;
    int drafted = 0, ticks = 0;
};

// The items ------------------------------------------------------------------------------------------

TEST_F(CodesTest, TheItemIsNoneOfALoginsOwn)
{
    const Attributes of = codeAttributes(s("work"), s("https://mail.example"), s("ana"));
    EXPECT_EQ(of.keys(), (QStringList{s("profile"), s("site"), s("user"), s("xdg:schema")}));
    EXPECT_EQ(of.value(s("xdg:schema")), s("org.grassfield.OneTimeCode"));
    // Sanaga asks for application=sanaga; the synchronisation, for what searches() says.
    for (const Attributes &search : searches())
        for (const Attributes &item : {of, codeAttributes(s("Forge"), s("ana"))})
            EXPECT_FALSE(std::all_of(search.keyBegin(), search.keyEnd(), [&](const QString &key) { return item.value(key) == search.value(key); }));
    EXPECT_EQ(codeLabel(of), s("Grassfield one-time code : https://mail.example (ana)"));
    EXPECT_EQ(codeLabel(codeAttributes(s("Forge"), s("ana"))), s("Grassfield one-time code : Forge (ana)"));
}

TEST_F(CodesTest, ACodeIsWithItsLoginOrStandsAlone)
{
    EXPECT_EQ(titles(), (QStringList{s("mail.example"), s("shop.example"), s("Forge")}));
    EXPECT_EQ(codes->count(), 2);
    EXPECT_TRUE(app->entries()->at(0).value(s("code")).toBool());
    EXPECT_FALSE(app->entries()->at(1).value(s("code")).toBool());
    EXPECT_EQ(app->entries()->at(2).value(s("kind")), s("code"));
    EXPECT_TRUE(app->entries()->at(2).value(s("first")).toBool());
    for (int i = 0; i < 3; ++i)
        EXPECT_FALSE(QVariant(app->entries()->at(i)).toMap().values().contains(QVariant(s(kKept))));
    app->setQuery(s("forge"));
    EXPECT_EQ(titles(), QStringList{s("Forge")});
    app->setQuery(s("ana@exa"));
    EXPECT_EQ(titles(), QStringList{s("Forge")});
    app->setQuery({});

    // The browser, or the synchronisation, took the login: its code is there by itself, under the name of its site.
    vault.kept.remove(mail);
    app->refresh();
    settle();
    EXPECT_EQ(titles(), (QStringList{s("shop.example"), s("Forge"), s("mail.example")}));
    EXPECT_EQ(app->entries()->at(2).value(s("kind")), s("code"));
    EXPECT_EQ(at(codeAttributes({}, s("https://mail.example"), s("ana"))), kKept);
    // And with it again when the login is back; that of another profile is another login.
    vault.login("https://mail.example", "ana", "back", "work");
    app->refresh();
    settle();
    EXPECT_EQ(titles().size(), 4);
    vault.login("https://mail.example", "ana", "back");
    app->refresh();
    settle();
    EXPECT_EQ(titles(), (QStringList{s("mail.example"), s("mail.example"), s("shop.example"), s("Forge")}));
    EXPECT_TRUE(vault.log.isEmpty()) << "nothing is read or written for a list";
}

// The digits -----------------------------------------------------------------------------------------

TEST_F(CodesTest, TheDigitsFollowTheClock)
{
    app->setCurrent(mail);
    codes->reveal();
    EXPECT_EQ(confirmation.what, What::Passwords);
    settle();
    EXPECT_TRUE(vault.log.isEmpty()) << "before the answer";
    answer(Answer::Granted);
    EXPECT_EQ(vault.log, QStringList{s("read ") + code});
    EXPECT_EQ(codes->shown(), s("287082"));
    EXPECT_EQ(codes->left(), 1);
    EXPECT_EQ(codes->period(), 30);
    EXPECT_EQ(codes->draftDigits(), QString());
    // The next one, at its second.
    now = 60 * 1000 - 5;
    codes->setFront(false);
    codes->setFront(true);
    EXPECT_EQ(codes->shown(), QString()) << "the keyboard left";
    codes->reveal();
    answer(Answer::Granted);
    EXPECT_EQ(codes->shown(), s("287082"));
    now = 60 * 1000;
    EXPECT_TRUE(until([this] { return codes->shown() == s("359152"); }));
    EXPECT_EQ(codes->left(), 30);
    codes->conceal();
    const int before = ticks;
    EXPECT_EQ(codes->shown(), QString());
    // (nothing runs while nothing shows)
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 1200)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    EXPECT_EQ(ticks, before);
}

TEST_F(CodesTest, ACodeLeavesAsAPasswordDoes)
{
    app->setCurrent(mail);
    const auto show = [this] {
        codes->reveal();
        answer(Answer::Granted);
        return codes->shown() == s("287082");
    };
    codes->shownMs = 50;
    ASSERT_TRUE(show());
    EXPECT_TRUE(until([this] { return codes->shown().isEmpty(); }));
    codes->shownMs = Codes::kShownMs;
    ASSERT_TRUE(show());
    app->setFront(false);
    EXPECT_EQ(codes->shown(), QString());
    app->setFront(true);
    EXPECT_EQ(codes->shown(), QString());
    ASSERT_TRUE(show());
    app->setCurrent(shop);
    EXPECT_EQ(codes->shown(), QString());
    app->setCurrent(mail);
    ASSERT_TRUE(show());
    sessionLock(true);
    EXPECT_EQ(codes->shown(), QString());

    // An answer that comes late: the person chose another one, or closed it, or left.
    const QList<std::function<void()>> meanwhile{[this] { app->setCurrent(shop); }, [this] { codes->conceal(); }, [this] { app->setFront(false); }, [this] { sessionLock(true); }};
    for (const auto &one : meanwhile) {
        app->setFront(true);
        app->setCurrent(mail);
        vault.slow = true;
        codes->reveal();
        answer(Answer::Granted);
        ASSERT_TRUE(vault.held);
        one();
        std::exchange(vault.held, nullptr)();
        vault.slow = false;
        settle();
        EXPECT_EQ(codes->shown(), QString());
    }
}

TEST_F(CodesTest, CopiedAsAPasswordIs)
{
    app->setCurrent(mail);
    codes->copy();
    EXPECT_EQ(confirmation.what, What::Passwords);
    answer(Answer::Granted);
    EXPECT_EQ(clipboard(), s("287082"));
    EXPECT_EQ(QGuiApplication::clipboard()->mimeData()->data(s("x-kde-passwordManagerHint")), QByteArray("secret"));
    EXPECT_EQ(said, QStringList{s("Code copied. It leaves the clipboard in one minute.")});
    EXPECT_EQ(codes->shown(), QString());
    sessionLock(true);
    EXPECT_NE(clipboard(), s("287082"));

    // One that stands alone has its own form; its account is copied without a question.
    sessionLock(false);
    app->setCurrent(alone);
    codes->copy();
    answer(Answer::Granted);
    EXPECT_EQ(clipboard().size(), 8);
    const int asked = confirmation.asked;
    app->copyUser();
    EXPECT_EQ(clipboard(), s("ana@example.org"));
    EXPECT_EQ(said.last(), s("Account copied."));
    EXPECT_EQ(confirmation.asked, asked);

    // A login without a code asks nothing.
    app->setCurrent(shop);
    codes->reveal();
    codes->copy();
    codes->showSetup();
    EXPECT_EQ(confirmation.asked, asked);
}

TEST_F(CodesTest, AKeyThatCannotBeRead)
{
    vault.kept[code].secret = "otpauth://hotp/x?secret=GEZDGNBVGY3TQOJQ";
    app->setCurrent(mail);
    codes->reveal();
    answer(Answer::Granted);
    EXPECT_EQ(codes->shown(), QString());
    ASSERT_EQ(said.size(), 1);
    EXPECT_TRUE(said.first().contains(s("cannot be read")));
    EXPECT_FALSE(said.first().contains(s("GEZD")));
}

// The key, to take it elsewhere ----------------------------------------------------------------------

TEST_F(CodesTest, TheSetupKeyHasAQuestionOfItsOwn)
{
    app->setCurrent(mail);
    for (const Answer refusal : {Answer::Refused, Answer::Closed, Answer::NoSheet, Answer::Unavailable}) {
        said.clear();
        codes->showSetup();
        EXPECT_EQ(confirmation.what, What::SetupKey);
        answer(refusal);
        EXPECT_TRUE(vault.log.isEmpty());
        EXPECT_TRUE(codes->setup().isEmpty());
        ASSERT_EQ(said.size(), 1);
        EXPECT_TRUE(said.first().endsWith(s("The key stays hidden.")));
    }
    // Asked each time.
    for (int i = 0; i < 2; ++i) {
        const int asked = confirmation.asked;
        codes->showSetup();
        EXPECT_EQ(confirmation.asked, asked + 1);
        answer(Answer::Granted);
        ASSERT_FALSE(codes->setup().isEmpty());
        codes->hideSetup();
        EXPECT_TRUE(codes->setup().isEmpty());
    }
}

// A yes to one question is never a yes to another: in the window here, and in polkit (tst_confirmation.cpp).
TEST_F(CodesTest, AYesToAnotherQuestionShowsNoSetupKey)
{
    app->setCurrent(mail);
    const QTemporaryDir dir;
    const QUrl out = QUrl::fromLocalFile(dir.filePath(s("out.csv")));
    const QList<std::pair<What, std::function<void()>>> others{{What::Passwords, [this] { codes->reveal(); }}, {What::Passwords, [this] { app->copyPassword(); }}, {What::Export, [&] { app->exportTo(out); }}};
    for (const auto &[what, one] : others) {
        // The other question is on the screen; the setup key is asked for behind it.
        one();
        EXPECT_EQ(confirmation.what, what);
        codes->showSetup();
        confirmation.answer(Answer::Granted);
        settle();
        EXPECT_TRUE(codes->setup().isEmpty());
        EXPECT_TRUE(vault.log.isEmpty());
        ASSERT_TRUE(confirmation.waiting) << "it has its own";
        EXPECT_EQ(confirmation.what, What::SetupKey);
        // And the reverse: the yes to the setup key is none to the other.
        one();
        confirmation.answer(Answer::Granted);
        settle();
        EXPECT_TRUE(codes->setup().isEmpty());
        EXPECT_TRUE(codes->shown().isEmpty());
        EXPECT_TRUE(vault.log.isEmpty());
        ASSERT_TRUE(confirmation.waiting);
        EXPECT_EQ(confirmation.what, what);
        answer(Answer::Closed);
        EXPECT_TRUE(vault.log.isEmpty());
    }
    EXPECT_FALSE(QFile::exists(out.toLocalFile()));
}

TEST_F(CodesTest, WhatTheSetupKeyShows)
{
    app->setCurrent(mail);
    codes->showSetup();
    answer(Answer::Granted);
    const QVariantMap setup = codes->setup();
    EXPECT_EQ(setup.value(s("title")), s("Mail"));
    EXPECT_EQ(setup.value(s("key")), s("GEZD GNBV GY3T QOJQ GEZD GNBV GY3T QOJQ"));
    EXPECT_EQ(setup.value(s("form")), QString());
    if (QFile::exists(s("/usr/bin/qrencode"))) {
        EXPECT_GE(setup.value(s("code")).toMap().value(s("size")).toInt(), 29);
    }
    codes->copySetup();
    EXPECT_EQ(clipboard(), s(kKey));
    app->setFront(false);
    EXPECT_TRUE(codes->setup().isEmpty());
    app->setFront(true);
    codes->copySetup();

    app->setCurrent(alone);
    codes->setupMs = 50;
    codes->showSetup();
    answer(Answer::Granted);
    EXPECT_EQ(codes->setup().value(s("form")), s("8 digits, every 60 seconds, SHA-1"));
    EXPECT_TRUE(until([this] { return codes->setup().isEmpty(); }));
    codes->setupMs = Codes::kSetupMs;
    codes->showSetup();
    answer(Answer::Granted);
    ASSERT_FALSE(codes->setup().isEmpty());
    sessionLock(true);
    EXPECT_TRUE(codes->setup().isEmpty());
}

// What a code's item holds is its key: nothing that asks for a password, or for all of them, gives it.
TEST_F(CodesTest, NoOtherWayToAKey)
{
    app->setCurrent(alone);
    app->reveal();
    app->copyPassword();
    app->edit();
    settle();
    EXPECT_EQ(confirmation.asked, 0);
    EXPECT_FALSE(confirmation.waiting);
    const QTemporaryDir dir;
    const QString out = dir.filePath(s("out.csv"));
    app->exportTo(QUrl::fromLocalFile(out));
    answer(Answer::Granted);
    app->check();
    answer(Answer::Granted);
    // Nor when the item under a password's number is a code by the time of the answer (a keyring that was made again).
    app->setCurrent(shop);
    for (const auto &one : {&PasswordsApp::reveal, &PasswordsApp::copyPassword}) {
        (app.get()->*one)();
        vault.kept[shop].item.attributes = codeAttributes(s("Swapped"), {});
        app->setFront(false);
        app->setFront(true);
        settle();
        confirmation.answer(Answer::Granted);
        settle();
        vault.kept[shop].item.attributes = loginAttributes(s("https://shop.example"), s("ana"));
        app->refresh();
        settle();
    }
    for (const QString &read : std::as_const(vault.log))
        EXPECT_TRUE(read != s("read ") + code && read != s("read ") + alone) << qPrintable(read);
    EXPECT_EQ(vault.log.count(s("read ") + shop), 2) << "for the export and for the check";
    EXPECT_EQ(app->shown(), QString());
    EXPECT_EQ(clipboard(), s("before"));
    QFile file(out);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    const QByteArray text = file.readAll();
    EXPECT_TRUE(text.contains("mail.example"));
    EXPECT_FALSE(text.contains("otpauth") || text.contains("GEZD") || text.contains("Forge"));
}

// One to add -----------------------------------------------------------------------------------------

TEST_F(CodesTest, AddedToALogin)
{
    app->setCurrent(shop);
    codes->begin(false);
    EXPECT_TRUE(codes->draft().isEmpty());
    EXPECT_FALSE(codes->consider(s("not a key!")).isEmpty());
    EXPECT_FALSE(codes->consider(s("otpauth://hotp/a?secret=GEZDGNBVGY3TQOJQ&counter=1")).isEmpty());
    EXPECT_TRUE(codes->draft().isEmpty());
    EXPECT_EQ(codes->consider(s("gezd gnbv gy3t qojq gezd gnbv gy3t qojq")), QString());
    // Its code, before it is kept: what the site asks for.
    EXPECT_EQ(codes->draftDigits(), s("287082"));
    EXPECT_EQ(codes->shown(), QString());
    codes->copyDraft();
    EXPECT_EQ(clipboard(), s("287082"));
    // The browser, to type it there: the digits go and come back, the key stays.
    app->setFront(false);
    EXPECT_EQ(codes->draftDigits(), QString());
    EXPECT_FALSE(codes->draft().isEmpty());
    app->setFront(true);
    EXPECT_EQ(codes->draftDigits(), s("287082"));
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
    EXPECT_EQ(confirmation.asked, 0);

    codes->add(s("ignored"), s("ignored"));
    codes->add({}, {}); // (a second press)
    settle();
    EXPECT_EQ(at(codeAttributes({}, s("https://shop.example"), s("ana"))), "otpauth://totp/?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ");
    EXPECT_EQ(vault.log, QStringList{s("add")});
    EXPECT_EQ(kept, QList<bool>{false});
    EXPECT_TRUE(codes->draft().isEmpty());
    EXPECT_EQ(codes->draftDigits(), QString());
    EXPECT_EQ(app->current(), shop);
    EXPECT_TRUE(app->entry().value(s("code")).toBool());
    // The setup key of it says whose it is.
    codes->showSetup();
    answer(Answer::Granted);
    EXPECT_EQ(codes->setup().value(s("title")), s("shop.example"));
}

TEST_F(CodesTest, AddedAlone)
{
    app->setCurrent(shop);
    codes->begin(true);
    EXPECT_EQ(codes->consider(s("otpauth://totp/Bank:ana?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&digits=7&algorithm=SHA256&period=60")), QString());
    EXPECT_EQ(codes->draft().value(s("issuer")), s("Bank"));
    EXPECT_EQ(codes->draft().value(s("account")), s("ana"));
    EXPECT_EQ(codes->draft().value(s("form")), s("7 digits, every 60 seconds, SHA-256"));
    codes->add(s(" "), {});
    settle();
    EXPECT_TRUE(vault.log.isEmpty()) << "a code without a name is found by nobody";
    codes->add(s("My Bank"), s("ana"));
    settle();
    EXPECT_EQ(at(codeAttributes(s("My Bank"), s("ana"))), "otpauth://totp/My%20Bank:ana?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer=My%20Bank&algorithm=SHA256&digits=7&period=60");
    EXPECT_EQ(app->entry().value(s("kind")), s("code"));
    EXPECT_EQ(app->entry().value(s("title")), s("My Bank"));
}

// The names may be long, in any script: what was kept shows its code.
TEST_F(CodesTest, TheLongestNames)
{
    codes->begin(true);
    EXPECT_EQ(codes->consider(s(kKey)), QString());
    codes->add(QString(300, QChar(0x5b57)), QString(300, QChar(0x5b57)));
    settle();
    ASSERT_EQ(kept.size(), 1);
    EXPECT_EQ(app->entry().value(s("title")).toString().size(), kMaxOtpName);
    codes->reveal();
    answer(Answer::Granted);
    EXPECT_EQ(codes->shown(), s("287082"));
    EXPECT_FALSE(said.last().contains(s("cannot be read"))) << qPrintable(said.last());
}

TEST_F(CodesTest, AKeyThatIsThereIsNeverWrittenOver)
{
    app->setCurrent(mail);
    for (const bool lone : {false, true}) {
        said.clear();
        codes->begin(lone);
        EXPECT_EQ(codes->consider(s("JBSWY3DPEHPK3PXPJBSWY3DP")), QString());
        codes->add(s("Forge"), s("ana@example.org"));
        settle();
        ASSERT_EQ(said.size(), 1);
        EXPECT_TRUE(said.first().contains(s("already a code")));
        // (what was read stays in the sheet, for another name)
        EXPECT_FALSE(codes->draft().isEmpty());
    }
    EXPECT_TRUE(vault.log.isEmpty());
    EXPECT_EQ(at(codeAttributes({}, s("https://mail.example"), s("ana"))), kKept);
    // The Vault is locked, or fails: it is said, and nothing is lost.
    vault.locked = true;
    codes->add(s("Other"), {});
    settle();
    EXPECT_TRUE(said.last().contains(s("locked")));
    vault.locked = false;
    vault.next = Vault::Result::Failed;
    codes->add(s("Other"), {});
    settle();
    EXPECT_FALSE(codes->draft().isEmpty());
    EXPECT_TRUE(kept.isEmpty());
    vault.next = Vault::Result::Ok;
    codes->add(s("Other"), {});
    settle();
    EXPECT_EQ(kept.size(), 1);
}

TEST_F(CodesTest, WhatIsReadAndNotKeptIsLetGo)
{
    codes->begin(true);
    EXPECT_EQ(codes->consider(s(kKey)), QString());
    codes->drop();
    EXPECT_TRUE(codes->draft().isEmpty());
    codes->add(s("Site"), {});
    codes->begin(true);
    EXPECT_EQ(codes->consider(s(kKey)), QString());
    sessionLock(true);
    EXPECT_TRUE(codes->draft().isEmpty());
    codes->add(s("Site"), {});
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
}

TEST_F(CodesTest, APicture)
{
    const QTemporaryDir dir;
    QFile program(dir.filePath(s("zbarimg")));
    ASSERT_TRUE(program.open(QIODevice::WriteOnly));
    program.write("#!/bin/sh\ncat >/dev/null\necho 'QR-Code:otpauth://totp/Bank:ana?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ'\n");
    program.close();
    program.setPermissions(QFile::ReadOwner | QFile::ExeOwner);
    codes->pictureProgram = program.fileName();
    QImage image(40, 40, QImage::Format_RGB32);
    image.fill(Qt::white);
    const QString picture = dir.filePath(s("code.png"));
    ASSERT_TRUE(image.save(picture));

    codes->begin(true);
    codes->considerFile(QUrl::fromLocalFile(picture));
    EXPECT_TRUE(codes->reading());
    ASSERT_TRUE(until([this] { return drafted == 1; }));
    EXPECT_FALSE(codes->reading());
    EXPECT_EQ(codes->draft().value(s("issuer")), s("Bank"));
    codes->add(s("Bank"), s("ana"));
    settle();
    // The picture holds the key: the window can offer the Trash for it.
    EXPECT_EQ(kept, QList<bool>{true});
    said.clear();
    app->trashFile();
    EXPECT_EQ(said.size(), 1);

    // One from the clipboard leaves no file.
    codes->begin(true);
    codes->considerClipboard();
    EXPECT_FALSE(codes->reading());
    EXPECT_TRUE(said.last().contains(s("no picture in the clipboard")));
    QGuiApplication::clipboard()->setImage(image);
    codes->considerClipboard();
    ASSERT_TRUE(until([this] { return drafted == 2; }));
    codes->add(s("Other"), {});
    settle();
    EXPECT_EQ(kept, (QList<bool>{true, false}));

    // The sheet was closed, or the session locked, before the answer; and what is no picture at all.
    codes->begin(true);
    codes->considerFile(QUrl::fromLocalFile(picture));
    codes->drop();
    EXPECT_FALSE(codes->reading());
    codes->begin(true);
    said.clear();
    for (const QString &path : {dir.path(), program.fileName(), s("/dev/zero"), dir.filePath(s("absent"))}) {
        codes->considerFile(QUrl::fromLocalFile(path));
        ASSERT_TRUE(until([this] { return !codes->reading(); })) << qPrintable(path);
        EXPECT_TRUE(said.last().contains(s("could not be read"))) << qPrintable(path);
    }
    EXPECT_EQ(said.size(), 4);
    EXPECT_EQ(drafted, 2);
    EXPECT_TRUE(codes->draft().isEmpty());
}

// The export code of another app: its accounts are an import of codes alone.
TEST_F(CodesTest, AnExportCode)
{
    // Three accounts, "Bank ana", "Forge ana@example.org" (there already) and one that is counted; the first of two codes.
    const auto field = [](int at, const QByteArray &bytes) { return QByteArray(1, char(at << 3 | 2)) + char(bytes.size()) + bytes; };
    const auto number = [](int at, char value) { return QByteArray(1, char(at << 3)) + value; };
    const auto account = [&](const char *name, const char *issuer, char type) {
        return field(1, field(1, "12345678901234567890") + field(2, name) + field(3, issuer) + number(4, 1) + number(5, 1) + number(6, type));
    };
    const auto link = [](const QByteArray &all) { return s("otpauth-migration://offline?data=") + QString::fromLatin1(QUrl::toPercentEncoding(QString::fromLatin1(all.toBase64()))); };
    const QByteArray three = account("ana", "Bank", 2) + account("ana@example.org", "Forge", 2) + account("ana", "Counted", 1) + number(3, 2);
    QList<QList<int>> planned;
    QStringList done;
    QObject::connect(app.get(), &PasswordsApp::planned, [&](int added, int changed, int skipped, int codes) { planned.append({added, changed, skipped, codes}); });
    QObject::connect(app.get(), &PasswordsApp::imported, [&] { done.append(s("imported")); });
    QObject::connect(app.get(), &PasswordsApp::codesKept, [&](int codes, bool file) { done.append(s("%1 %2").arg(codes).arg(file)); });

    codes->begin(true);
    EXPECT_EQ(codes->consider(link(three)), QString());
    EXPECT_TRUE(codes->draft().isEmpty());
    settle();
    EXPECT_EQ(planned, (QList<QList<int>>{{0, 0, 2, 1}}));
    EXPECT_TRUE(app->planNote().contains(s("1 of 2"))) << qPrintable(app->planNote());
    QStringList rows;
    for (int i = 0; i < app->plan()->count(); ++i) {
        const QVariantMap row = app->plan()->at(i);
        rows.append(QStringList{row.value(s("site")).toString(), row.value(s("user")).toString(), row.value(s("what")).toString(), row.value(s("code")).toString()}.join(QLatin1Char('|')));
        for (const QVariant &value : row)
            EXPECT_FALSE(value.toString().contains(s("GEZD")) || value.toString().contains(s("secret=")));
    }
    EXPECT_EQ(rows, (QStringList{s("Bank|ana|none|added"), s("Forge|ana@example.org|none|there"), s("Counted|ana|code|")}));
    EXPECT_EQ(app->codesThere(), 1);
    EXPECT_EQ(app->codesLeft(), 1);
    // Nothing of the Vault was read for it, and nothing is written before the person says so.
    EXPECT_EQ(confirmation.asked, 0);
    EXPECT_TRUE(vault.log.filter(s("secret ")).isEmpty() && vault.log.filter(s("add ")).isEmpty());
    app->applyPlan();
    settle();
    settle();
    EXPECT_EQ(done, QStringList{s("1 0")});
    EXPECT_TRUE(said.last().contains(s("added: 1"))) << qPrintable(said.last());
    EXPECT_EQ(at(codeAttributes(s("Bank"), s("ana"))), "otpauth://totp/Bank:ana?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer=Bank");
    EXPECT_TRUE(at(codeAttributes(s("Forge"), s("ana@example.org"))).contains("JBSWY3DP"));
    EXPECT_TRUE(app->planNote().isEmpty());

    // In a picture, that the window can offer the Trash for.
    const QTemporaryDir dir;
    QFile program(dir.filePath(s("zbarimg")));
    ASSERT_TRUE(program.open(QIODevice::WriteOnly));
    program.write("#!/bin/sh\ncat >/dev/null\necho 'QR-Code:" + link(account("maria", "Bank", 2) + account("zoe", "Bank", 2)).toLatin1() + "'\n");
    program.close();
    program.setPermissions(QFile::ReadOwner | QFile::ExeOwner);
    codes->pictureProgram = program.fileName();
    QImage image(40, 40, QImage::Format_RGB32);
    image.fill(Qt::white);
    const QString picture = dir.filePath(s("code.png"));
    ASSERT_TRUE(image.save(picture));
    codes->begin(true);
    codes->considerFile(QUrl::fromLocalFile(picture));
    ASSERT_TRUE(until([&] { return planned.size() == 2; }));
    EXPECT_EQ(planned.last(), (QList<int>{0, 0, 0, 2}));
    EXPECT_EQ(app->codesThere() + app->codesLeft(), 0);
    EXPECT_TRUE(app->planNote().isEmpty());
    EXPECT_EQ(drafted, 0);
    app->applyPlan();
    settle();
    settle();
    EXPECT_EQ(done.last(), s("2 1"));

    // One account alone is as a code of a site: it shows before it is kept, for the login that is chosen.
    app->setCurrent(shop);
    codes->begin(false);
    EXPECT_EQ(codes->consider(link(account("ana", "Shop", 2))), QString());
    EXPECT_EQ(codes->draftDigits(), s("287082"));
    codes->add({}, {});
    settle();
    EXPECT_TRUE(at(codeAttributes({}, s("https://shop.example"), s("ana"))).contains("GEZD"));

    // While the passwords are checked, it waits, and the sheet says so.
    vault.slow = true;
    app->check();
    answer(Answer::Granted);
    ASSERT_TRUE(app->working());
    codes->begin(true);
    EXPECT_TRUE(codes->consider(link(three)).contains(s("still busy")));
    settle();
    EXPECT_EQ(planned.size(), 2);
    vault.slow = false;
    vault.held();
    settle();
    ASSERT_FALSE(app->working());
    // What is none; and a lock before the plan.
    codes->begin(true);
    EXPECT_TRUE(codes->consider(link(three.chopped(3))).contains(s("could not be read")));
    EXPECT_EQ(codes->consider(link(account("later", "Bank", 2) + account("later", "Other", 2))), QString());
    sessionLock(true);
    settle();
    EXPECT_EQ(planned.size(), 2);
    EXPECT_EQ(app->plan()->count(), 0);
}

// What happens to its login ----------------------------------------------------------------------------

TEST_F(CodesTest, DeletedWithItsLogin)
{
    app->setCurrent(mail);
    app->remove();
    settle();
    EXPECT_EQ(vault.log, (QStringList{s("remove ") + mail, s("remove ") + code}));
    EXPECT_EQ(titles(), (QStringList{s("shop.example"), s("Forge")}));
    app->setCurrent(alone);
    app->remove();
    settle();
    EXPECT_EQ(titles(), QStringList{s("shop.example")});
    EXPECT_EQ(codes->count(), 0);
    EXPECT_EQ(confirmation.asked, 0);
}

TEST_F(CodesTest, DeletedByItself)
{
    app->setCurrent(mail);
    app->removeCode();
    settle();
    EXPECT_EQ(vault.log, QStringList{s("remove ") + code});
    EXPECT_EQ(app->current(), mail);
    EXPECT_FALSE(app->entry().value(s("code")).toBool());
    app->removeCode();
    app->setCurrent(shop);
    app->removeCode();
    settle();
    EXPECT_EQ(vault.log.size(), 1);
}

TEST_F(CodesTest, ALoginThatCannotBeDeletedKeepsItsCode)
{
    app->setCurrent(mail);
    vault.next = Vault::Result::Failed;
    app->remove();
    settle();
    EXPECT_EQ(vault.log, QStringList{s("remove ") + mail});
    vault.next = Vault::Result::Ok;
    EXPECT_EQ(at(codeAttributes({}, s("https://mail.example"), s("ana"))), kKept);
    // The code alone could not go: it is said, and it is in the list.
    said.clear();
    vault.meanwhile = [this] { QMetaObject::invokeMethod(app.get(), [this] { vault.next = Vault::Result::Failed; }, Qt::QueuedConnection); };
    app->remove();
    settle();
    vault.meanwhile = nullptr;
    vault.next = Vault::Result::Ok;
    app->refresh();
    settle();
    ASSERT_EQ(said.size(), 1);
    EXPECT_TRUE(said.first().contains(s("one-time code")));
    EXPECT_TRUE(titles().contains(s("mail.example")));
}

TEST_F(CodesTest, AnotherUserNameTakesItAlong)
{
    app->setCurrent(mail);
    app->edit();
    answer(Answer::Granted);
    vault.log.clear();
    app->save(s("maria"), {});
    settle();
    // Both are there under the new name before anything goes under the old one.
    EXPECT_EQ(vault.log, (QStringList{s("read ") + mail, s("read ") + code, s("add"), s("add"), s("remove ") + mail, s("remove ") + code}));
    EXPECT_EQ(at(codeAttributes({}, s("https://mail.example"), s("maria"))), kKept);
    EXPECT_EQ(at(codeAttributes({}, s("https://mail.example"), s("ana"))), QByteArray());
    EXPECT_EQ(app->entry().value(s("user")), s("maria"));
    EXPECT_TRUE(app->entry().value(s("code")).toBool());
    EXPECT_EQ(titles().size(), 3);
}

TEST_F(CodesTest, AnotherUserNameThatHasACode)
{
    // One stands alone under that name: neither is written over.
    vault.keep(codeAttributes({}, s("https://mail.example"), s("maria")), "otpauth://totp/?secret=JBSWY3DPEHPK3PXPJBSWY3DP");
    app->refresh();
    settle();
    app->setCurrent(mail);
    app->edit();
    answer(Answer::Granted);
    vault.log.clear();
    app->save(s("maria"), {});
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
    ASSERT_FALSE(said.isEmpty());
    EXPECT_TRUE(said.last().contains(s("already a one-time code")));
    // A login without a code takes that name, and finds the code there.
    app->setCurrent(shop);
    vault.keep(codeAttributes({}, s("https://shop.example"), s("maria")), "otpauth://totp/?secret=JBSWY3DPEHPK3PXPJBSWY3DP");
    app->refresh();
    settle();
    app->edit();
    answer(Answer::Granted);
    app->save(s("maria"), {});
    settle();
    EXPECT_TRUE(app->entry().value(s("code")).toBool());
}

// Each write may fail: no key is lost, whichever it is.
TEST_F(CodesTest, AnotherUserNameAndAVaultThatFails)
{
    for (int turn = 0; turn < 10; ++turn) {
        // (`good` writes are done and said to be; the next one is not, or is done and not said to be)
        const int good = turn / 2;
        const bool done = turn % 2;
        SCOPED_TRACE(turn);
        FakeVault one;
        FakeConfirmation yes;
        const QString login = one.login("https://mail.example", "ana", "gT7-qLm9pXe2");
        one.keep(codeAttributes({}, s("https://mail.example"), s("ana")), kKept);
        PasswordsApp two(&one, &yes);
        two.setFront(true);
        settle();
        two.setCurrent(login);
        two.edit();
        two.setFront(false);
        yes.answer(Answer::Granted);
        two.setFront(true);
        settle();
        int writes = 0;
        if (good == 0)
            one.next = Vault::Result::Failed;
        one.meanwhile = [&] {
            if (++writes == good + done)
                done ? void(one.next = Vault::Result::Failed) : void(QMetaObject::invokeMethod(&two, [&one] { one.next = Vault::Result::Failed; }, Qt::QueuedConnection));
        };
        two.save(s("maria"), s("nEw-pAss-9x"));
        settle();
        one.meanwhile = nullptr;
        one.next = Vault::Result::Ok;
        int logins = 0, keys = 0;
        for (const auto &item : std::as_const(one.kept)) {
            logins += item.item.attributes.contains(s("application"));
            keys += item.secret == kKept;
        }
        EXPECT_GE(logins, 1);
        EXPECT_GE(keys, 1);
        two.refresh();
        settle();
        EXPECT_GE(two.codes()->count(), 1);
    }
}

// The files of other managers --------------------------------------------------------------------------

TEST_F(CodesTest, AnImportBringsTheCodesToo)
{
    const QTemporaryDir dir;
    QFile file(dir.filePath(s("in.csv")));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("name,url,username,password,totp\n"
               "Mail,https://mail.example,ana,gT7-qLm9pXe2,JBSWY3DPEHPK3PXPJBSWY3DP\n" // the same password; a code is there, another one
               "Shop,https://shop.example,ana,vR2-wNk8tYb4,GEZDGNBVGY3TQOJQ\n" // the same password, and a code to add
               "New,https://new.example,zoe,z-Secret-4,GEZDGNBVGY3TQOJQ\n"
               "Plain,https://plain.example,zoe,z-Secret-5,\n"
               "Steam,https://steam.example,zoe,z-Secret-6,steam://GEZDGNBVGY3TQOJQ\n"
               "Bank,,zoe,,GEZDGNBVGY3TQOJQ\n" // an account that stands alone
               "Forge,,ana@example.org,,GEZDGNBVGY3TQOJQ\n" // one that is there
               "Phone,androidapp://com.example.phone,zoe,z-Secret-7,GEZDGNBVGY3TQOJQ\n"); // a password without a website, and a code
    file.close();
    QList<QList<int>> planned, imported;
    QObject::connect(app.get(), &PasswordsApp::planned, [&](int added, int changed, int skipped, int codes) { planned.append({added, changed, skipped, codes}); });
    QObject::connect(app.get(), &PasswordsApp::imported, [&](int added, int changed, int left, int codes) { imported.append({added, changed, left, codes}); });
    app->readFile(QUrl::fromLocalFile(file.fileName()));
    answer(Answer::Granted);
    EXPECT_EQ(planned, (QList<QList<int>>{{3, 0, 2, 4}}));
    EXPECT_EQ(app->passwordsLeft(), 1);
    EXPECT_EQ(app->codesThere(), 2);
    EXPECT_EQ(app->codesLeft(), 1);
    QStringList rows;
    for (int i = 0; i < app->plan()->count(); ++i) {
        const QVariantMap row = app->plan()->at(i);
        rows.append(QStringList{row.value(s("site")).toString(), row.value(s("what")).toString(), row.value(s("code")).toString()}.join(QLatin1Char(' ')));
        for (const QVariant &value : row)
            EXPECT_FALSE(value.toString().contains(s("GEZD")) || value.toString().contains(s("secret=")));
    }
    EXPECT_EQ(rows, (QStringList{s("https://new.example added added"), s("https://plain.example added "), s("https://steam.example added other"), s("https://shop.example same added"), s("Bank none added"), s("Phone left added"),
                                 s("https://mail.example same there"), s("Forge none there")}));
    vault.log.clear();
    // One that is added in the window, or by another program, meanwhile: it stays.
    vault.keep(codeAttributes(s("Bank"), s("zoe")), "otpauth://totp/?secret=JBSWY3DPEHPK3PXPJBSWY3DP");
    app->applyPlan();
    settle();
    settle();
    EXPECT_EQ(imported, (QList<QList<int>>{{3, 0, 0, 3}}));
    EXPECT_EQ(app->passwordsLeft(), 1) << "the question about the Trash says it again";
    EXPECT_EQ(app->codesThere(), 3) << "and the one that came meanwhile";
    EXPECT_EQ(app->codesLeft(), 1);
    EXPECT_EQ(at(codeAttributes({}, s("https://new.example"), s("zoe"))), "otpauth://totp/new.example:zoe?secret=GEZDGNBVGY3TQOJQ&issuer=new.example");
    EXPECT_EQ(at(codeAttributes({}, s("https://shop.example"), s("ana"))), "otpauth://totp/shop.example:ana?secret=GEZDGNBVGY3TQOJQ&issuer=shop.example");
    EXPECT_EQ(at(codeAttributes(s("Bank"), s("zoe"))), "otpauth://totp/?secret=JBSWY3DPEHPK3PXPJBSWY3DP");
    EXPECT_EQ(at(codeAttributes({}, s("https://mail.example"), s("ana"))), kKept);
    EXPECT_EQ(vault.log.filter(s("set ")).size(), 0);
    EXPECT_EQ(codes->count(), 6);
    app->dropPlan();
    EXPECT_EQ(app->passwordsLeft() + app->codesThere() + app->codesLeft(), 0);
    EXPECT_EQ(confirmation.asked, 1);
}

// The browser saved another password for that login meanwhile: the file's code may be of another account, and waits for the person.
TEST_F(CodesTest, AnImportLeavesTheCodeWithThePassword)
{
    const QTemporaryDir dir;
    QFile file(dir.filePath(s("in.csv")));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("url,username,password,totp\nhttps://shop.example,ana,other,GEZDGNBVGY3TQOJQ\n");
    file.close();
    app->readFile(QUrl::fromLocalFile(file.fileName()));
    answer(Answer::Granted);
    vault.kept[shop].secret = "browser";
    vault.kept[shop].item.changed = ++vault.last;
    app->applyPlan();
    settle();
    EXPECT_EQ(at(codeAttributes({}, s("https://shop.example"), s("ana"))), QByteArray());
    EXPECT_EQ(vault.kept.value(shop).secret, "browser");
    EXPECT_EQ(app->codesLeft(), 1) << "the question about the Trash says it";
}
