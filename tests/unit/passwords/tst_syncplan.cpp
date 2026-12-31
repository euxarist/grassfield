// What a synchronisation decides (docs/specs/passwords.md, "Between devices"): the newer one wins and the other is kept, what was deleted is deleted, and
// what is only missing is not.
#include "kdbxentries.h"
#include "syncplan.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <functional>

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
        file = kdbx::File::make("word", s("x"), kdf, 1); // (long before what these tests say)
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
    // As the state has them when a question counts all of them.
    static QList<Pair> named(QList<Pair> pairs)
    {
        for (Pair &pair : pairs)
            pair.asked = pair.named = true;
        return pairs;
    }
    std::unique_ptr<SyncPlan> plan(const QList<Entry> &items, const QHash<QString, QByteArray> &secrets, QList<Pair> pairs = {}, SyncPlan::Gone gone = SyncPlan::Gone::Ask, bool older = false, const QList<Pair> &begun = {})
    {
        // (what login() says of them)
        for (Pair &pair : pairs)
            pair.itemMade = pair.itemMade > 0 ? pair.itemMade : 50;
        auto out = std::make_unique<SyncPlan>(*file, items, pairs, 9000, gone, older, begun);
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
    EXPECT_TRUE(done->writes.at(0).needsFile) << "whoever wrote it there kept nothing of what it was";
    EXPECT_TRUE(kdbx::holds(*at(b), "old b"));
    // What did not move is not read.
    ASSERT_EQ(done->settled.size(), 1);
    EXPECT_EQ(done->settled.at(0).uuid, c);
    // The history has it: nothing is to be written for the Vault to follow.
    kdbx::setChanged(*at(b), 800);
    const auto again = plan({login("2", "https://b.example", "ana", 100)}, {{s("2"), "old b"}}, {{b, s("2"), 100, 100}});
    ASSERT_EQ(again->writes.size(), 3);
    EXPECT_FALSE(again->fileChanged);
    EXPECT_FALSE(std::any_of(again->writes.cbegin(), again->writes.cend(), [](const SyncPlan::Write &write) { return write.needsFile; }));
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
    // What this one deletes is what it knew, whenever it says so; what comes back has its own number.
    EXPECT_EQ(kdbx::gone(*file).value(here), 101);
    EXPECT_NE(at(missing), nullptr);
    EXPECT_NE(at(back), nullptr);
}

// The entry that was known is missing, and another one has its login: another device deletes the one that it knows, so that one comes back, and stays.
TEST_F(SyncPlanTest, AMissingEntryWithATwin)
{
    const QString known = put("https://a.example", "ana", "known", 200), twin = put("https://a.example", "ana", "older", 100);
    const auto all = file->write();
    kdbx::Node *group = file->root->child(L("Root"))->child(L("Group"));
    group->children.erase(std::find_if(group->children.begin(), group->children.end(), [&](const auto &one) { return one->value(L("UUID")) == known; }));
    const auto done = plan({login("1", "https://a.example", "ana", 210)}, {{s("1"), "known"}}, {{known, s("1"), 210, 200, 50, 200}});
    EXPECT_TRUE(done->writes.isEmpty());
    ASSERT_EQ(kdbx::places(*file).size(), 1);
    ASSERT_NE(at(known), nullptr);
    EXPECT_EQ(changedAt(*at(known)), 200);
    EXPECT_TRUE(kdbx::holds(*at(known), "older"));
    EXPECT_EQ(done->waiting.value(0).uuid, known);
    // Deleted here now: nothing of it is left anywhere, whichever of the two the other device has.
    plan({login("2", "https://b.example", "ana", 100)}, {{s("2"), "b"}}, done->waiting + QList<Pair>{{s("bbbb"), s("2"), 100, 100}});
    EXPECT_EQ(at(known), nullptr);
    kdbx::Error error = kdbx::Error::None;
    const auto other = kdbx::File::read(all, "word", &error);
    kdbx::absorb(*other, *file);
    const QList<kdbx::Place> left = kdbx::places(*other);
    EXPECT_FALSE(std::any_of(left.cbegin(), left.cend(), [&](const kdbx::Place &place) { return place.uuid == known || place.uuid == twin; }));
}

// It was deleted there by somebody who had not seen the last change of it.
TEST_F(SyncPlanTest, ADeletionOlderThanTheLastChange)
{
    const QString a = put("https://a.example", "ana", "x", 100);
    kdbx::removeEntry(*file, kdbx::places(*file).at(0), 500);
    auto done = plan({login("1", "https://a.example", "ana", 610)}, {{s("1"), "changed at 600"}}, {{a, s("1"), 610, 600, 50, 100}});
    EXPECT_TRUE(done->writes.isEmpty()) << "nothing is deleted here";
    ASSERT_NE(at(a), nullptr);
    EXPECT_EQ(kdbx::field(*at(a), kdbx::kPassword), "changed at 600");
    EXPECT_EQ(changedAt(*at(a)), 600);
    // One who had seen it.
    kdbx::removeEntry(*file, kdbx::places(*file).at(0), 601);
    done = plan({login("1", "https://a.example", "ana", 610)}, {}, {{a, s("1"), 610, 600, 50, 100}});
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_TRUE(done->writes.at(0).removes());
}

// The keyring of an earlier day was put back: a login is older than it was. The file has the last word, and what is not in the Vault is asked about.
TEST_F(SyncPlanTest, AnOldVault)
{
    const QString a = put("https://a.example", "ana", "today's", 400), b = put("https://b.example", "ana", "saved since", 500);
    auto before = kdbx::version(*at(a));
    kdbx::setField(*before, kdbx::kPassword, "last week's");
    kdbx::setChanged(*before, 100);
    kdbx::remember(*file, *at(a), std::move(before));
    QList<Pair> pairs{{a, s("1"), 410, 400}, {b, s("2"), 510, 500}};
    for (int i = 0; i < 6; ++i)
        pairs.append({put(qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", "x", 100), s("s%1").arg(i), 100, 100});
    QList<Entry> items{login("1", "https://a.example", "ana", 110)};
    for (int i = 0; i < 6; ++i)
        items.append(login(qPrintable(s("s%1").arg(i)), qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", 100));
    auto done = plan(items, {{s("1"), "last week's"}}, pairs);
    EXPECT_FALSE(done->fileChanged);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).item, s("1"));
    EXPECT_EQ(done->writes.at(0).secret, "today's");
    EXPECT_EQ(done->goneFromVault, 1) << "one of eight, and it is asked all the same";
    done = plan(items, {{s("1"), "last week's"}}, pairs, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->received, 2);
    // A clock that was ahead, and is right again: the password that nobody has seen is the new one, whatever its date.
    items[0] = login("1", "https://a.example", "ana", 300);
    pairs.removeAt(1);
    kdbx::removeEntry(*file, kdbx::places(*file).at(0).uuid == b ? kdbx::places(*file).at(0) : kdbx::places(*file).at(1), 500);
    done = plan(items, {{s("1"), "just saved"}}, pairs);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(kdbx::field(*at(a), kdbx::kPassword), "just saved");
    EXPECT_EQ(changedAt(*at(a)), 401);
    // With a file from before as well nothing of the kind is proved, and neither has the date of the password that both lack.
    SetUp();
    const QString old = put("https://a.example", "ana", "last month's", 90), same = put("https://b.example", "ana", "last month's", 90);
    done = plan({login("1", "https://a.example", "ana", 110), login("2", "https://b.example", "ana", 100)}, {{s("1"), "last week's"}, {s("2"), "last month's"}}, {{old, s("1"), 410, 400}, {same, s("2"), 410, 400}}, SyncPlan::Gone::Ask, true);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(kdbx::field(*at(old), kdbx::kPassword), "last week's");
    EXPECT_EQ(changedAt(*at(old)), 110);
    EXPECT_EQ(changedAt(*at(same)), 90);
    // Unless the clock was wrong: what was just saved is dated before all that the file has. It stays in the history, whose oldest versions go first.
    SetUp();
    const QString full = put("https://a.example", "ana", "last month's", 90);
    for (int i = 0; i < 12; ++i) {
        auto version = kdbx::version(*at(full));
        kdbx::setField(*version, kdbx::kPassword, "one of " + QByteArray::number(i));
        kdbx::setChanged(*version, 60 + i);
        kdbx::remember(*file, *at(full), std::move(version));
    }
    done = plan({login("1", "https://a.example", "ana", 20)}, {{s("1"), "just saved"}}, {{full, s("1"), 410, 400}}, SyncPlan::Gone::Ask, true);
    EXPECT_EQ(kdbx::field(*at(full), kdbx::kPassword), "last month's");
    EXPECT_TRUE(kdbx::holds(*at(full), "just saved"));
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_TRUE(done->writes.at(0).needsFile);
}

// The entry that was known is missing from the file, which is not one of before, and another one has its login: a Vault from before does not win over it by the date of the one that is missing.
TEST_F(SyncPlanTest, AnOldVaultWhoseEntryIsMissing)
{
    const QString other = put("https://a.example", "ana", "today's", 390);
    const auto done = plan({login("1", "https://a.example", "ana", 100)}, {{s("1"), "last month's"}}, {{s("AAAAAAAAAAAAAAAAAAAAAA=="), s("1"), 410, 400}});
    EXPECT_EQ(kdbx::field(*at(other), kdbx::kPassword), "today's");
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).secret, "today's");
}

// The entry that was known is not in a file from before, and another one has its login there: the two do not become one, whichever number would stay.
TEST_F(SyncPlanTest, AnOldVaultWithoutItsEntry)
{
    for (const char byte : {'\xcf', '\xf8'}) { // (their numbers begin with z and with +: after and before most others)
        SetUp();
        const QString known = QString::fromLatin1(QByteArray(16, byte).toBase64()), there = put("https://a.example", "ana", "last week's", 455);
        const auto done = plan({login("1", "https://a.example", "ana", 455)}, {{s("1"), "last week's"}}, {{known, s("1"), 671, 461, 0, 461}}, SyncPlan::Gone::Ask, true);
        EXPECT_FALSE(done->fileChanged);
        EXPECT_FALSE(kdbx::gone(*file).contains(known));
        ASSERT_EQ(done->settled.size(), 1);
        EXPECT_EQ(done->settled.at(0).uuid, there);
        EXPECT_EQ(done->settled.at(0).entryChanged, 455);
    }
}

// Deleted here, and there up to an earlier version than the one that was here: a copy that still has this one does not bring it back.
TEST_F(SyncPlanTest, DeletedThereUpToAnEarlierVersion)
{
    const QString uuid = put("https://a.example", "ana", "first", 100), other = put("https://b.example", "ana", "b1", 100);
    kdbx::removeEntry(*file, kdbx::places(*file).at(0).uuid == uuid ? kdbx::places(*file).at(0) : kdbx::places(*file).at(1), 101);
    ASSERT_EQ(kdbx::gone(*file).value(uuid), 101);
    const QList<Entry> items{login("2", "https://b.example", "ana", 100)};
    const Pair here{other, s("2"), 100, 100, 0, 100};
    EXPECT_FALSE(plan(items, {}, {{uuid, s("1"), 100, 100, 0, 100}, here})->fileChanged) << "all that was known of it";
    EXPECT_FALSE(plan(items, {}, {{uuid, s("1"), 140, 140, 0, 100}, here}, SyncPlan::Gone::Restore)->fileChanged);
    EXPECT_EQ(kdbx::gone(*file).value(uuid), 101);
    EXPECT_TRUE(plan(items, {}, {{uuid, s("1"), 140, 140, 0, 100}, here})->fileChanged);
    EXPECT_EQ(kdbx::gone(*file).value(uuid), 141);
    // In another Vault it was not deleted: nothing more is said of it.
    EXPECT_TRUE(plan({login("3", "https://c.example", "ana", 100)}, {{s("3"), "c1"}}, {{uuid, s("1"), 200, 200, 0, 100}, here})->fileChanged);
    EXPECT_EQ(kdbx::gone(*file).value(uuid), 141);
}

// Two devices saved the same login with the same password in the same second: nothing tells their entries apart but their numbers, and those decide. (Were it
// anything else, each device could keep one and delete the other.)
TEST_F(SyncPlanTest, TwoEntriesThatSayTheSame)
{
    QStringList stay;
    QList<Entry> items;
    QHash<QString, QByteArray> secrets;
    for (int i = 0; i < 20; ++i) {
        const QByteArray site = "https://s" + QByteArray::number(i) + ".example", id = QByteArray::number(i);
        const QString a = put(site.constData(), "ana", "same", 100), b = put(site.constData(), "ana", "same", 100);
        stay.append(std::max(a, b));
        items.append(login(id.constData(), site.constData(), "ana", 100));
        secrets.insert(QString::fromLatin1(id), "same");
    }
    plan(items, secrets);
    QStringList left;
    for (const kdbx::Place &place : kdbx::places(*file))
        left.append(place.uuid);
    left.sort();
    stay.sort();
    EXPECT_EQ(left, stay);
}

// Deleted here, and an older copy of the file, without it, is there now: the deletion is written, or the copy that arrives next would bring it back.
TEST_F(SyncPlanTest, WhatIsDeletedAndIsNotInTheFile)
{
    const QString other = put("https://b.example", "ana", "b", 100);
    const auto done = plan({login("2", "https://b.example", "ana", 100)}, {{s("2"), "b"}}, {{other, s("2"), 100, 100}, {s("aaaa"), s("1"), 200, 200, 50, 300}});
    EXPECT_TRUE(done->fileChanged);
    EXPECT_EQ(kdbx::gone(*file).value(s("aaaa")), 301);
    // The file is of this moment: the one before it, put back, is seen as one from before.
    EXPECT_EQ(kdbx::newest(*file, 10000), 9000);
    EXPECT_EQ(done->goneFromVault, 0);
}

// Changed there in the second of the version that is known: the date is the same, the password is not.
TEST_F(SyncPlanTest, TwoVersionsOfOneSecond)
{
    const QString here = put("https://a.example", "ana", "known", 200);
    kdbx::remember(*file, *at(here), kdbx::version(*at(here)));
    kdbx::setField(*at(here), kdbx::kPassword, "changed", true);
    const Pair pair{here, s("1"), 200, 200, 50, 200};
    auto done = plan({login("1", "https://a.example", "ana", 200)}, {{s("1"), "known"}}, {pair});
    EXPECT_FALSE(done->fileChanged);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).secret, "changed");
    EXPECT_EQ(done->sent, 0);
    // Once it is here nothing moves any more.
    done = plan({login("1", "https://a.example", "ana", 210)}, {{s("1"), "changed"}}, {{here, s("1"), 210, 200, 50, 200}});
    EXPECT_FALSE(done->fileChanged);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->settled.size(), 1);
}

// Each of two devices had saved the same login before they met: one entry stays, the same one on every device, and it has the newest password.
TEST_F(SyncPlanTest, TwoEntriesOfOneLogin)
{
    const QString first = put("https://a.example", "ana", "first", 100), last = put("https://a.example/login", "ana", "last", 300), middle = put("https://a.example", "ana", "middle", 200);
    const QList<Entry> items{login("1", "https://a.example", "ana", 100)};
    auto done = plan(items, {{s("1"), "first"}}, {{first, s("1"), 100, 100}});
    ASSERT_EQ(kdbx::places(*file).size(), 1);
    ASSERT_NE(at(last), nullptr);
    EXPECT_EQ(kdbx::field(*at(last), kdbx::kPassword), "last");
    EXPECT_TRUE(kdbx::holds(*at(last), "first") && kdbx::holds(*at(last), "middle"));
    EXPECT_TRUE(kdbx::gone(*file).contains(first) && kdbx::gone(*file).contains(middle));
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).uuid, last);
    EXPECT_EQ(done->writes.at(0).secret, "last");
    EXPECT_FALSE(plan({login("1", "https://a.example", "ana", 310)}, {}, {{last, s("1"), 310, 300}})->fileChanged);

    // The one with a note stays, and takes the newer password.
    const QString newer = put("https://a.example", "ana", "newer", 400);
    kdbx::setField(*at(last), kdbx::kNotes, "the answer to the secret question");
    done = plan({login("1", "https://a.example", "ana", 310)}, {{s("1"), "last"}}, {{last, s("1"), 310, 300}});
    ASSERT_EQ(kdbx::places(*file).size(), 1);
    EXPECT_EQ(kdbx::field(*at(last), kdbx::kPassword), "newer");
    EXPECT_EQ(changedAt(*at(last)), 400);
    EXPECT_TRUE(kdbx::holds(*at(last), "last"));
    EXPECT_TRUE(kdbx::gone(*file).contains(newer));
    EXPECT_EQ(done->writes.at(0).secret, "newer");

    // So does the one that has a title of its own, where the other one has the name of the site, or none.
    const QString named = put("https://b.example", "ana", "older", 100), ours = put("https://b.example", "ana", "newer", 200);
    kdbx::setField(*at(named), kdbx::kTitle, "My bank");
    kdbx::setField(*at(ours), kdbx::kTitle, "b.example");
    plan({}, {});
    EXPECT_EQ(at(ours), nullptr);
    ASSERT_NE(at(named), nullptr);
    EXPECT_EQ(kdbx::field(*at(named), kdbx::kPassword), "newer");
    EXPECT_TRUE(kdbx::holds(*at(named), "older"));
    kdbx::removeEntry(*file, kdbx::places(*file).at(0).uuid == named ? kdbx::places(*file).at(0) : kdbx::places(*file).at(1), 200);

    // Two that somebody told apart stay two; the newest is what the Vault has, and a deletion is of both.
    const QString own = put("https://a.example", "ana", "own", 500);
    kdbx::setField(*at(own), kdbx::kTitle, "The shop, at work");
    done = plan({login("1", "https://a.example", "ana", 410)}, {{s("1"), "newer"}}, {{last, s("1"), 410, 400}});
    EXPECT_EQ(kdbx::places(*file).size(), 2);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).uuid, own);
    done = plan({login("2", "https://b.example", "ana", 100)}, {{s("2"), "b"}}, {{own, s("1"), 510, 500}, {put("https://b.example", "ana", "b", 100), s("2"), 100, 100}});
    EXPECT_EQ(at(last), nullptr);
    EXPECT_EQ(at(own), nullptr);
}

// Whoever carries the file puts back the one of last week, whole and with the right password: what it says is older than what was known.
// What a run that did not end wrote in the Vault is what the file said then, whichever entry it was of: the one that was known may be gone, and another one has
// its login; and that one may have become one with a third since.
TEST_F(SyncPlanTest, WhatARunThatDidNotEndWrote)
{
    const QString known = put("https://a.example", "ana", "first", 100), written = put("https://a.example", "ana", "second", 200);
    kdbx::removeEntry(*file, kdbx::places(*file).at(0).uuid == known ? kdbx::places(*file).at(0) : kdbx::places(*file).at(1), 101);
    const QList<Pair> pairs{{known, s("1"), 110, 100}};
    const Pair begun{written, s("1"), 0, 200, 50, 200};
    // (written at 800, and the file has a later version, which is from before that)
    const QList<Entry> items{login("1", "https://a.example", "ana", 800)};
    kdbx::remember(*file, *at(written), kdbx::version(*at(written)));
    kdbx::setField(*at(written), kdbx::kPassword, "third");
    kdbx::setEdited(*at(written), 300);
    auto done = plan(items, {{s("1"), "second"}}, pairs, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_FALSE(done->fileChanged);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).secret, "third");
    // One that nobody had begun to write is the person's.
    done = plan(items, {{s("1"), "the person's"}}, pairs, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_EQ(done->sent, 1);
    // In the history of another one.
    SetUp();
    const QString third = put("https://a.example", "ana", "third", 300);
    auto version = kdbx::version(*at(third));
    kdbx::setField(*version, kdbx::kPassword, "second");
    kdbx::setChanged(*version, 200);
    kdbx::remember(*file, *at(third), std::move(version));
    done = plan(items, {{s("1"), "second"}}, pairs, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_FALSE(done->fileChanged);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).secret, "third");
}

// It was adding a login, whose item nobody knows: the version of the file that it was made from tells it, in the entry where it is now.
TEST_F(SyncPlanTest, WhatARunThatDidNotEndAdded)
{
    const Pair begun{s("an entry that became one with another"), {}, 0, 200, 0, 200};
    const auto entry = [&](const char *user) {
        SetUp();
        const QString uuid = put("https://a.example", "ana", "second", 200);
        kdbx::remember(*file, *at(uuid), kdbx::version(*at(uuid)));
        kdbx::setField(*at(uuid), kdbx::kPassword, "third");
        kdbx::setField(*at(uuid), kdbx::kUser, user);
        kdbx::setEdited(*at(uuid), 300);
        return uuid;
    };
    const QList<Entry> items{login("9", "https://a.example", "ana", 800)};
    entry("ana");
    auto done = plan(items, {{s("9"), "second"}}, {}, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_FALSE(done->fileChanged);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).item, s("9"));
    EXPECT_EQ(done->writes.at(0).secret, "third");
    // Its entry has another name now: so has the login.
    QString uuid = entry("bob");
    done = plan(items, {{s("9"), "second"}}, {}, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_FALSE(done->fileChanged);
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_EQ(done->writes.at(0).item, s("9"));
    EXPECT_EQ(done->writes.at(0).attributes.value(s("user")), s("bob"));
    EXPECT_EQ(done->writes.at(0).secret, "third");
    // Another login with that password; the same one with another password; one that was known, whose earlier password the person took again: each is the person's.
    uuid = entry("ana");
    done = plan({login("9", "https://b.example", "ana", 800)}, {{s("9"), "second"}}, {}, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_EQ(done->sent, 1);
    EXPECT_EQ(kdbx::field(*at(uuid), kdbx::kPassword), "third");
    entry("ana");
    done = plan(items, {{s("9"), "the person's"}}, {}, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_EQ(done->sent, 1);
    uuid = entry("ana");
    done = plan(items, {{s("9"), "second"}}, {{uuid, s("9"), 310, 300}}, SyncPlan::Gone::Ask, false, {begun});
    EXPECT_EQ(done->sent, 1);
    EXPECT_EQ(kdbx::field(*at(uuid), kdbx::kPassword), "second");
    EXPECT_EQ(changedAt(*at(uuid)), 800);
}

// A program whose clock is behind changed it last: what is deleted here is all that the entry says, and no copy brings it back.
TEST_F(SyncPlanTest, WhatIsDeletedAfterAClockThatIsBehind)
{
    const QString a = put("https://a.example", "ana", "first", 400), b = put("https://b.example", "ana", "x", 500);
    kdbx::remember(*file, *at(a), kdbx::version(*at(a)));
    kdbx::setField(*at(a), kdbx::kPassword, "second");
    kdbx::setChanged(*at(a), 120);
    kdbx::setPlaced(*at(a), 100);
    const auto done = plan({login("2", "https://b.example", "ana", 510)}, {}, {{a, s("1"), 600, 120}, {b, s("2"), 510, 500}});
    EXPECT_EQ(done->removed, 1);
    EXPECT_EQ(kdbx::gone(*file).value(a), 401);
}

// Two accounts of one site under one user name, which only their addresses tell apart: the Vault has one login for both, and the file keeps the two.
TEST_F(SyncPlanTest, TwoAccountsOfOneSite)
{
    for (const char *title : {"", "nas.example"}) {
        const auto entry = [&](const char *url, const char *password, qint64 changed) {
            const QString uuid = put(url, "ana", password, changed);
            kdbx::setField(*at(uuid), kdbx::kTitle, title);
            return uuid;
        };
        SetUp();
        const QString photos = entry("https://nas.example/photos", "of the photos", 100), mail = entry("https://nas.example/mail", "of the mail", 200), other = entry("https://other.example", "x", 200);
        auto done = plan({}, {});
        EXPECT_FALSE(done->fileChanged);
        EXPECT_EQ(kdbx::places(*file).size(), 3);
        ASSERT_EQ(done->writes.size(), 2);
        EXPECT_TRUE(std::any_of(done->writes.cbegin(), done->writes.cend(), [](const SyncPlan::Write &one) { return one.secret == "of the mail"; })) << "the newest";
        // Deleted in the Vault: the one it had, and not the other one.
        done = plan({login("2", "https://other.example", "ana", 200)}, {}, {{mail, s("1"), 200, 200}, {other, s("2"), 200, 200}});
        EXPECT_EQ(done->removed, 1);
        EXPECT_EQ(at(mail), nullptr);
        ASSERT_NE(at(photos), nullptr);
        EXPECT_EQ(kdbx::field(*at(photos), kdbx::kPassword), "of the photos");
        // The same address twice, or one of them the site alone, is one login.
        for (const char *url : {"https://nas.example/photos", "https://nas.example/photos/", "https://nas.example", "nas.example/"}) {
            SetUp();
            const QString one = entry("https://nas.example/photos", "of the photos", 100), twin = entry(url, "a newer one", 300);
            plan({}, {});
            ASSERT_EQ(kdbx::places(*file).size(), 1) << url;
            const kdbx::Node *left = at(one) ? at(one) : at(twin);
            EXPECT_EQ(kdbx::field(*left, kdbx::kPassword), "a newer one") << url;
            EXPECT_TRUE(kdbx::holds(*left, "of the photos")) << url;
        }
    }
}

// The work grows with the logins, not with their square: the window waits for it.
TEST_F(SyncPlanTest, FourThousandLogins)
{
    constexpr int kAll = 4000;
    constexpr int kTimes = 5; // the time of the first run, which looks at each of them once; two or three here, and ten or more where each looks for itself in the others
    QList<Entry> items;
    QHash<QString, QByteArray> secrets;
    for (int i = 0; i < kAll; ++i) {
        const QString id = QString::number(i);
        items.append(login(qPrintable(id), qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", 100));
        secrets.insert(id, "x");
    }
    // (of the processor: what else runs on the machine does not count)
    std::clock_t start = 0;
    const auto timed = [&](const char *what) {
        const double ms = 1000.0 * double(std::clock() - start) / CLOCKS_PER_SEC;
        std::printf("  %s: %.0f ms\n", what, ms);
        return ms;
    };
    start = std::clock();
    auto done = plan(items, secrets);
    const double first = timed("the first time");
    EXPECT_LT(first, 5000);
    const auto took = [&](const char *what) { EXPECT_LT(timed(what), kTimes * std::max(first, 100.0)) << what; };
    ASSERT_EQ(done->waiting.size(), kAll);
    const QList<Pair> pairs = done->waiting;
    // An older file came back, and none of them is in it.
    SetUp();
    start = std::clock();
    done = plan(items, secrets, pairs, SyncPlan::Gone::Ask, true);
    took("all of them missing in the file");
    EXPECT_EQ(done->sent, kAll);
    // Another device has them all too, and made its own entries.
    for (int i = 0; i < kAll; ++i)
        put(qPrintable(QStringLiteral("https://s%1.example").arg(i)), "ana", "x", 90);
    start = std::clock();
    plan(items, secrets, pairs);
    took("two of each");
    EXPECT_EQ(kdbx::places(*file).size(), kAll);
    start = std::clock();
    done = plan({}, {}, named(pairs), SyncPlan::Gone::Delete);
    took("all of them deleted");
    EXPECT_EQ(done->removed, kAll);
    EXPECT_TRUE(kdbx::places(*file).isEmpty());
    SetUp();
    start = std::clock();
    plan({}, {}, named(pairs), SyncPlan::Gone::Delete);
    took("all of them deleted, and none in the file");
    EXPECT_EQ(kdbx::gone(*file).size(), kAll);
}

TEST_F(SyncPlanTest, AFileFromBeforeChangesNothingHere)
{
    const QString there = put("https://a.example", "ana", "last week's", 100), also = put("https://b.example", "ana", "last week's too", 100);
    const auto done = plan({login("1", "https://a.example", "ana", 410), login("2", "https://b.example", "ana", 450)}, {{s("1"), "today's"}, {s("2"), "just changed"}},
                           {{there, s("1"), 410, 400}, {also, s("2"), 410, 400}}, SyncPlan::Gone::Ask, true);
    EXPECT_TRUE(done->writes.isEmpty());
    EXPECT_EQ(done->sent, 2);
    // It is right again, and says so: what is deleted in it from now on is not from before.
    EXPECT_EQ(kdbx::newest(*file, 10000), 9000);
    EXPECT_EQ(kdbx::field(*at(there), kdbx::kPassword), "today's");
    EXPECT_EQ(kdbx::field(*at(also), kdbx::kPassword), "just changed");
    EXPECT_EQ(changedAt(*at(there)), 400) << "the date that it had: neither older than another device's, nor newer than what somebody changed since";
    EXPECT_GT(changedAt(*at(also)), 400);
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
    QList<Pair> asked = done->settled;
    EXPECT_EQ(std::count_if(asked.cbegin(), asked.cend(), [](const Pair &pair) { return pair.asked && pair.named; }), 9);
    done = plan(left, {}, pairs, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->received, 9);
    EXPECT_FALSE(done->fileChanged);
    // (an answer without a question asks it)
    done = plan(left, {}, pairs, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->goneFromVault, 9);
    EXPECT_EQ(done->removed, 0);
    done = plan(left, {}, asked, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->goneFromVault, 0);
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
    asked = done->settled;
    EXPECT_EQ(std::count_if(asked.cbegin(), asked.cend(), [](const Pair &pair) { return pair.asked && pair.named; }), 9);
    done = plan(items, {}, pairs, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->goneFromFile, 9);
    EXPECT_TRUE(done->writes.isEmpty());
    done = plan(items, {}, asked, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->goneFromFile, 0);
    EXPECT_EQ(done->writes.size(), 9);
    done = plan(items, secrets, pairs, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->sent, 9);
    EXPECT_EQ(kdbx::places(*file).size(), 10);
}

// What is on neither side is not among those that both had: seven of eight are most of them, whatever else is known.
TEST_F(SyncPlanTest, MostOfThemBesideWhatIsNowhere)
{
    for (const bool asked : {false, true}) {
        SetUp();
        QList<Pair> pairs;
        QList<Entry> items;
        for (int i = 0; i < 8; ++i) {
            const QString id = QString::number(i);
            const QByteArray site = "https://s" + QByteArray::number(i) + ".example";
            pairs.append({put(site.constData(), "ana", "x", 100), id, 100, 100});
            items.append(login(qPrintable(id), site.constData(), "ana", 100));
        }
        for (int i = 0; i < 6; ++i)
            pairs.append({QStringLiteral("AAAAAAAAAAAAAAAAAAAA%1A==").arg(i), QStringLiteral("nowhere %1").arg(i), 100, 100, 0, 0, asked});
        for (int i = 1; i < 8; ++i)
            kdbx::removeEntry(*file, kdbx::places(*file).at(1), 101);
        const auto done = plan(items, {}, pairs);
        EXPECT_EQ(done->goneFromFile, 7) << asked;
        EXPECT_TRUE(done->writes.isEmpty()) << asked;
    }
}

// The keyring of an earlier day: what is missing is what was made since. Nothing else tells it from logins that were deleted, so it is asked, however few they
// are beside the others.
TEST_F(SyncPlanTest, AVaultThatLacksWhatWasMadeSince)
{
    const auto numbered = [](int i) { return QString::number(i); };
    // `all` logins, made one after the other; those that `isLeft` are in the Vault.
    const auto with = [&](int all, const std::function<bool(int)> &isLeft, const std::function<void(QList<Entry> &)> &then = {}, SyncPlan::Gone gone = SyncPlan::Gone::Ask, const std::function<void(QList<Pair> &)> &known = {}) {
        SetUp();
        QList<Pair> pairs;
        QList<Entry> items;
        for (int i = 0; i < all; ++i) {
            const QByteArray site = "https://s" + QByteArray::number(i) + ".example";
            const qint64 made = 100 + i;
            Pair pair{put(site.constData(), "ana", "x", made), numbered(i), made, made};
            pair.itemMade = made;
            pairs.append(pair);
            if (isLeft(i))
                items.append(login(qPrintable(numbered(i)), site.constData(), "ana", made, "", made));
        }
        if (then)
            then(items);
        if (known)
            known(pairs);
        return plan(items, {{s("new"), "y"}, {s("again"), "x"}, {numbered(0), "y"}}, pairs, gone);
    };
    const auto deletes = [&](const SyncPlan &done, int count) {
        EXPECT_EQ(done.goneFromVault, 0);
        EXPECT_EQ(done.removed, count);
    };
    const auto asks = [&](const SyncPlan &done, int count) {
        EXPECT_EQ(done.goneFromVault, count);
        EXPECT_EQ(done.removed, 0);
        EXPECT_TRUE(done.writes.isEmpty());
        EXPECT_EQ(kdbx::gone(*file).size(), 0);
    };
    // Half of them, and a few: what is left did not change since the first of those that are missing was made.
    asks(*with(40, [](int i) { return i < 20; }), 20);
    asks(*with(200, [](int i) { return i < 100; }), 100);
    asks(*with(40, [](int i) { return i < 38; }), 2);
    asks(*with(200, [](int i) { return i < 196; }), 4);
    // More than five are asked whichever they are.
    asks(*with(200, [](int i) { return i % 30 != 5; }), 7);
    // Another login that was saved, or changed, before the next run says nothing of the others.
    asks(*with(40, [](int i) { return i < 38; }, [&](QList<Entry> &items) { items.append(login("new", "https://new.example", "ana", 900, "", 900)); }), 2);
    asks(*with(40, [](int i) { return i < 38; }, [&](QList<Entry> &items) { items[0] = login("0", "https://s0.example", "ana", 900, "", 100); }), 2);
    // Somebody deleted an older one as well, in such a keyring, before the next run: that one says nothing of the others.
    asks(*with(40, [](int i) { return i != 3 && i < 38; }), 3);
    asks(*with(40, [](int i) { return i != 3 && i < 36; }), 5);
    // Five that somebody deleted, all but one of them older than something that is left; and the last one that was made.
    deletes(*with(40, [](int i) { return i % 10 != 3 && i < 39; }), 5);
    deletes(*with(40, [](int i) { return i < 39; }), 1);
    // One whose item is older than the one that was known: the same keyring put back a second time, after the first time was put right.
    asks(*with(40, [](int i) { return i < 39; }, [](QList<Entry> &items) { items[7] = login("again", "https://s7.example", "ana", 90, "", 90); }), 1);
    // The question about an old keyring waits, and a better one is put back instead of an answer: what was saved in the one between was not deleted.
    const auto waits = [](QList<Pair> &pairs) { pairs[3].asked = true; };
    asks(*with(40, [](int i) { return i < 39; }, {}, SyncPlan::Gone::Ask, waits), 1);
    // One of the two is gone from the file as well, which made one login of two entries: it says as much of the keyring.
    const auto folded = [&](QList<Pair> &pairs) {
        for (const kdbx::Place &place : kdbx::places(*file)) {
            if (place.uuid == pairs[39].uuid)
                kdbx::removeEntry(*file, place, 140);
        }
    };
    const auto done = with(40, [](int i) { return i < 38; }, {}, SyncPlan::Gone::Ask, folded);
    EXPECT_EQ(done->goneFromVault, 1);
    EXPECT_EQ(done->removed, 0);
    // What waits because it is nowhere counts too, until the answer that brings it back: five of them, or two that were made last, or one beside another such one.
    const auto beside = [](int count, qint64 made) {
        return [count, made](QList<Pair> &pairs) {
            for (int i = 0; i < count; ++i)
                pairs.append({QStringLiteral("AAAAAAAAAAAAAAAAAAAA%1A==").arg(i), QStringLiteral("nowhere %1").arg(i), made, made, made, made, true});
        };
    };
    const auto older = [](int i) { return i != 3; };
    const auto last = [](int i) { return i < 39; };
    asks(*with(40, older, {}, SyncPlan::Gone::Ask, beside(5, 90)), 1);
    deletes(*with(40, older, {}, SyncPlan::Gone::Ask, beside(4, 90)), 1);
    asks(*with(40, older, {}, SyncPlan::Gone::Ask, beside(2, 900)), 1);
    deletes(*with(40, older, {}, SyncPlan::Gone::Ask, beside(1, 900)), 1);
    asks(*with(40, last, {}, SyncPlan::Gone::Ask, beside(1, 900)), 1);
    EXPECT_EQ(with(40, last, {}, SyncPlan::Gone::Restore, beside(1, 900))->letGo.size(), 1);
    // The answer.
    deletes(*with(40, [](int i) { return i < 20; }, {}, SyncPlan::Gone::Delete, [](QList<Pair> &pairs) { pairs = pairs.first(20) + named(pairs.sliced(20)); }), 20);
    EXPECT_EQ(kdbx::places(*file).size(), 20);
    EXPECT_EQ(with(40, [](int i) { return i < 20; }, {}, SyncPlan::Gone::Restore)->received, 20);
    EXPECT_EQ(kdbx::places(*file).size(), 40);
}

// "Delete" is for the logins that the question named. The Vault, or the file, may be another one by the time it is answered: anything else that is missing then is
// asked about, and what is there again stays.
TEST_F(SyncPlanTest, TheAnswerIsForThoseThatWereNamed)
{
    QList<Entry> all;
    QHash<QString, QByteArray> secrets;
    QList<Pair> pairs;
    const auto begin = [&] {
        SetUp();
        all.clear(), secrets.clear(), pairs.clear();
        for (int i = 0; i < 12; ++i) {
            const QString site = QStringLiteral("https://s%1.example").arg(i);
            all.append(login(qPrintable(QString::number(i)), qPrintable(site), "ana", 100));
            secrets.insert(QString::number(i), "x");
            // (the same ones in each file)
            const QString uuid = QString::fromLatin1(QByteArray(16, char('a' + i)).toBase64());
            at(put(qPrintable(site), "ana", "x", 100))->set(L("UUID"), uuid);
            pairs.append({uuid, QString::number(i), 100, 100, 50, 100});
        }
    };
    const auto without = [&](const QSet<int> &gone) {
        QList<Entry> out;
        for (int i = 0; i < all.size(); ++i) {
            if (!gone.contains(i))
                out.append(all.at(i));
        }
        return out;
    };
    const auto deleted = [&](const QSet<int> &which) {
        for (const kdbx::Place &place : kdbx::places(*file)) {
            for (const int i : which) {
                if (place.uuid == pairs.at(i).uuid)
                    kdbx::removeEntry(*file, place, 500);
            }
        }
    };
    const auto namedIn = [&](const SyncPlan &done) {
        QSet<int> out;
        for (const Pair &pair : done.settled) {
            EXPECT_TRUE(pair.asked || !pair.named);
            for (int i = 0; pair.named && i < pairs.size(); ++i) {
                if (pairs.at(i).uuid == pair.uuid)
                    out.insert(i);
            }
        }
        return out;
    };

    // Gone from the Vault: seven, then another Vault that has the first one and lacks two others.
    begin();
    auto done = plan(without({0, 1, 2, 3, 4, 5, 6}), {}, pairs);
    EXPECT_EQ(done->goneFromVault, 7);
    EXPECT_EQ(namedIn(*done), (QSet<int>{0, 1, 2, 3, 4, 5, 6}));
    const QList<Pair> asked = done->settled;
    done = plan(without({1, 2, 3, 4, 5, 6, 8, 9}), secrets, asked, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 6);
    EXPECT_EQ(done->goneFromVault, 2);
    EXPECT_EQ(namedIn(*done), (QSet<int>{8, 9}));
    for (int i = 0; i < 12; ++i)
        EXPECT_EQ(at(pairs.at(i).uuid) != nullptr, i == 0 || i > 6) << i;
    // The second question, and its answer.
    done = plan(without({1, 2, 3, 4, 5, 6, 8, 9}), secrets, done->settled, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 2);
    EXPECT_EQ(done->goneFromVault, 0);
    EXPECT_EQ(kdbx::places(*file).size(), 4);

    // One alone that is missing beside those that were named: it is asked about too.
    begin();
    done = plan(without({1, 2, 3, 4, 5, 6, 7}), secrets, asked, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 6);
    EXPECT_EQ(namedIn(*done), QSet<int>{7});

    // Gone from the file: eight, then another file that has the first one and says that two others were deleted.
    begin();
    deleted({0, 1, 2, 3, 4, 5, 6, 7});
    done = plan(all, {}, pairs);
    EXPECT_EQ(done->goneFromFile, 8);
    EXPECT_EQ(namedIn(*done), (QSet<int>{0, 1, 2, 3, 4, 5, 6, 7}));
    const QList<Pair> other = done->settled;
    begin();
    deleted({1, 2, 3, 4, 5, 6, 7, 8, 9});
    done = plan(all, secrets, other, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 7);
    EXPECT_EQ(done->goneFromFile, 2);
    EXPECT_EQ(namedIn(*done), (QSet<int>{8, 9}));
    QStringList gone;
    for (const SyncPlan::Write &write : std::as_const(done->writes)) {
        EXPECT_TRUE(write.removes());
        gone.append(write.item);
    }
    EXPECT_EQ(gone, (QStringList{s("1"), s("2"), s("3"), s("4"), s("5"), s("6"), s("7")}));

    // In neither of the two by now: the deletion of the one that was named is told to the others, and the other one is not said to be deleted.
    begin();
    const QString one = pairs.at(3).uuid, two = pairs.at(9).uuid;
    QList<Pair> mixed = pairs;
    for (int i = 0; i < 7; ++i)
        mixed[i].asked = mixed[i].named = true;
    for (const kdbx::Place &place : kdbx::places(*file)) {
        if (place.uuid == one || place.uuid == two)
            place.group->children.erase(std::find_if(place.group->children.begin(), place.group->children.end(), [&](const auto &child) { return child.get() == place.entry; }));
    }
    done = plan(without({0, 1, 2, 3, 4, 5, 6, 9}), {}, mixed, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->removed, 6);
    EXPECT_TRUE(kdbx::gone(*file).contains(one));
    EXPECT_FALSE(kdbx::gone(*file).contains(two));
    EXPECT_EQ(namedIn(*done), QSet<int>());
    EXPECT_EQ(std::count_if(done->settled.cbegin(), done->settled.cend(), [&](const Pair &pair) { return pair.uuid == two && pair.asked; }), 1);
}

// What such a Vault lacks may not be in the file either, as when an older file is there too. It is not deleted, though the first run puts right what told the
// Vault; and it is asked about once the file has it again.
TEST_F(SyncPlanTest, WhatAnOldVaultLacksAndTheFileToo)
{
    const QString a = put("https://a.example", "ana", "today's", 400);
    auto before = kdbx::version(*at(a));
    kdbx::setField(*before, kdbx::kPassword, "last week's");
    kdbx::setChanged(*before, 100);
    kdbx::remember(*file, *at(a), std::move(before));
    const QString b = QStringLiteral("AAAAAAAAAAAAAAAAAAAAAA==");
    const QList<Pair> pairs{{a, s("1"), 410, 400}, {b, s("2"), 510, 500}};
    auto done = plan({login("1", "https://a.example", "ana", 110)}, {{s("1"), "last week's"}}, pairs);
    EXPECT_EQ(done->goneFromVault, 0) << "there is nothing to delete";
    EXPECT_EQ(done->received, 1);
    EXPECT_FALSE(kdbx::gone(*file).contains(b));
    ASSERT_EQ(done->settled.size(), 1);
    EXPECT_TRUE(done->settled.at(0).asked);
    // The next one, where the Vault is right again.
    const QList<Pair> next{{a, s("1"), 600, 400}, done->settled.at(0)};
    const QList<Entry> items{login("1", "https://a.example", "ana", 600)};
    done = plan(items, {}, next);
    EXPECT_FALSE(done->fileChanged);
    EXPECT_FALSE(kdbx::gone(*file).contains(b));
    ASSERT_EQ(done->settled.size(), 2);
    // Another login that is deleted then is deleted. (The other one says nothing of it.)
    const QString c = put("https://c.example", "ana", "c", 300);
    done = plan(items, {}, next + QList<Pair>{{c, s("3"), 300, 300}});
    EXPECT_EQ(done->goneFromVault, 0);
    EXPECT_EQ(at(c), nullptr);
    // It is in the file again.
    kdbx::Node *entry = at(put("https://b.example", "ana", "b", 500));
    entry->set(L("UUID"), b);
    done = plan(items, {}, next);
    EXPECT_EQ(done->goneFromVault, 1);
    ASSERT_NE(at(b), nullptr);
    done = plan(items, {}, next, SyncPlan::Gone::Delete);
    EXPECT_EQ(done->goneFromVault, 1) << "it was in no question before this one";
    ASSERT_NE(at(b), nullptr);
    done = plan(items, {}, done->settled, SyncPlan::Gone::Delete);
    EXPECT_EQ(at(b), nullptr);
    // The answer is for what is nowhere, too.
    const QString d = QStringLiteral("BBBBBBBBBBBBBBBBBBBBBB==");
    done = plan(items, {}, {{a, s("1"), 600, 400}, {d, s("4"), 510, 500, 0, 0, true}}, SyncPlan::Gone::Restore);
    EXPECT_EQ(done->letGo, QSet<QString>{d});
    EXPECT_FALSE(kdbx::gone(*file).contains(d));
}

// A program that had an older file put an entry in the recycle bin: it says which version it saw, and a later one was not deleted.
TEST_F(SyncPlanTest, AnEarlierVersionInTheRecycleBin)
{
    const auto binned = [&](qint64 version) {
        SetUp();
        const QString uuid = put("https://a.example", "ana", "first", 100);
        kdbx::setField(*at(uuid), kdbx::kNotes, "a note");
        if (version > 100) {
            kdbx::remember(*file, *at(uuid), kdbx::version(*at(uuid)));
            kdbx::setField(*at(uuid), kdbx::kPassword, "second");
            kdbx::setChanged(*at(uuid), version);
        }
        kdbx::removeEntry(*file, kdbx::places(*file).at(0), 700);
        EXPECT_TRUE(kdbx::places(*file).at(0).binned);
        return uuid;
    };
    // The Vault and the file were the same with the second one.
    QString uuid = binned(100);
    auto done = plan({login("1", "https://a.example", "ana", 300)}, {{s("1"), "second"}}, {{uuid, s("1"), 300, 300}});
    EXPECT_TRUE(done->writes.isEmpty()) << "the login stays in the Vault";
    ASSERT_NE(at(uuid), nullptr) << "and its entry is out of the bin";
    EXPECT_EQ(kdbx::field(*at(uuid), kdbx::kPassword), "second");
    EXPECT_EQ(changedAt(*at(uuid)), 300);
    EXPECT_EQ(kdbx::field(*at(uuid), kdbx::kNotes), "a note");
    EXPECT_TRUE(kdbx::holds(*at(uuid), "first"));
    EXPECT_EQ(kdbx::places(*file).size(), 1);
    // Whoever saw the last one deleted it.
    uuid = binned(300);
    done = plan({login("1", "https://a.example", "ana", 300)}, {}, {{uuid, s("1"), 300, 300}});
    ASSERT_EQ(done->writes.size(), 1);
    EXPECT_TRUE(done->writes.at(0).removes());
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
    const QString empty = put("https://empty.example", "ana", "", 100);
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

    // One whose password is saved here gets it where it is, in the group that somebody chose.
    kdbx::Node *other = top->add(s("Group"));
    other->add(s("UUID"), s("AAAAAAAAAAAAAAAAAAAADA=="));
    std::unique_ptr<kdbx::Node> moved = at(empty)->clone();
    top->children.erase(std::find_if(top->children.begin(), top->children.end(), [&](const auto &one) { return one->value(L("UUID")) == empty; }));
    other->add(std::move(moved));
    plan({login("3", "https://empty.example", "ana", 300)}, {{s("3"), "saved"}}, {{empty, s("3"), 100, 100}});
    EXPECT_EQ(kdbx::field(*at(empty), kdbx::kPassword), "saved");
    const QList<kdbx::Place> all = kdbx::places(*file);
    EXPECT_EQ(std::find_if(all.cbegin(), all.cend(), [&](const kdbx::Place &one) { return one.uuid == empty; })->group, other);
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

    // To a name that another login has: they are one login now, with the password that was written last, and the other one is in its history.
    kdbx::setField(*at(work.uuid), kdbx::kUser, "ana");
    kdbx::setField(*at(work.uuid), kdbx::kProfile, "");
    kdbx::setChanged(*at(work.uuid), 950);
    const auto taken = plan({login("1", "https://a.example", "ana", 100), login("2", "https://a.example", "ana", 100, "work")}, {{s("1"), "mine"}, {s("2"), "theirs"}}, {main, work});
    ASSERT_EQ(taken->writes.size(), 2);
    EXPECT_EQ(taken->writes.at(0).item, s("1"));
    EXPECT_EQ(taken->writes.at(0).secret, "theirs");
    EXPECT_EQ(taken->writes.at(1).item, s("2"));
    EXPECT_TRUE(taken->writes.at(1).removes());
    EXPECT_TRUE(kdbx::holds(*at(work.uuid), "mine"));
}
