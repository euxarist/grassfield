// What a synchronisation decides (docs/specs/passwords.md, "Between devices"): the newer one wins and the other is kept, what was deleted is deleted, and
// what is only missing is not.
#include "kdbxentries.h"
#include "syncplan.h"

#include <gtest/gtest.h>

#include <algorithm>

using namespace passwords;
using kdbx::changedAt;
using L = QLatin1StringView;

namespace {

QString s(const char *text)
{
    return QString::fromUtf8(text);
}

Entry login(const char *id, const char *site, const char *user, qint64 changed, const char *profile = "", qint64 made = 50)
{
    Attributes attributes = loginAttributes(s(site), s(user));
    attributes.insert(s("profile"), s(profile));
    Entry out;
    entryOf({s(id), attributes, {}, changed, false, made}, &out);
    return out;
}

} // namespace

class SyncPlanTest : public testing::Test
{
protected:
    void SetUp() override
    {
        kdbx::Kdf kdf;
        kdf.memory = 16 * 1024, kdf.passes = 1, kdf.lanes = 1;
        file = kdbx::File::make("word", s("x"), kdf);
    }
    QString put(const char *url, const char *user, const char *password, qint64 changed)
    {
        kdbx::Node *entry = kdbx::addEntry(*file, changed);
        kdbx::setField(*entry, kdbx::kUrl, url);
        kdbx::setField(*entry, kdbx::kUser, user);
        kdbx::setField(*entry, kdbx::kPassword, password);
        return entry->value(L("UUID"));
    }
    kdbx::Node *at(const QString &uuid)
    {
        for (const kdbx::Place &place : kdbx::places(*file)) {
            if (place.uuid == uuid && !place.binned)
                return place.entry;
        }
        return nullptr;
    }
    std::unique_ptr<SyncPlan> plan(const QList<Entry> &items, const QHash<QString, QByteArray> &secrets, QList<Pair> pairs = {}, SyncPlan::Gone gone = SyncPlan::Gone::Ask, bool older = false)
    {
        // (what login() says of them)
        for (Pair &pair : pairs)
            pair.itemMade = pair.itemMade > 0 ? pair.itemMade : 50;
        auto out = std::make_unique<SyncPlan>(*file, items, pairs, 9000, gone, older);
        const QStringList needed = out->needed();
        EXPECT_TRUE(std::all_of(needed.cbegin(), needed.cend(), [&](const QString &id) { return secrets.contains(id); })) << qPrintable(needed.join(QLatin1Char(' ')));
        out->run(secrets);
        return out;
    }

    std::unique_ptr<kdbx::File> file;
};

TEST_F(SyncPlanTest, TheFirstTime)
{
    const QString there = put("https://there.example/login?x=1", "bob", "there's", 500), both = put("shared.example", "ana", "same", 500), older = put("https://older.example", "ana", "older", 100),
                  newer = put("https://newer.example", "ana", "newer", 900);
    const auto done = plan({login("1", "https://here.example", "ana", 300), login("2", "https://shared.example", "ana", 300), login("3", "https://older.example", "ana", 300), login("4", "https://newer.example", "ana", 300)},
                           {{s("1"), "here's"}, {s("2"), "same"}, {s("3"), "the Vault's"}, {s("4"), "the Vault's"}});
    EXPECT_TRUE(done->fileChanged);
    // The same site and user is the same login, whatever is after the host.
    ASSERT_EQ(done->settled.size(), 1);
    EXPECT_EQ(done->settled.at(0).uuid, both);
    // Here only: a new entry, in the fields that a phone fills from.
    EXPECT_EQ(done->sent, 2);
    ASSERT_EQ(done->waiting.size(), 2);
    const auto one = std::find_if(done->waiting.cbegin(), done->waiting.cend(), [](const Pair &pair) { return pair.item == s("1"); });
    ASSERT_NE(one, done->waiting.cend());
    const kdbx::Node *made = at(one->uuid);
    ASSERT_NE(made, nullptr);
    EXPECT_EQ(kdbx::field(*made, kdbx::kTitle), "here.example");
    EXPECT_EQ(kdbx::field(*made, kdbx::kUrl), "https://here.example");
    EXPECT_EQ(kdbx::field(*made, kdbx::kUser), "ana");
    EXPECT_EQ(kdbx::field(*made, kdbx::kPassword), "here's");
    EXPECT_EQ(changedAt(*made), 300);
    // The Vault's is newer: the entry has it, and the one it had is in its history.
    EXPECT_EQ(kdbx::field(*at(older), kdbx::kPassword), "the Vault's");
    ASSERT_EQ(at(older)->child(L("History"))->children.size(), 1u);
    EXPECT_EQ(kdbx::field(*at(older)->child(L("History"))->children[0], kdbx::kPassword), "older");
    // The file's is newer: the Vault gets it, once the file has kept the Vault's.
    EXPECT_EQ(done->received, 2);
    for (const SyncPlan::Write &write : std::as_const(done->writes)) {
        EXPECT_FALSE(write.removes());
        if (write.uuid == newer) {
            EXPECT_EQ(write.item, s("4"));
            EXPECT_EQ(write.secret, "newer");
            EXPECT_TRUE(write.needsFile);
        } else {
            EXPECT_EQ(write.uuid, there);
            EXPECT_EQ(write.attributes, loginAttributes(s("https://there.example"), s("bob")));
            EXPECT_EQ(write.secret, "there's");
            EXPECT_FALSE(write.needsFile);
        }
    }
    EXPECT_EQ(kdbx::field(*at(newer)->child(L("History"))->children[0], kdbx::kPassword), "the Vault's");
}

TEST_F(SyncPlanTest, AChangeGoesTheWayItCame)
{
    const QString a = put("https://a.example", "ana", "old a", 100), b = put("https://b.example", "ana", "new b", 700), c = put("https://c.example", "ana", "c", 100);
    const QList<Pair> pairs{{a, s("1"), 100, 100}, {b, s("2"), 100, 100}, {c, s("3"), 100, 100}};
    const auto done = plan({login("1", "https://a.example", "ana", 300), login("2", "https://b.example", "ana", 100), login("3", "https://c.example", "ana", 100)}, {{s("1"), "new a"}, {s("2"), "old b"}}, pairs);
    EXPECT_EQ(done->sent, 1);
    EXPECT_EQ(kdbx::field(*at(a), kdbx::kPassword), "new a");
    EXPECT_EQ(done->received, 1);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).item, s("2"));
    EXPECT_FALSE(done->writes.at(0).needsFile) << "the Vault's did not change: the other device has its history";
    // What did not move is not read.
    ASSERT_EQ(done->settled.size(), 1);
    EXPECT_EQ(done->settled.at(0).uuid, c);
}

// The clock of this computer is an hour late: what it changes since the last time still goes, with a date after the one it replaces.
TEST_F(SyncPlanTest, AClockThatIsLate)
{
    const QString a = put("https://a.example", "ana", "old", 5000);
    const auto done = plan({login("1", "https://a.example", "ana", 1400)}, {{s("1"), "new"}}, {{a, s("1"), 1000, 5000}});
    EXPECT_EQ(done->sent, 1);
    EXPECT_EQ(kdbx::field(*at(a), kdbx::kPassword), "new");
    EXPECT_GT(changedAt(*at(a)), 5000);
}

TEST_F(SyncPlanTest, WhatWasDeleted)
{
    const QString here = put("https://here.example", "ana", "x", 100), kept = put("https://kept.example", "ana", "changed there", 600), there = put("https://there.example", "ana", "x", 100),
                  back = put("https://back.example", "ana", "x", 100), missing = put("https://missing.example", "ana", "x", 100);
    for (const kdbx::Place &place : kdbx::places(*file)) {
        if (place.uuid == there || place.uuid == back)
            kdbx::removeEntry(*file, place, 500);
    }
    // An older copy of the file came back: the entry is not there, and nothing says that it was deleted.
    kdbx::Node *group = file->root->child(L("Root"))->child(L("Group"));
    group->children.erase(std::remove_if(group->children.begin(), group->children.end(), [&](const auto &one) { return one->value(L("UUID")) == missing; }), group->children.end());
    const QList<Pair> pairs{{here, s("gone 1"), 100, 100}, {kept, s("gone 2"), 100, 100}, {there, s("3"), 100, 100}, {back, s("4"), 100, 100}, {missing, s("5"), 100, 100}};
    const auto done = plan({login("3", "https://there.example", "ana", 100), login("4", "https://back.example", "ana", 700), login("5", "https://missing.example", "ana", 100)},
                           {{s("4"), "changed here"}, {s("5"), "x"}}, pairs);
    EXPECT_EQ(at(here), nullptr);
    EXPECT_TRUE(kdbx::gone(*file).contains(here));
    // A change is worth more than a deletion, on both sides.
    EXPECT_NE(at(kept), nullptr);
    ASSERT_EQ(done->writes.size(), 2);
    for (const SyncPlan::Write &write : std::as_const(done->writes)) {
        if (write.removes())
            EXPECT_EQ(write.item, s("3"));
        else
            EXPECT_EQ(write.secret, "changed there");
    }
    EXPECT_EQ(done->sent, 2) << "the one that was changed here, and the one that is only missing there";
    EXPECT_EQ(done->removed, 2);
}

// Whoever carries the file puts back the one of last week, whole and with the right password: what it says is older than what was known.
TEST_F(SyncPlanTest, AFileFromBeforeChangesNothingHere)
{
    const QString there = put("https://a.example", "ana", "last week's", 100), also = put("https://b.example", "ana", "last week's too", 100);
    const auto done = plan({login("1", "https://a.example", "ana", 410), login("2", "https://b.example", "ana", 450)}, {{s("1"), "today's"}, {s("2"), "just changed"}},
                           {{there, s("1"), 410, 400}, {also, s("2"), 410, 400}});
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->sent, 2);
    EXPECT_EQ(kdbx::field(*at(there), kdbx::kPassword), "today's");
    EXPECT_EQ(kdbx::field(*at(also), kdbx::kPassword), "just changed");
    EXPECT_GE(changedAt(*at(there)), 400) << "the other devices do not take it for an old one";
    // What it said is in the history, in case it was a wish.
    ASSERT_NE(at(there)->child(L("History")), nullptr);
    EXPECT_EQ(kdbx::field(*at(there)->child(L("History"))->children.at(0), kdbx::kPassword), "last week's");
}

// Most of them at once: nobody deletes so, and a keyring made again looks like it.
TEST_F(SyncPlanTest, MostOfThemAtOnce)
{
    QList<Pair> pairs;
    for (int i = 0; i < 10; ++i)
        pairs.append({put(qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", "x", 100), QString::number(i), 100, 100});
    const QList<Entry> left{login("0", "https://s0.example", "ana", 100)};
    auto done = plan(left, {}, pairs);
    EXPECT_EQ(done->goneFromVault, 9);
    EXPECT_FALSE(done->fileChanged);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->settled.size(), 10) << "still known: the question comes again";
    done = plan(left, {}, pairs, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->received, 9);
    EXPECT_FALSE(done->fileChanged);
    done = plan(left, {}, pairs, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 9);
    EXPECT_EQ(kdbx::places(*file).size(), 1);
    // The other way: they are all gone from the file.
    QList<Entry> items;
    QHash<QString, QByteArray> secrets;
    for (int i = 1; i < 10; ++i) {
        items.append(login(qPrintable(QString::number(i)), qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", 100));
        secrets.insert(QString::number(i), "x");
    }
    items.append(left);
    done = plan(items, {}, pairs);
    EXPECT_EQ(done->goneFromFile, 9);
    EXPECT_TRUE(done->writes.isEmpty() && !done->fileChanged);
    done = plan(items, {}, pairs, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->writes.size(), 9);
    done = plan(items, secrets, pairs, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->sent, 9);
    EXPECT_EQ(kdbx::places(*file).size(), 10);
}

// The items of the Vault have numbers, and a keyring that is made again begins with the first one: the pairs of before are of nobody there.
TEST_F(SyncPlanTest, ANumberThatIsAnotherLogin)
{
    QList<Pair> pairs;
    QList<Entry> items;
    QHash<QString, QByteArray> secrets;
    for (int i = 0; i < 12; ++i)
        pairs.append({put(qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", "theirs", 100), QString::number(i), 100, 100, 50, 100});
    for (int i = 0; i < 8; ++i) {
        items.append(login(qPrintable(QString::number(i)), qPrintable(QStringLiteral("https://new%1.example").arg(i)), "ana", 800, "", 800));
        secrets.insert(QString::number(i), "new");
    }
    auto done = plan(items, secrets, pairs);
    EXPECT_EQ(done->goneFromVault, 12);
    EXPECT_EQ(done->removed, 0);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->sent, 8) << "the new ones are added";
    int kept = 0;
    for (const kdbx::Place &place : kdbx::places(*file))
        kept += kdbx::field(*place.entry, kdbx::kPassword) == "theirs" && !place.binned;
    EXPECT_EQ(kept, 12);
    EXPECT_EQ(kdbx::places(*file).size(), 20);
    // The question waits, now that most pairs are of the new ones.
    pairs = done->settled + done->waiting;
    ASSERT_EQ(pairs.size(), 20);
    done = plan(items, {}, pairs);
    EXPECT_EQ(done->goneFromVault, 12);
    EXPECT_FALSE(done->fileChanged);
    done = plan(items, {}, pairs, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->received, 12);
    EXPECT_FALSE(done->fileChanged);

    // One login deleted, and another one that has its number since: they are two.
    const QString a = pairs.at(0).uuid;
    items = {login("0", "https://other.example", "bob", 900, "", 900)};
    for (int i = 1; i < 12; ++i)
        items.append(login(qPrintable(QString::number(i)), qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", 100));
    pairs = pairs.first(12);
    for (Pair &pair : pairs)
        pair.asked = false;
    done = plan(items, {{s("0"), "bob's"}}, pairs);
    EXPECT_EQ(done->removed, 1);
    EXPECT_EQ(done->sent, 1);
    EXPECT_EQ(at(a), nullptr);
    ASSERT_EQ(done->waiting.size(), 1);
    EXPECT_NE(done->waiting.at(0).uuid, a);
}

// However few they were: a Vault where none of them is left is another Vault.
TEST_F(SyncPlanTest, NothingThatWasKnownIsLeft)
{
    QList<Pair> pairs;
    for (int i = 0; i < 3; ++i)
        pairs.append({put(qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", "x", 100), QString::number(i), 100, 100, 50, 100});
    auto done = plan({}, {}, pairs);
    EXPECT_EQ(done->goneFromVault, 3);
    EXPECT_FALSE(done->fileChanged);
    // The browser saves one, the first of them again: it is there, and the two others still wait for the answer.
    done = plan({login("7", "https://s0.example", "ana", 700, "", 700)}, {{s("7"), "saved"}}, done->settled);
    EXPECT_EQ(done->goneFromVault, 2);
    EXPECT_EQ(done->removed, 0);
    EXPECT_EQ(done->sent, 1);
    EXPECT_EQ(kdbx::places(*file).size(), 3) << "the same site and user name is the same entry";
    const QList<Pair> known = done->settled + done->waiting;
    done = plan({login("7", "https://s0.example", "ana", 700, "", 700)}, {}, known);
    EXPECT_EQ(done->goneFromVault, 2) << "one that is known is there now, and the question is the same";
    EXPECT_FALSE(done->fileChanged);
    done = plan({login("7", "https://s0.example", "ana", 700, "", 700)}, {}, known, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 2);
    EXPECT_EQ(kdbx::places(*file).size(), 1);
}

// Deleted, taken back, and then the file from between the two is there again.
TEST_F(SyncPlanTest, ADeletionThatWasTakenBack)
{
    const QString a = put("https://a.example", "ana", "x", 100), b = put("https://b.example", "ana", "x", 100);
    const QList<Entry> items{login("1", "https://a.example", "ana", 100), login("2", "https://b.example", "ana", 100)};
    const QHash<QString, QByteArray> secrets{{s("1"), "x"}, {s("2"), "x"}};
    for (const kdbx::Place &place : kdbx::places(*file)) {
        if (place.uuid == a)
            kdbx::removeEntry(*file, place, 500);
    }
    // It was seen there at 600: what says that it went at 500 is an old file, or one that began as such.
    auto done = plan(items, secrets, {{a, s("1"), 100, 100, 50, 600}, {b, s("2"), 100, 100, 50, 100}});
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->sent, 1) << "and it is there again";
    for (const kdbx::Place &place : kdbx::places(*file)) {
        if (place.uuid != b)
            kdbx::removeEntry(*file, place, 500);
    }
    // The program that took it back did not say when: the file as a whole is from before.
    const QList<Pair> pairs{{a, s("1"), 100, 100, 50, 100}, {b, s("2"), 100, 100, 50, 100}};
    done = plan(items, secrets, pairs, SyncPlan::Gone::Ask, true);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->sent, 1);
    // Else a deletion is one.
    for (const kdbx::Place &place : kdbx::places(*file)) {
        if (place.uuid != b)
            kdbx::removeEntry(*file, place, 500);
    }
    done = plan(items, secrets, pairs);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_TRUE(done->writes.at(0).removes());
}

TEST_F(SyncPlanTest, WhatIsNoLoginStaysWhereItIs)
{
    put("", "ana", "no address", 100);
    put("https://empty.example", "ana", "", 100);
    put("sftp://nas.example", "ana", "x", 100);
    put("https://two.example", "ana", "on two\nlines", 100);
    put("https://ref.example", "ana", "{REF:P@I:46C9B1FFBD4ABC4BBB260C6190BAD20C}", 100);
    put("https://turned.example", "ana\u202e", "x", 100);
    const QString template_ = put("https://template.example", "ana", "x", 100);
    kdbx::Node *group = file->root->child(L("Root"))->child(L("Group"))->add(s("Group"));
    group->add(s("UUID"), s("AAAAAAAAAAAAAAAAAAAACQ=="));
    file->root->child(L("Meta"))->set(L("EntryTemplatesGroup"), s("AAAAAAAAAAAAAAAAAAAACQ=="));
    group->add(at(template_)->clone());
    kdbx::Node *top = file->root->child(L("Root"))->child(L("Group"));
    top->children.erase(std::find_if(top->children.begin(), top->children.end(), [&](const auto &one) { return one->value(L("UUID")) == template_; }));
    Entry place;
    place.id = s("net"), place.kind = s("network"), place.site = s("smb://nas"), place.user = s("ana");
    // (an old item with nothing in it, and a name that no XML can hold)
    const auto done = plan({place, login("1", "https://nothing.example", "ana", 100), login("2", "https://bell.example", "a\x07na", 100)}, {{s("1"), ""}});
    EXPECT_FALSE(done->fileChanged);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->sent + done->received + done->removed, 0);
}

TEST_F(SyncPlanTest, OneNameSeveralTimes)
{
    // Two items of the Vault for one login: the newest is the one that counts, whichever was known.
    const QString there = put("https://two.example", "ana", "old", 100);
    for (const bool first : {true, false}) {
        const Entry old = login("1", "https://two.example", "ana", 100), saved = login("2", "https://two.example", "ana", 300);
        const auto done = plan(first ? QList<Entry>{old, saved} : QList<Entry>{saved, old}, {{s("2"), first ? "saved" : "saved again"}}, {{there, s("1"), 100, 100}});
        EXPECT_EQ(done->sent, 1);
        EXPECT_EQ(kdbx::field(*at(there), kdbx::kPassword), first ? "saved" : "saved again");
        ASSERT_EQ(done->waiting.size(), 1);
        EXPECT_EQ(done->waiting.at(0).item, s("2"));
        EXPECT_EQ(kdbx::places(*file).size(), 1);
        kdbx::setChanged(*at(there), 100);
    }
    for (const kdbx::Place &place : kdbx::places(*file))
        kdbx::removeEntry(*file, place, 1);

    // Two entries of the file.
    put("https://a.example", "ana", "older", 100);
    const QString newer = put("https://a.example/login", "ana", "newer", 200);
    const auto done = plan({}, {});
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).uuid, newer);
}

TEST_F(SyncPlanTest, AProfileAndANameThatChanges)
{
    // A login of another profile of the browser is another login, and says so in a field of ours.
    const auto done = plan({login("1", "https://a.example", "ana", 100), login("2", "https://a.example", "ana", 100, "work")}, {{s("1"), "mine"}, {s("2"), "theirs"}});
    ASSERT_EQ(done->waiting.size(), 2);
    QHash<QString, QString> profiles;
    for (const Pair &pair : std::as_const(done->waiting))
        profiles.insert(pair.item, QString::fromUtf8(kdbx::field(*at(pair.uuid), kdbx::kProfile)));
    EXPECT_EQ(profiles, (QHash<QString, QString>{{s("1"), {}}, {s("2"), s("work")}}));

    // Its user name was changed on the phone: another item, with what the browser wrote of the first one, then the first goes.
    const Pair work = done->waiting.at(done->waiting.at(0).item == s("2") ? 0 : 1), main = done->waiting.at(done->waiting.at(0).item == s("1") ? 0 : 1);
    kdbx::setField(*at(work.uuid), kdbx::kUser, "ana.b");
    kdbx::setChanged(*at(work.uuid), 900);
    const auto after = plan({login("1", "https://a.example", "ana", 100), login("2", "https://a.example", "ana", 100, "work")}, {{s("2"), "theirs"}}, {main, work});
    ASSERT_EQ(after->writes.size(), 1);
    EXPECT_EQ(after->writes.at(0).item, s("2"));
    Attributes attributes = loginAttributes(s("https://a.example"), s("ana.b"));
    attributes.insert(s("profile"), s("work"));
    EXPECT_EQ(after->writes.at(0).attributes, attributes);
    EXPECT_FALSE(after->writes.at(0).removes());

    // To a name that another login has here: neither is written over.
    kdbx::setField(*at(work.uuid), kdbx::kUser, "ana");
    kdbx::setField(*at(work.uuid), kdbx::kProfile, "");
    kdbx::setChanged(*at(work.uuid), 950);
    const auto taken = plan({login("1", "https://a.example", "ana", 100), login("2", "https://a.example", "ana", 100, "work")}, {{s("2"), "theirs"}}, {main, work});
    EXPECT_TRUE(taken->writes.isEmpty());
    EXPECT_FALSE(taken->fileChanged);
}
