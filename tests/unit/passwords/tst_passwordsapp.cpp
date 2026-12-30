// Grassfield Passwords' backend against a pretend Vault and a pretend confirmation (docs/specs/passwords.md): nothing is read from the Vault without
// the person's answer, a password shows only in a window that has the keyboard, an edit keeps the attributes, and what an import and an export do.
#include "passwordsapp.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>

#include <gtest/gtest.h>
#include <memory>

using namespace passwords;

namespace {

QString s(const char *text)
{
    return QString::fromUtf8(text);
}

// Answers later, as the real one; counts what is read.
class FakeVault : public Vault
{
public:
    struct Kept
    {
        Item item;
        QByteArray secret;
    };
    QMap<QString, Kept> kept;
    bool locked = false;
    Result next = Result::Ok;
    QStringList log;
    int last = 0;
    std::function<void()> held; // the answer of a slow secret(), or of the write that comes after `quick` ones
    bool slow = false;
    int quick = -1;
    Result then = Result::Ok; // what that write answers

    QString keep(const Attributes &attributes, const QByteArray &secret, const char *label = "")
    {
        for (auto it = kept.begin(); it != kept.end(); ++it) {
            if (it->item.attributes == attributes) {
                it->secret = secret;
                it->item.changed = ++last;
                return it.key();
            }
        }
        const QString id = QStringLiteral("/item/%1").arg(++last);
        kept.insert(id, {{id, attributes, s(label), last, false}, secret});
        return id;
    }
    QString login(const char *site, const char *user, const char *secret, const char *profile = "")
    {
        Attributes a = loginAttributes(s(site), s(user));
        a.insert(s("profile"), s(profile));
        a.insert(s("xdg:schema"), s("org.freedesktop.Secret.Generic"));
        return keep(a, secret);
    }

    void list(std::function<void(Result, const Contents &)> done) override
    {
        later([this, done] {
            Contents contents;
            contents.locked = locked;
            for (const Kept &one : std::as_const(kept)) {
                contents.items.append(one.item);
                contents.items.last().locked = locked;
            }
            done(next == Result::Absent ? next : Result::Ok, contents);
        });
    }
    void unlock(Done done) override
    {
        later([this, done] {
            locked = locked && next != Result::Ok;
            done(next);
        });
    }
    void secret(const QString &id, std::function<void(Result, QByteArray)> done) override
    {
        log.append(s("read ") + id);
        const auto answer = [this, id, done] { done(next, next == Result::Ok ? kept.value(id).secret : QByteArray()); };
        if (slow)
            held = answer;
        else
            later(answer);
    }
    void add(const QString &label, const Attributes &attributes, const QByteArray &secret, Done done) override
    {
        log.append(s("add"));
        const auto write = [this, label, attributes, secret, done](Result result) {
            if (result == Result::Ok)
                keep(attributes, secret, label.toUtf8().constData());
            done(result);
        };
        if (quick == 0)
            held = [this, write] { write(then); };
        else
            later([this, write] { write(next); });
        if (quick >= 0)
            --quick;
    }
    void setSecret(const QString &id, const QByteArray &secret, Done done) override
    {
        log.append(s("set ") + id);
        later([this, id, secret, done] {
            if (next == Result::Ok) {
                kept[id].secret = secret;
                kept[id].item.changed = ++last;
            }
            done(next);
        });
    }
    void remove(const QString &id, Done done) override
    {
        log.append(s("remove ") + id);
        later([this, id, done] {
            if (next == Result::Ok)
                kept.remove(id);
            done(next);
        });
    }

private:
    static void later(std::function<void()> what) { QMetaObject::invokeMethod(QCoreApplication::instance(), std::move(what), Qt::QueuedConnection); }
};

class FakeConfirmation : public Confirmation
{
public:
    std::function<void(Answer)> waiting;
    int asked = 0;
    What what = What::Passwords; // of the last question

    void ask(What about, std::function<void(Answer)> done) override
    {
        EXPECT_FALSE(waiting) << "two questions at a time";
        ++asked;
        what = about;
        waiting = std::move(done);
    }
    void answer(Answer answer) { std::exchange(waiting, nullptr)(answer); }
};

} // namespace

using Answer = Confirmation::Answer;

class PasswordsAppTest : public testing::Test
{
protected:
    void SetUp() override
    {
        QGuiApplication::clipboard()->setText(s("before"));
        mail = vault.login("https://mail.example", "ana", "gT7-qLm9pXe2");
        shop = vault.login("https://www.shop.example", "ana", "password");
        work = vault.login("https://mail.example", "ana", "gT7-qLm9pXe2", "work");
        vault.login("https://api.anthropic.com", "", "sk-key");
        vault.login("sanaga://sync", "", "phrase");
        vault.login("sanaga-mcp:files", "", "token");
        place = vault.keep({{s("xdg:schema"), s("org.grassfield.NetworkPassword")}, {s("protocol"), s("smb")}, {s("server"), s("nas.local")}, {s("user"), s("ana")}}, "nas-pass");
        app = std::make_unique<PasswordsApp>(&vault, &confirmation);
        QObject::connect(app.get(), &PasswordsApp::editable, [this] { ++editable; });
        QObject::connect(app.get(), &PasswordsApp::kept, [this] { ++saved; });
        QObject::connect(app.get(), &PasswordsApp::lockedAway, [this] { ++away; });
        QObject::connect(app.get(), &PasswordsApp::planned, [this](int added, int changed, int skipped) { planned.append({added, changed, skipped}); });
        QObject::connect(app.get(), &PasswordsApp::imported, [this](int added, int changed, int left) { imported.append({added, changed, left}); });
        app->start = [this](const QString &program, const QStringList &args) {
            started.append(program + QLatin1Char(' ') + args.join(QLatin1Char(' ')));
            return true;
        };
        QObject::connect(app.get(), &PasswordsApp::failed, [this](const QString &message) { said.append(message); });
        QObject::connect(app.get(), &PasswordsApp::told, [this](const QString &message) { said.append(message); });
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
        while (!done() && clock.elapsed() < 5000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        return done();
    }
    // The person answers in the sheet, which takes the keyboard from the window meanwhile.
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
    QStringList titles() const
    {
        QStringList out;
        for (int i = 0; i < app->entries()->count(); ++i)
            out.append(app->entries()->at(i).value(s("title")).toString());
        return out;
    }
    QString file(const char *name, const QByteArray &bytes)
    {
        QFile f(dir.filePath(s(name)));
        EXPECT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(bytes);
        return f.fileName();
    }
    static QString clipboard() { return QGuiApplication::clipboard()->text(); }

    FakeVault vault;
    FakeConfirmation confirmation;
    std::unique_ptr<PasswordsApp> app;
    QTemporaryDir dir;
    QStringList said, started;
    QString mail, shop, work, place;
    int editable = 0, saved = 0, away = 0;
    QList<QList<int>> planned, imported;
};

TEST_F(PasswordsAppTest, TheListHoldsNoPasswordAndNoneOfSanagasSecrets)
{
    EXPECT_EQ(titles(), (QStringList{s("mail.example"), s("mail.example"), s("www.shop.example"), s("smb://nas.local")}));
    for (int i = 0; i < app->entries()->count(); ++i) {
        const QVariantMap row = app->entries()->at(i);
        EXPECT_EQ(row.keys(), (QStringList{s("easy"), s("first"), s("key"), s("kind"), s("title"), s("user"), s("uses")}));
        EXPECT_EQ(row.value(s("first")).toBool(), i == 3);
    }
    EXPECT_TRUE(vault.log.isEmpty());

    app->setQuery(s("SHOP"));
    EXPECT_EQ(titles(), QStringList{s("www.shop.example")});
    app->setQuery(s("anà"));
    EXPECT_EQ(titles().size(), 4);
    app->setQuery(s("sync"));
    EXPECT_TRUE(titles().isEmpty());
    EXPECT_EQ(app->total(), 4);
    app->setQuery(QString());

    app->setCurrent(work);
    EXPECT_EQ(app->entry().value(s("profile")).toString(), s("work"));
    app->setCurrent(s("/item/4")); // Sanaga's own
    EXPECT_TRUE(app->entry().isEmpty());
    app->openSite();
    app->setCurrent(place);
    app->openSite();
    app->setCurrent(mail);
    app->openSite();
    EXPECT_EQ(started, QStringList{s("xdg-open https://mail.example")});
    EXPECT_EQ(confirmation.asked, 0);
}

TEST_F(PasswordsAppTest, WithoutTheConfirmationNothingIsRead)
{
    app->setCurrent(mail);
    const QString list = file("in.csv", "url,username,password\nhttps://mail.example,ana,new\n"), out = dir.filePath(s("out.csv"));
    const QList<std::function<void()>> all{[&] { app->reveal(); }, [&] { app->copyPassword(); }, [&] { app->edit(); }, [&] { app->check(); }, [&] { app->readFile(QUrl::fromLocalFile(list)); },
                                           [&] { app->exportTo(QUrl::fromLocalFile(out)); }};
    for (const Answer refusal : {Answer::Refused, Answer::Closed, Answer::NoSheet, Answer::Unavailable}) {
        for (const auto &one : all) {
            said.clear();
            one();
            EXPECT_TRUE(app->waiting());
            settle();
            EXPECT_TRUE(vault.log.isEmpty()) << "before the answer";
            EXPECT_EQ(confirmation.what, &one == &all.last() ? Confirmation::What::Export : Confirmation::What::Passwords);
            answer(refusal);
            EXPECT_FALSE(app->waiting());
            ASSERT_EQ(said.size(), 1);
            EXPECT_TRUE(said.constFirst().contains(s("hidden"))) << qPrintable(said.constFirst());
        }
    }
    EXPECT_TRUE(vault.log.isEmpty()) << qPrintable(vault.log.join(QLatin1Char(',')));
    EXPECT_EQ(app->shown(), QString());
    EXPECT_EQ(clipboard(), s("before"));
    EXPECT_FALSE(app->checked());
    EXPECT_EQ(editable, 0);
    EXPECT_TRUE(planned.isEmpty());
    EXPECT_FALSE(QFile::exists(out));
    // A save without the confirmation of edit() is no save.
    app->save(s("ana"), s("forced"));
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
}

TEST_F(PasswordsAppTest, TheYesToOneQuestionIsNoneToAnother)
{
    const QString out = dir.filePath(s("out.csv"));
    app->setCurrent(mail);
    // An export asked for while another question waits has its own, after that one.
    app->reveal();
    app->exportTo(QUrl::fromLocalFile(out));
    EXPECT_EQ(confirmation.asked, 1);
    answer(Answer::Granted);
    EXPECT_TRUE(app->waiting());
    EXPECT_EQ(confirmation.asked, 2);
    EXPECT_EQ(confirmation.what, Confirmation::What::Export);
    EXPECT_TRUE(vault.log.isEmpty());
    EXPECT_FALSE(QFile::exists(out));
    answer(Answer::Granted);
    EXPECT_FALSE(app->waiting());
    EXPECT_TRUE(QFile::exists(out));
    EXPECT_EQ(app->shown(), QString());
    // Two of the same kind are one question, for the last that was asked.
    vault.log.clear();
    app->reveal();
    app->setCurrent(shop);
    app->reveal();
    EXPECT_EQ(confirmation.asked, 3);
    answer(Answer::Granted);
    EXPECT_EQ(vault.log, QStringList{s("read ") + shop});
    // Neither is the yes from before a lock one to what is asked after it.
    vault.log.clear();
    app->conceal();
    app->reveal();
    sessionLock(true);
    sessionLock(false);
    app->reveal();
    EXPECT_EQ(confirmation.asked, 4);
    answer(Answer::Granted);
    EXPECT_TRUE(vault.log.isEmpty());
    EXPECT_EQ(confirmation.asked, 5);
    answer(Answer::Granted);
    EXPECT_EQ(app->shown(), s("password"));
}

TEST_F(PasswordsAppTest, APasswordShowsInTheWindowThatAskedAndHides)
{
    app->setCurrent(mail);
    app->reveal();
    // Granted while the sheet still has the keyboard: not before the window has it back.
    app->setFront(false);
    confirmation.answer(Answer::Granted);
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
    app->setFront(true);
    settle();
    EXPECT_EQ(app->shown(), s("gT7-qLm9pXe2"));

    // Each way it hides.
    app->setFront(false);
    EXPECT_EQ(app->shown(), QString());
    app->setFront(true);
    settle();
    EXPECT_EQ(app->shown(), QString());
    const auto show = [&] {
        app->reveal();
        answer(Answer::Granted);
        EXPECT_EQ(app->shown(), app->shownMs > 1 ? s("gT7-qLm9pXe2") : app->shown());
    };
    show();
    app->conceal();
    EXPECT_EQ(app->shown(), QString());
    show();
    app->setCurrent(shop);
    EXPECT_EQ(app->shown(), QString());
    EXPECT_LE(PasswordsApp::kShownMs, 30000);
    app->setCurrent(mail);
    show();
    app->conceal();
    app->shownMs = 1;
    show();
    EXPECT_TRUE(until([&] { return app->shown().isEmpty(); }));

    // The answer of the Vault that comes after the person went elsewhere shows nothing.
    app->conceal();
    vault.slow = true;
    for (const auto &leave : QList<std::function<void()>>{[&] { app->setCurrent(shop); }, [&] { app->setFront(false); }, [&] { app->conceal(); }}) {
        app->setCurrent(mail);
        app->setFront(true);
        app->reveal();
        answer(Answer::Granted);
        ASSERT_TRUE(vault.held);
        leave();
        std::exchange(vault.held, nullptr)();
        EXPECT_EQ(app->shown(), QString());
    }
}

TEST_F(PasswordsAppTest, ACopyIsMarkedAndTakenBack)
{
    app->setCurrent(mail);
    app->copyUser();
    EXPECT_EQ(clipboard(), s("ana"));
    EXPECT_FALSE(QGuiApplication::clipboard()->mimeData()->hasFormat(s("x-kde-passwordManagerHint")));
    app->copyPassword();
    answer(Answer::Granted);
    EXPECT_EQ(clipboard(), s("gT7-qLm9pXe2"));
    EXPECT_EQ(QGuiApplication::clipboard()->mimeData()->data(s("x-kde-passwordManagerHint")), QByteArray("secret"));
    EXPECT_LE(PasswordsApp::kCopiedMs, 60000);
    app->copiedMs = 1;
    app->copyPassword();
    answer(Answer::Granted);
    EXPECT_TRUE(until([&] { return clipboard().isEmpty(); }));
    app->copiedMs = PasswordsApp::kCopiedMs;
    app->copyPassword();
    answer(Answer::Granted);
    EXPECT_EQ(clipboard(), s("gT7-qLm9pXe2"));
    // Quitting takes it back.
    app.reset();
    EXPECT_EQ(clipboard(), QString());

    // What someone else put there since stays.
    app = std::make_unique<PasswordsApp>(&vault, &confirmation);
    app->setFront(true);
    settle();
    app->setCurrent(mail);
    app->copyPassword();
    answer(Answer::Granted);
    EXPECT_EQ(clipboard(), s("gT7-qLm9pXe2"));
    QGuiApplication::clipboard()->setText(s("after"));
    app.reset();
    EXPECT_EQ(clipboard(), s("after"));
}

TEST_F(PasswordsAppTest, AnEditOfThePasswordKeepsTheItem)
{
    app->setCurrent(work);
    const Item before = vault.kept.value(work).item;
    app->edit();
    answer(Answer::Granted);
    ASSERT_EQ(editable, 1);
    EXPECT_TRUE(vault.log.isEmpty()) << "the sheet does not get the password there is";
    app->save(s("ana"), s("second-Secret-2"));
    settle();
    EXPECT_EQ(vault.log, QStringList{s("set ") + work});
    EXPECT_EQ(saved, 1);
    EXPECT_EQ(vault.kept.value(work).secret, QByteArray("second-Secret-2"));
    EXPECT_EQ(vault.kept.value(work).item.attributes, before.attributes);
    EXPECT_EQ(vault.kept.value(work).item.label, before.label);
    EXPECT_EQ(app->current(), work);
    // One confirmation, one edit.
    app->save(s("ana"), s("third"));
    settle();
    EXPECT_EQ(vault.log.size(), 1);
    // A sheet that was cancelled takes its confirmation with it.
    app->edit();
    answer(Answer::Granted);
    app->leaveEdit();
    app->save(s("ana"), s("third"));
    settle();
    EXPECT_EQ(vault.log.size(), 1);
    // Deleted elsewhere while the sheet was open: said, so that the sheet does not wait.
    app->edit();
    answer(Answer::Granted);
    vault.kept.remove(work);
    app->refresh();
    settle();
    said.clear();
    app->save(s("ana"), s("third"));
    EXPECT_EQ(said.size(), 1);
    EXPECT_EQ(saved, 1);
}

TEST_F(PasswordsAppTest, AnotherUserNameIsAnotherItemWithTheSameAttributes)
{
    app->setCurrent(work);
    Attributes attributes = vault.kept.value(work).item.attributes;
    app->edit();
    answer(Answer::Granted);
    app->save(s("a\nb"), QString());
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
    app->save(s("bob"), QString());
    settle();
    EXPECT_EQ(vault.log, (QStringList{s("read ") + work, s("add"), s("remove ") + work}));
    EXPECT_FALSE(vault.kept.contains(work));
    attributes.insert(s("user"), s("bob"));
    EXPECT_EQ(vault.kept.value(app->current()).item.attributes, attributes);
    EXPECT_EQ(vault.kept.value(app->current()).secret, QByteArray("gT7-qLm9pXe2"));
    EXPECT_EQ(vault.kept.value(app->current()).item.label, s("Sanaga : https://mail.example (bob)"));

    // A name that is there already is not overwritten, and a failure to add removes nothing.
    vault.login("https://mail.example", "eve", "hers", "work");
    app->refresh();
    settle();
    const int count = int(vault.kept.size());
    app->edit();
    answer(Answer::Granted);
    said.clear();
    app->save(s("eve"), s("x"));
    settle();
    EXPECT_EQ(said.size(), 1);
    vault.next = Vault::Result::Failed;
    app->save(s("zoe"), s("x"));
    settle();
    EXPECT_EQ(said.size(), 2);
    EXPECT_EQ(vault.kept.size(), count);
    // The sheet is still there: the same can be tried again.
    vault.next = Vault::Result::Ok;
    app->save(s("zoe"), s("x"));
    settle();
    EXPECT_EQ(said.size(), 2);
    EXPECT_EQ(app->entry().value(s("user")).toString(), s("zoe"));

    // A name with a character that turns the text is not taken; one that is already there keeps it while its password changes.
    const QString turned = vault.login("https://turned.example", "ana\u202e", "old");
    app->refresh();
    settle();
    app->setCurrent(turned);
    app->edit();
    answer(Answer::Granted);
    app->save(s("bob\u202e"), s("x"));
    settle();
    EXPECT_EQ(said.size(), 3);
    EXPECT_EQ(vault.kept.value(turned).secret, QByteArray("old"));
    app->save(s("ana\u202e"), s("new"));
    settle();
    EXPECT_EQ(said.size(), 3);
    EXPECT_EQ(vault.kept.value(turned).secret, QByteArray("new"));
}

TEST_F(PasswordsAppTest, ANewLoginIsOneSanagaFills)
{
    EXPECT_NE(app->problem(s("nothing"), s("bob")), QString());
    EXPECT_NE(app->problem(s("https://api.anthropic.com"), QString()), QString());
    EXPECT_NE(app->problem(s("mail.example"), s("ana")), QString());
    EXPECT_NE(app->problem(s("mail.example"), s("a\nb")), QString());
    EXPECT_NE(app->problem(s("mail.example"), s("a\u202e")), QString());
    EXPECT_EQ(app->problem(s("http://mail.example"), s("ana")), QString());
    app->add(s("mail.example"), s("ana"), s("overwritten?"));
    app->add(s("mail.example"), s("bob"), QString());
    settle();
    EXPECT_TRUE(vault.log.isEmpty());

    app->add(s(" https://Mail.example/inbox"), s("bob"), s("été-Secret-9"));
    settle();
    const FakeVault::Kept made = vault.kept.value(app->current());
    EXPECT_EQ(made.item.attributes, loginAttributes(s("https://mail.example"), s("bob")));
    EXPECT_EQ(made.item.label, s("Sanaga : https://mail.example (bob)"));
    EXPECT_EQ(made.secret, QByteArray("été-Secret-9"));
    EXPECT_EQ(confirmation.asked, 0);

    app->remove();
    settle();
    EXPECT_FALSE(vault.kept.contains(made.item.id));
    EXPECT_EQ(app->current(), QString());
    // A network place is read and deleted, never changed.
    app->setCurrent(place);
    app->edit();
    EXPECT_EQ(confirmation.asked, 0);
}

TEST_F(PasswordsAppTest, WeakAndReusedPasswordsAreCountedAfterTheConfirmation)
{
    app->check();
    EXPECT_FALSE(app->checked());
    answer(Answer::Granted);
    ASSERT_TRUE(app->checked());
    EXPECT_FALSE(vault.log.contains(s("read ") + place));
    // The same site in two profiles is one site.
    EXPECT_EQ(app->flagged(), 1);
    EXPECT_EQ(titles(), QStringList{s("www.shop.example")});
    EXPECT_TRUE(app->entries()->at(0).value(s("easy")).toBool());
    app->setOnlyFlagged(false);
    EXPECT_EQ(titles().size(), 4);

    // What changed since is no longer what was checked.
    vault.login("https://other.example", "ana", "gT7-qLm9pXe2");
    app->refresh();
    settle();
    EXPECT_FALSE(app->checked());
    app->check();
    answer(Answer::Granted);
    EXPECT_EQ(titles(), (QStringList{s("mail.example"), s("mail.example"), s("other.example"), s("www.shop.example")}));
    EXPECT_EQ(app->entries()->at(0).value(s("uses")).toInt(), 2);
    EXPECT_FALSE(app->entries()->at(0).value(s("easy")).toBool());
}

TEST_F(PasswordsAppTest, AnImportSaysWhatItWillDoThenDoesIt)
{
    const QString path = file("in.csv", "url,username,password\nhttps://mail.example,ana,gT7-qLm9pXe2\nhttps://www.shop.example,ana,better-Secret-3\nhttps://new.example,zoe,z-Secret-4\nandroid://x,ana,p\n");
    app->readFile(QUrl::fromLocalFile(path));
    answer(Answer::Granted);
    EXPECT_EQ(planned, (QList<QList<int>>{{1, 1, 2}}));
    // Only what is there for the same site and user was read; the rows hold no password.
    EXPECT_EQ(QSet<QString>(vault.log.cbegin(), vault.log.cend()), (QSet<QString>{s("read ") + mail, s("read ") + shop}));
    QStringList rows;
    for (int i = 0; i < app->plan()->count(); ++i) {
        const QVariantMap row = app->plan()->at(i);
        EXPECT_EQ(row.keys(), (QStringList{s("key"), s("site"), s("user"), s("what")}));
        rows.append(row.value(s("what")).toString() + QLatin1Char(' ') + row.value(s("site")).toString());
    }
    EXPECT_EQ(rows, (QStringList{s("changed https://www.shop.example"), s("added https://new.example"), s("same https://mail.example"), s("site android://x")}));
    EXPECT_EQ(vault.kept.value(shop).secret, QByteArray("password"));

    const Attributes before = vault.kept.value(shop).item.attributes;
    app->applyPlan();
    settle();
    EXPECT_EQ(imported, (QList<QList<int>>{{1, 1, 0}}));
    EXPECT_EQ(vault.kept.value(shop).secret, QByteArray("better-Secret-3"));
    EXPECT_EQ(vault.kept.value(shop).item.attributes, before);
    EXPECT_EQ(app->total(), 5);
    EXPECT_EQ(app->plan()->count(), 0);
    EXPECT_TRUE(QFile::exists(path));
    // Applied once.
    vault.log.clear();
    app->applyPlan();
    settle();
    EXPECT_TRUE(vault.log.isEmpty());

    // One that stops says how far it went, and does not offer the file to the Trash.
    app->readFile(QUrl::fromLocalFile(file("two.csv", "url,username,password\nhttps://new2.example,zoe,z\nhttps://new3.example,zoe,z\n")));
    answer(Answer::Granted);
    said.clear();
    imported.clear();
    vault.quick = 1;
    vault.then = Vault::Result::Failed;
    app->applyPlan();
    EXPECT_TRUE(app->importing());
    settle();
    ASSERT_TRUE(vault.held);
    std::exchange(vault.held, nullptr)();
    settle();
    ASSERT_EQ(said.size(), 1);
    EXPECT_TRUE(said.constFirst().contains(s("after 1 added and 0 changed"))) << qPrintable(said.constFirst());
    EXPECT_TRUE(imported.isEmpty());
    EXPECT_FALSE(app->importing());

    said.clear();
    for (const QByteArray &bytes : {QByteArray("not a list"), QByteArray("url,username,password\n"), QByteArray("\xff\xfe\x00")})
        app->readFile(QUrl::fromLocalFile(file("bad.csv", bytes)));
    app->readFile(QUrl::fromLocalFile(dir.path()));
    app->readFile(QUrl::fromLocalFile(dir.filePath(s("none.csv"))));
    app->readFile(QUrl(s("https://example.com/list.csv")));
    EXPECT_EQ(said.size(), 6);
    EXPECT_EQ(confirmation.asked, 2);
}

TEST_F(PasswordsAppTest, WhatTheBrowserSavedMeanwhileStays)
{
    vault.login("https://old.example", "ana", "old");
    vault.login("https://gone.example", "ana", "gone");
    app->refresh();
    settle();
    app->readFile(QUrl::fromLocalFile(file("in.csv", "url,username,password\nhttps://new.example,zoe,z\nhttps://saved.example,zoe,file\nhttps://www.shop.example,ana,file\n"
                                                      "https://old.example,ana,file\nhttps://gone.example,ana,file\n")));
    answer(Answer::Granted);
    EXPECT_EQ(planned, (QList<QList<int>>{{2, 3, 0}}));
    // While the sheet is open: one saved that was to be added, one changed again, one deleted.
    const QString saved = vault.login("https://saved.example", "zoe", "browser");
    vault.kept[shop].secret = "browser";
    vault.kept[shop].item.changed = ++vault.last;
    for (const QString &id : vault.kept.keys()) {
        if (vault.kept.value(id).secret == "gone")
            vault.kept.remove(id);
    }
    app->applyPlan();
    settle();
    EXPECT_EQ(imported, (QList<QList<int>>{{1, 1, 3}}));
    EXPECT_EQ(vault.kept.value(saved).secret, QByteArray("browser"));
    EXPECT_EQ(vault.kept.value(shop).secret, QByteArray("browser"));
    EXPECT_EQ(titles().filter(s("gone")).size(), 0);
    EXPECT_EQ(titles().filter(s("new.example")).size(), 1);
}

TEST_F(PasswordsAppTest, AnImportThatALockStoppedIsSaidAfterIt)
{
    const auto start = [&] {
        app->readFile(QUrl::fromLocalFile(file("in.csv", "url,username,password\nhttps://a.example,zoe,z\nhttps://b.example,zoe,z\nhttps://c.example,zoe,z\n")));
        answer(Answer::Granted);
        vault.quick = 1;
        said.clear();
        app->applyPlan();
        settle();
        ASSERT_TRUE(vault.held);
        sessionLock(true);
        std::exchange(vault.held, nullptr)();
        settle();
    };
    start();
    EXPECT_FALSE(app->importing());
    EXPECT_FALSE(app->working());
    EXPECT_TRUE(said.isEmpty());
    // The one the Vault was writing is there too, and the third is not.
    EXPECT_EQ(titles().size(), 4);
    sessionLock(false);
    ASSERT_EQ(said.size(), 1);
    EXPECT_TRUE(said.constFirst().contains(s("after 2 added and 0 changed"))) << qPrintable(said.constFirst());
    EXPECT_TRUE(said.constFirst().contains(s("in clear")));
    EXPECT_TRUE(imported.isEmpty());
    // Once.
    sessionLock(true);
    sessionLock(false);
    EXPECT_EQ(said.size(), 1);
    // The question about a file that was imported waits behind the lock.
    const QString path = file("done.csv", "url,username,password\nhttps://d.example,zoe,z\n");
    app->readFile(QUrl::fromLocalFile(path));
    answer(Answer::Granted);
    app->applyPlan();
    settle();
    ASSERT_EQ(imported.size(), 1);
    sessionLock(true);
    sessionLock(false);
    said.clear();
    app->trashFile();
    EXPECT_EQ(said.size(), 1);
}

TEST_F(PasswordsAppTest, AnExportIsForItsOwnerAlone)
{
    const QString out = file("out.csv", "old");
    QFile::setPermissions(out, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    app->exportTo(QUrl::fromLocalFile(out));
    EXPECT_TRUE(vault.log.isEmpty());
    answer(Answer::Granted);
    QFile f(out);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    EXPECT_EQ(f.readAll(),
              QByteArray("name,url,username,password\n\"mail.example\",\"https://mail.example\",\"ana\",\"gT7-qLm9pXe2\"\n"
                         "\"mail.example\",\"https://mail.example\",\"ana\",\"gT7-qLm9pXe2\"\n\"www.shop.example\",\"https://www.shop.example\",\"ana\",\"password\"\n"));
    EXPECT_EQ(f.permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther), 0);
    said.clear();
    app->exportTo(QUrl::fromLocalFile(dir.filePath(s("not/there.csv"))));
    answer(Answer::Granted);
    EXPECT_EQ(said.size(), 1);
}

TEST_F(PasswordsAppTest, TheVaultCanBeLockedOrAway)
{
    vault.locked = true;
    app->refresh();
    settle();
    EXPECT_EQ(app->state(), s("locked"));
    EXPECT_EQ(app->entries()->count(), 0);
    vault.next = Vault::Result::Locked;
    said.clear();
    app->unlock();
    settle();
    EXPECT_EQ(app->state(), s("locked"));
    EXPECT_TRUE(said.isEmpty());
    vault.next = Vault::Result::Ok;
    app->unlock();
    settle();
    EXPECT_EQ(app->state(), s("ready"));
    EXPECT_EQ(app->entries()->count(), 4);

    vault.next = Vault::Result::Locked;
    app->setCurrent(mail);
    app->reveal();
    answer(Answer::Granted);
    EXPECT_EQ(app->shown(), QString());
    EXPECT_EQ(said.size(), 1);
    vault.next = Vault::Result::Absent;
    app->refresh();
    settle();
    EXPECT_EQ(app->state(), s("absent"));
    EXPECT_EQ(app->entries()->count(), 0);
}

TEST_F(PasswordsAppTest, TheSessionsLockLetsEverythingGo)
{
    const auto lock = [&] { sessionLock(true); };
    app->setCurrent(mail);
    app->copyPassword();
    answer(Answer::Granted);
    EXPECT_EQ(clipboard(), s("gT7-qLm9pXe2"));
    app->reveal();
    answer(Answer::Granted);
    app->check();
    answer(Answer::Granted);
    app->readFile(QUrl::fromLocalFile(file("in.csv", "url,username,password\nhttps://new.example,zoe,z\n")));
    answer(Answer::Granted);
    EXPECT_EQ(app->plan()->count(), 1);
    app->edit();
    answer(Answer::Granted);
    lock();
    EXPECT_EQ(away, 1);
    EXPECT_EQ(clipboard(), QString());
    EXPECT_EQ(app->shown(), QString());
    EXPECT_FALSE(app->checked());
    EXPECT_EQ(app->plan()->count(), 0);
    vault.log.clear();
    app->save(s("ana"), s("x"));
    app->applyPlan();
    settle();
    EXPECT_TRUE(vault.log.isEmpty());

    // An answer that comes from before the lock opens nothing after it.
    app->reveal();
    app->setFront(false);
    lock();
    confirmation.answer(Answer::Granted);
    app->setFront(true);
    settle();
    EXPECT_TRUE(vault.log.isEmpty());
    EXPECT_EQ(app->shown(), QString());
    // Neither does a long reading that was under way.
    const QString out = dir.filePath(s("out.csv"));
    vault.slow = true;
    app->exportTo(QUrl::fromLocalFile(out));
    answer(Answer::Granted);
    ASSERT_TRUE(vault.held);
    lock();
    std::exchange(vault.held, nullptr)();
    settle();
    EXPECT_FALSE(vault.held);
    EXPECT_FALSE(QFile::exists(out));
    EXPECT_FALSE(app->working());
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // The settings of the test, not of whoever runs it.
    const QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
    QGuiApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
