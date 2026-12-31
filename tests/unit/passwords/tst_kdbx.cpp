// The KeePass file (docs/specs/passwords.md, "The file"): what is written is read again and nothing is lost, and a file that is broken, hostile or too much is
// refused before it costs anything. Files of other programs are in tests/integration/passwords_kdbx.sh, which runs OtherPrograms with them.
#include "kdbxentries.h"
#include "kdbxforge.h"
#include "passwordlogic.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QRandomGenerator>

#include <gtest/gtest.h>

using namespace passwords;
using namespace passwords::kdbx;
using L = QLatin1StringView;

namespace {

QString s(const char *text)
{
    return QString::fromUtf8(text);
}

Error errorOf(const QByteArray &bytes, const QByteArray &password = "word")
{
    Error error = Error::None;
    const auto file = File::read(bytes, password, &error);
    EXPECT_EQ(file == nullptr, error != Error::None);
    return error;
}

std::unique_ptr<File> open(const QByteArray &bytes, const QByteArray &password = "word")
{
    Error error = Error::None;
    auto file = File::read(bytes, password, &error);
    EXPECT_NE(file, nullptr) << int(error);
    return file;
}

} // namespace

TEST(Kdbx, WhatIsWrittenIsReadAgain)
{
    for (const Kdf::Kind kind : {Kdf::Argon2id, Kdf::Argon2d, Kdf::Aes}) {
        const auto file = File::make("a long pass phrase ☀", s("Mots de passe"), light(kind));
        ASSERT_NE(file, nullptr);
        Node *entry = addEntry(*file, 1767090000);
        setField(*entry, kTitle, "example.com");
        setField(*entry, kUser, s("élodie & <b>\"x\"</b> ☀\U0001F600").toUtf8());
        setField(*entry, kPassword, s("p&<>\"'\t  ß\U0001F600 ").toUtf8());
        setField(*entry, kNotes, "one\ntwo\r\nthree\t<x>");
        setField(*entry, QLatin1StringView("Empty"), "", true);
        file->binaries.push_back({1, QByteArray("\0\1\2 attached", 12)});
        const QByteArray bytes = file->write();
        ASSERT_FALSE(bytes.isEmpty());
        EXPECT_FALSE(bytes.contains("example.com"));
        const auto again = open(bytes, "a long pass phrase ☀");
        ASSERT_NE(again, nullptr);
        EXPECT_FALSE(again->readOnly());
        EXPECT_TRUE(same(*file->root, *again->root));
        ASSERT_EQ(again->binaries.size(), 1u);
        EXPECT_EQ(again->binaries[0].data, file->binaries[0].data);
        ASSERT_EQ(places(*again).size(), 1);
        EXPECT_EQ(kdbx::field(*places(*again).at(0).entry, kPassword), s("p&<>\"'\t  ß\U0001F600 ").toUtf8());
        EXPECT_EQ(kdbx::field(*places(*again).at(0).entry, kNotes), "one\ntwo\r\nthree\t<x>");
        EXPECT_EQ(changedAt(*places(*again).at(0).entry), 1767090000);
        EXPECT_EQ(errorOf(bytes, "a long pass phrase"), Error::Password);
        // Never the same bytes twice: a new seed, a new vector and a new key for the hidden values.
        const QByteArray other = again->write();
        EXPECT_NE(other.left(300), bytes.left(300));
        EXPECT_TRUE(same(*open(other, "a long pass phrase ☀")->root, *file->root));
    }
}

TEST(Kdbx, AForgedFileIsReadToo)
{
    // (what the other tests of hostile files stand on: the hand-made file itself is right)
    for (const quint32 compression : {0u, 1u}) {
        Forge forge;
        forge.compression = compression;
        const auto file = open(forge.seal(document()));
        ASSERT_NE(file, nullptr);
        EXPECT_FALSE(file->readOnly());
        EXPECT_FALSE(file->write().isEmpty());
    }
}

TEST(Kdbx, WhatIsNotKnownIsNotWritten)
{
    const auto readOnly = [](const Forge &forge, const QByteArray &xml) {
        const auto file = open(forge.seal(xml));
        return file && file->readOnly() && file->write().isEmpty();
    };
    Forge later;
    later.version = 0x00040002;
    EXPECT_TRUE(readOnly(later, document()));
    Forge header;
    header.more = field(42, "new");
    EXPECT_TRUE(readOnly(header, document()));
    Forge inner;
    inner.inner.insert(0, field(9, "new"));
    EXPECT_TRUE(readOnly(inner, document()));
    EXPECT_TRUE(readOnly({}, document("<!-- a word -->")));
    EXPECT_TRUE(readOnly({}, document("<Odd>words<Inside/></Odd>")));
    // What only has a name that is not known is kept as it is.
    Forge kept;
    kept.version = 0x00040001;
    kept.more = field(12, "what plugins say") + field(1, "a comment");
    const auto file = open(kept.seal(document("<CustomData><Item><Key>a</Key><Value>b</Value></Item></CustomData><Odd Name=\"x&#10;y\" Other='&quot;'>text</Odd>")));
    ASSERT_NE(file, nullptr);
    EXPECT_FALSE(file->readOnly());
    const QByteArray bytes = file->write();
    EXPECT_TRUE(bytes.contains("what plugins say"));
    EXPECT_EQ(qFromLittleEndian<quint32>(bytes.constData() + 8), 0x00040001u);
    EXPECT_TRUE(same(*open(bytes)->root, *file->root));
}

TEST(Kdbx, ABrokenFileIsRefused)
{
    const QByteArray bytes = Forge().seal(document());
    EXPECT_EQ(errorOf({}), Error::NotKdbx);
    EXPECT_EQ(errorOf("name,url,username,password\n"), Error::NotKdbx);
    QByteArray older = bytes;
    older[10] = 3;
    EXPECT_EQ(errorOf(older), Error::Older);
    QByteArray newer = bytes;
    newer[10] = 5;
    EXPECT_EQ(errorOf(newer), Error::Unsupported);
    // Cut anywhere, or with one byte that is another: never a file, and never an answer about the password for a header that was touched.
    for (qsizetype i = 0; i < bytes.size(); i += i < 400 ? 1 : 7) {
        EXPECT_NE(errorOf(bytes.left(i)), Error::None) << i;
        QByteArray touched = bytes;
        touched[i] = char(touched[i] ^ 0x10);
        EXPECT_NE(errorOf(touched), Error::None) << i;
    }
    // Something after the end is nobody's.
    EXPECT_EQ(errorOf(bytes + "more"), Error::None);
    // The words in front of the document: what follows them was not a document.
    EXPECT_EQ(errorOf(Forge().seal("not xml")), Error::Damaged);
    EXPECT_EQ(errorOf(Forge().seal("<Other/>")), Error::Damaged);
    EXPECT_EQ(errorOf(Forge().seal(document("<Value Protected=\"True\">not base64 ?</Value>"))), Error::Damaged);
    // Without its first group it is no whole file: nothing could be put in it.
    for (const char *text : {"<KeePassFile/>", "<KeePassFile><Meta/></KeePassFile>", "<KeePassFile><Root/></KeePassFile>", "<KeePassFile><Root><DeletedObjects/></Root></KeePassFile>"})
        EXPECT_EQ(errorOf(Forge().seal(text)), Error::Damaged) << text;
    const auto file = open(bytes);
    file->root->child(L("Root"))->children.clear();
    EXPECT_EQ(addEntry(*file, 100), nullptr);
    EXPECT_TRUE(places(*file).isEmpty() && gone(*file).isEmpty());
}

TEST(Kdbx, NothingIsSpentOnAHeaderThatAsksForTooMuch)
{
    QElapsedTimer clock;
    clock.start();
    const auto with = [](quint64 memory, quint64 passes, quint32 lanes = 1) {
        Kdf kdf = light();
        kdf.memory = memory, kdf.passes = passes, kdf.lanes = lanes;
        Forge forge;
        forge.kdf = writeKdf(kdf);
        return errorOf(forge.seal(document()));
    };
    EXPECT_EQ(with(4ull << 40, 1), Error::TooHeavy);
    EXPECT_EQ(with(kMaxMemory + 1024, 1), Error::TooHeavy);
    EXPECT_EQ(with(1024 * 1024, 1ull << 60), Error::TooHeavy);
    EXPECT_EQ(with(~0ull, ~0ull), Error::TooHeavy);
    EXPECT_EQ(with(kMaxMemory, 1, 1000), Error::TooHeavy);
    EXPECT_EQ(with(1024, 1), Error::Damaged) << "less than the function itself takes";
    EXPECT_EQ(with(64 * 1024, 0), Error::Damaged);
    Kdf rounds = light(Kdf::Aes);
    rounds.passes = kMaxRounds + 1;
    Forge aes;
    aes.kdf = writeKdf(rounds);
    EXPECT_EQ(errorOf(aes.seal(document())), Error::TooHeavy);
    Forge other;
    other.kdf.replace(QByteArray::fromHex("9e298b19"), QByteArray::fromHex("ffffffff"));
    EXPECT_EQ(errorOf(other.seal(document())), Error::Unsupported);
    Forge cipher;
    cipher.cipher = QByteArray::fromHex("ad68f29f576f4bb9a36ad47af965346c"); // Twofish
    EXPECT_EQ(errorOf(cipher.seal(document())), Error::Unsupported);
    EXPECT_LT(clock.elapsed(), 5000);
}

// A copy lies beside the file under a name that anybody can give: it opens as the file does, or for less, and nothing is computed for one that asks for more.
TEST(Kdbx, ACopyThatAsksForMoreThanTheFile)
{
    Kdf ours = light();
    ours.memory = 64 * 1024, ours.passes = 4;
    const auto file = File::make("word", s("x"), ours);
    const auto against = [&](const std::function<void(Kdf &)> &what) {
        Kdf kdf = ours;
        kdf.salt = QByteArray(32, 'o');
        what(kdf);
        const auto copy = File::make("word", s("x"), kdf);
        Error error = Error::None;
        File::read(copy->write(), "word", &error, file.get());
        return error;
    };
    EXPECT_EQ(against([](Kdf &) {}), Error::None);
    EXPECT_EQ(against([](Kdf &kdf) { kdf.passes = 1; }), Error::None);
    EXPECT_EQ(against([](Kdf &kdf) { kdf.memory = 32 * 1024, kdf.passes = 8; }), Error::None) << "as much work, in less room";
    EXPECT_EQ(against([](Kdf &kdf) { kdf.passes = 5; }), Error::TooHeavy);
    EXPECT_EQ(against([](Kdf &kdf) { kdf.memory = 128 * 1024, kdf.passes = 1; }), Error::TooHeavy);
    EXPECT_EQ(against([](Kdf &kdf) { kdf = light(Kdf::Aes); }), Error::TooHeavy) << "two functions of which nobody can say which asks for more";
    // The most that a file may ask for, on a copy: refused at once.
    Kdf most = light();
    most.memory = kMaxMemory, most.passes = 64;
    Forge forge;
    forge.kdf = writeKdf(most);
    QElapsedTimer clock;
    clock.start();
    Error error = Error::None;
    EXPECT_EQ(File::read(forge.seal(document()), "word", &error, file.get()), nullptr);
    EXPECT_EQ(error, Error::TooHeavy);
    EXPECT_LT(clock.elapsed(), 1000);
}

TEST(Kdbx, AHostileDocumentStaysSmall)
{
    QElapsedTimer clock;
    clock.start();
    // A document that declares names, one that names a file, and one that grows from nothing.
    EXPECT_EQ(errorOf(Forge().seal(document({}, "<Notes>&a;</Notes>", "<!DOCTYPE x [<!ENTITY a \"aaaa\">]>"))), Error::Damaged);
    EXPECT_EQ(errorOf(Forge().seal(document({}, "<Notes>&a;</Notes>", "<!DOCTYPE x [<!ENTITY a SYSTEM \"file:///etc/passwd\">]>"))), Error::Damaged);
    QByteArray laughs = "<!DOCTYPE x [<!ENTITY a0 \"ha\">";
    for (int i = 1; i < 30; ++i)
        laughs += "<!ENTITY a" + QByteArray::number(i) + " \"&a" + QByteArray::number(i - 1) + ";&a" + QByteArray::number(i - 1) + ";\">";
    EXPECT_EQ(errorOf(Forge().seal(document({}, "<Notes>&a29;</Notes>", laughs + "]>"))), Error::Damaged);
    // Deep, and many.
    EXPECT_EQ(errorOf(Forge().seal(document({}, QByteArray("<Group>").repeated(100) + QByteArray("</Group>").repeated(100)))), Error::TooBig);
    Forge zip;
    zip.compression = 1;
    EXPECT_EQ(errorOf(zip.seal(document({}, QByteArray("<a/>").repeated(kMaxNodes + 1)))), Error::TooBig);
    // A small file that unpacks into a large one.
    EXPECT_EQ(errorOf(zip.seal(document({}, "<Notes>" + QByteArray(qsizetype(kMaxInner), ' ') + "</Notes>"))), Error::TooBig);
    EXPECT_LT(clock.elapsed(), 60000);
}

// Files that are whole and mean anything: some thousands of documents with pieces moved, doubled, cut or lost. None may do harm, and one that this app
// would write again says the same after.
TEST(Kdbx, AFuzzedDocument)
{
    const QByteArray entry = "<Entry><UUID>AAAAAAAAAAAAAAAAAAAAAg==</UUID><Times><LastModificationTime>AAAAAAAAAAA=</LastModificationTime><LocationChanged>2026-01-02T03:04:05Z</LocationChanged></Times>"
                             "<String><Key>URL</Key><Value>https://a.example</Value></String><String><Key>Password</Key><Value Protected=\"True\">c2VjcmV0</Value></String>"
                             "<Binary><Key>f</Key><Value Ref=\"0\"/></Binary><History><Entry><UUID>AAAAAAAAAAAAAAAAAAAAAg==</UUID></Entry></History></Entry>";
    const QByteArray seed = document("<RecycleBinEnabled>True</RecycleBinEnabled><RecycleBinUUID>AAAAAAAAAAAAAAAAAAAAAw==</RecycleBinUUID><HistoryMaxItems>1</HistoryMaxItems>",
                                     entry + "<Group><UUID>AAAAAAAAAAAAAAAAAAAAAw==</UUID>" + entry + "</Group>")
                                .replace("<DeletedObjects/>", "<DeletedObjects><DeletedObject><UUID>AAAAAAAAAAAAAAAAAAAAAg==</UUID><DeletionTime>x</DeletionTime></DeletedObject></DeletedObjects>");
    Forge forge;
    forge.inner = field(1, little(quint32(3))) + field(2, QByteArray(64, 'k')) + field(3, QByteArray("\1file")) + field(0, {});
    QRandomGenerator random(20261230);
    int read = 0;
    const int turns = qEnvironmentVariableIntValue("GF_FUZZ_TURNS") > 0 ? qEnvironmentVariableIntValue("GF_FUZZ_TURNS") : 3000;
    const auto whole = open(forge.seal(seed));
    ASSERT_NE(whole, nullptr);
    for (int turn = 0; turn < turns; ++turn) {
        QByteArray text = seed;
        for (int i = random.bounded(1, 5); i > 0; --i) {
            // Whole elements most of the time: what is no document at all ends early.
            const qsizetype from = text.indexOf('<', random.bounded(int(text.size()))), to = text.indexOf('<', from + 1 + random.bounded(200));
            if (from < 0 || to < 0)
                continue;
            switch (random.bounded(4)) {
            case 0:
                text.remove(from, to - from);
                break;
            case 1:
                text.insert(from, text.mid(from, to - from));
                break;
            case 2:
                text.insert(to, "<Entry><String><Key>UserName</Key></String></Entry>");
                break;
            default:
                text[from + random.bounded(int(to - from))] = char(random.bounded(256));
            }
        }
        QByteArray bytes = forge.seal(text);
        if (random.bounded(4) == 0)
            bytes[random.bounded(int(bytes.size()))] = char(random.bounded(256));
        Error error = Error::None;
        const auto file = File::read(bytes, "word", &error);
        if (!file)
            continue;
        ++read;
        const auto other = open(forge.seal(seed));
        absorb(*other, *file);
        absorb(*file, *whole);
        for (const Place &place : places(*file)) {
            setField(*place.entry, kPassword, "new", true);
            if (random.bounded(3) == 0)
                remember(*file, *place.entry, version(*place.entry));
        }
        const QList<Place> all = places(*file);
        if (!all.isEmpty())
            removeEntry(*file, all.at(random.bounded(int(all.size()))), 5);
        gone(*file);
        if (file->readOnly())
            continue;
        const QByteArray written = file->write();
        ASSERT_FALSE(written.isEmpty()) << text.constData();
        ASSERT_TRUE(same(*open(written)->root, *file->root));
    }
    EXPECT_GT(read, turns / 20) << "the pieces are too small to mean anything";
}

TEST(Kdbx, Dates)
{
    EXPECT_EQ(readDate(writeDate(1767090000)), 1767090000);
    EXPECT_EQ(readDate(s("2025-12-30T10:20:00Z")), 1767090000);
    // 1 January 2000, as another program writes it: 63082281600 seconds after the year 1.
    EXPECT_EQ(readDate(QString::fromLatin1(little(qint64(63082281600)).toBase64())), 946684800);
    for (const char *none : {"", "x", "AAAAAAAAAAA=", "//////////8=", "yesterday-ish", "////////////"})
        EXPECT_EQ(readDate(s(none)), 0) << none;
}

TEST(Kdbx, HistoryAndDeletions)
{
    const auto file = File::make("word", s("x"), light());
    Node *entry = addEntry(*file, 100);
    setField(*entry, kPassword, "first");
    const QString uuid = entry->value(L("UUID"));
    file->root->child(L("Meta"))->set(L("HistoryMaxItems"), s("2"));
    for (int i = 0; i < 4; ++i) {
        remember(*file, *entry, version(*entry));
        remember(*file, *entry, version(*entry)); // (the same one is there once)
        setField(*entry, kPassword, "after " + QByteArray::number(i));
        setChanged(*entry, 200 + i);
    }
    const Node *history = entry->child(L("History"));
    ASSERT_EQ(history->children.size(), 2u) << "as many as the file asks for, the oldest gone";
    EXPECT_EQ(kdbx::field(*history->children[0], kPassword), "after 1");
    EXPECT_EQ(kdbx::field(*history->children[1], kPassword), "after 2");
    EXPECT_EQ(history->children[1]->child(L("History")), nullptr);

    // A login alone goes, and the file says so; one with more in it goes to the bin.
    removeEntry(*file, places(*file).at(0), 500);
    EXPECT_TRUE(places(*file).isEmpty());
    EXPECT_EQ(gone(*file).value(uuid), 500);
    Node *noted = addEntry(*file, 100);
    setField(*noted, kNotes, "the answer to the secret question");
    const QString second = noted->value(L("UUID"));
    removeEntry(*file, places(*file).at(0), 600);
    ASSERT_EQ(places(*file).size(), 1);
    EXPECT_TRUE(places(*file).at(0).binned);
    EXPECT_FALSE(places(*file).at(0).usable);
    EXPECT_EQ(gone(*file).value(second), 600);
    // Both are in what is written.
    const auto again = open(file->write());
    EXPECT_EQ(gone(*again).size(), 2);
    // A file that wants no bin has none.
    file->root->child(L("Meta"))->set(L("RecycleBinEnabled"), s("False"));
    setField(*addEntry(*file, 100), kNotes, "x");
    for (const Place &place : places(*file)) {
        if (!place.binned)
            removeEntry(*file, place, 700);
    }
    EXPECT_EQ(places(*file).size(), 1);
}

TEST(Kdbx, ACopyIsBroughtIn)
{
    const auto file = File::make("word", s("x"), light());
    const auto add = [](File &to, const char *title, qint64 when) {
        Node *entry = addEntry(to, when);
        setField(*entry, kTitle, title);
        setField(*entry, kPassword, "old", true);
        return entry->value(L("UUID"));
    };
    const QString a = add(*file, "a", 100), b = add(*file, "b", 100), c = add(*file, "c", 100), d = add(*file, "d", 100);
    const QByteArray start = file->write();
    const auto here = open(start), there = open(start);
    const auto find = [](const File &in, const QString &uuid) -> Place {
        for (const Place &place : places(in)) {
            if (place.uuid == uuid)
                return place;
        }
        return {};
    };
    const auto change = [&](File &in, const QString &uuid, const char *password, qint64 when) {
        Node *entry = find(in, uuid).entry;
        remember(in, *entry, version(*entry));
        setField(*entry, kPassword, password);
        setChanged(*entry, when);
    };
    change(*here, a, "here", 200);
    change(*there, a, "there", 300); // the newer one
    change(*there, b, "there", 200);
    removeEntry(*there, find(*there, b), 250);
    change(*here, b, "here", 400); // changed after it was deleted there
    removeEntry(*there, find(*there, c), 250); // not touched here
    removeEntry(*here, find(*here, d), 250); // deleted here, not touched there
    there->binaries.push_back({0, "a scan"});
    Node *group = there->root->child(L("Root"))->child(L("Group"))->add(s("Group"));
    group->add(s("UUID"), s("AAAAAAAAAAAAAAAAAAAACQ=="));
    group->add(s("Name"), s("Bank"));
    const QString e = add(*there, "e", 300);
    Node *binary = find(*there, e).entry->add(s("Binary"));
    binary->add(s("Key"), s("scan.pdf"));
    binary->add(s("Value"))->attributes.append({s("Ref"), s("0")});
    here->binaries.push_back({0, "another file"}); // (the numbers of the two files are not the same)

    ASSERT_TRUE(absorb(*here, *there));
    EXPECT_EQ(kdbx::field(*find(*here, a).entry, kPassword), "there");
    const Node *history = find(*here, a).entry->child(L("History"));
    ASSERT_EQ(history->children.size(), 2u);
    EXPECT_EQ(kdbx::field(*history->children[0], kPassword), "old");
    EXPECT_EQ(kdbx::field(*history->children[1], kPassword), "here") << "the one that lost is kept";
    EXPECT_EQ(kdbx::field(*find(*here, b).entry, kPassword), "here");
    EXPECT_EQ(find(*here, c).entry, nullptr);
    EXPECT_EQ(find(*here, d).entry, nullptr);
    EXPECT_TRUE(gone(*here).contains(c) && gone(*here).contains(d));
    ASSERT_NE(find(*here, e).entry, nullptr);
    const QString number = find(*here, e).entry->child(L("Binary"))->child(L("Value"))->attributes.at(0).second;
    EXPECT_EQ(here->binaries.at(size_t(number.toInt())).data, "a scan");
    EXPECT_FALSE(here->write().isEmpty());
    // Brought in once: the same copy again has nothing new.
    EXPECT_FALSE(absorb(*here, *there));
}

// Two devices changed one entry in the same second: both take the same version, and it is dated after that second, so that every program that has the other
// one, and looks at the dates only, sees a change.
TEST(Kdbx, TwoVersionsOfOneSecond)
{
    const auto start = File::make("word", s("x"), light());
    setField(*addEntry(*start, 100), kPassword, "before", true);
    const QByteArray bytes = start->write();
    const auto changed = [&](const char *password) {
        auto file = open(bytes);
        Node &entry = *places(*file).at(0).entry;
        remember(*file, entry, version(entry));
        setField(entry, kPassword, password, true);
        setEdited(entry, 200);
        return file;
    };
    const auto a = changed("one"), b = changed("other"), a2 = changed("one"), b2 = changed("other");
    absorb(*a, *b2);
    absorb(*b, *a2);
    for (const File *file : {a.get(), b.get()}) {
        const Node &entry = *places(*file).at(0).entry;
        EXPECT_EQ(kdbx::field(entry, kPassword), kdbx::field(*places(*a).at(0).entry, kPassword));
        EXPECT_EQ(changedAt(entry), 201);
        EXPECT_TRUE(holds(entry, "one") && holds(entry, "other") && holds(entry, "before"));
    }
}

// An entry that was moved after its last change, then changed by a device whose clock is behind: whoever deletes it meanwhile did not see that.
TEST(Kdbx, WhatIsChangedIsAfterWhereItWasPut)
{
    const auto start = File::make("word", s("x"), light());
    Node *entry = addEntry(*start, 100);
    setField(*entry, kPassword, "before", true);
    setPlaced(*entry, 500);
    const QByteArray bytes = start->write();
    const auto less = open(bytes), more = open(bytes);
    const Place place = places(*less).at(0);
    removeEntry(*less, place, std::max(changedAt(*place.entry), placedAt(*place.entry)) + 1);
    setField(*places(*more).at(0).entry, kPassword, "after", true);
    setEdited(*places(*more).at(0).entry, 300);
    const auto less2 = open(less->write()), more2 = open(more->write());
    absorb(*less, *more2);
    absorb(*more, *less2);
    for (const File *file : {less.get(), more.get()}) {
        ASSERT_EQ(places(*file).size(), 1);
        EXPECT_EQ(kdbx::field(*places(*file).at(0).entry, kPassword), "after");
    }
}

// Whichever of two copies is brought into the other one, the result says the same: two devices that merge them at the same time have nothing to argue about.
TEST(Kdbx, TwoCopiesMakeTheSameFile)
{
    const auto says = [](const File &in) {
        QStringList out;
        for (const Place &place : places(in)) {
            QStringList history;
            if (const Node *versions = place.entry->child(L("History"))) {
                for (const auto &one : versions->children)
                    history.append(QString::fromUtf8(kdbx::field(*one, kPassword)) + QLatin1Char('@') + QString::number(changedAt(*one)));
            }
            out.append(QStringLiteral("%1 %2 %3@%4 %5 %6 [%7]").arg(place.uuid, place.binned ? s("bin") : s("there"), QString::fromUtf8(kdbx::field(*place.entry, kPassword))).arg(changedAt(*place.entry)).arg(placedAt(*place.entry)).arg(QString::fromUtf8(kdbx::field(*place.entry, kNotes)), history.join(QLatin1Char(' '))));
        }
        const QHash<QString, qint64> away = gone(in);
        for (auto it = away.cbegin(); it != away.cend(); ++it)
            out.append(QStringLiteral("%1 gone %2").arg(it.key()).arg(*it));
        out.sort();
        return out;
    };
    QRandomGenerator random(20261230);
    int passwords = 0;
    for (int round = 0; round < 400; ++round) {
        const auto start = File::make("word", s("x"), light());
        const auto play = [&](File &in, int steps) {
            for (int i = 0; i < steps; ++i) {
                const qint64 when = 1000 + random.bounded(12); // (many of the same second)
                QList<Place> all = places(in);
                all.removeIf([](const Place &place) { return place.binned; });
                const int what = random.bounded(10);
                if (all.isEmpty() || what < 2) {
                    Node *entry = addEntry(in, when);
                    setField(*entry, kUrl, "https://s" + QByteArray::number(random.bounded(3)) + ".example");
                    setField(*entry, kPassword, "p" + QByteArray::number(++passwords), true);
                    continue;
                }
                const Place place = all.at(random.bounded(int(all.size())));
                if (what < 7) {
                    remember(in, *place.entry, version(*place.entry));
                    setField(*place.entry, kPassword, "p" + QByteArray::number(++passwords), true);
                    if (what == 6)
                        setField(*place.entry, kNotes, "n" + QByteArray::number(random.bounded(3)));
                    setEdited(*place.entry, std::max(when, changedAt(*place.entry)));
                } else {
                    removeEntry(in, place, std::max({when, changedAt(*place.entry), placedAt(*place.entry)}) + 1);
                }
            }
        };
        play(*start, 5);
        const QByteArray bytes = start->write();
        const auto a = open(bytes), b = open(bytes);
        play(*a, 1 + random.bounded(5));
        play(*b, 1 + random.bounded(5));
        const auto a2 = open(a->write()), b2 = open(b->write());
        absorb(*a, *b2);
        absorb(*b, *a2);
        ASSERT_EQ(says(*a), says(*b)) << round;
        // And once is enough, of either.
        const QStringList both = says(*a);
        absorb(*a, *a2);
        absorb(*a, *b2);
        ASSERT_EQ(says(*a), both) << round;
        EXPECT_FALSE(absorb(*a, *b)) << round;
    }
}

// Somebody who had an older file put an entry in the recycle bin: the version that they never saw stays where it is, whichever of the two files is brought into
// the other one; and it comes out of the bin.
TEST(Kdbx, AnEarlierVersionInTheRecycleBinOfACopy)
{
    for (const bool seen : {false, true}) {
        const auto start = File::make("word", s("x"), light());
        Node *entry = addEntry(*start, 100);
        setField(*entry, kPassword, "first", true);
        setField(*entry, kNotes, "a note");
        const QByteArray before = start->write();
        remember(*start, *entry, version(*entry));
        setField(*entry, kPassword, "second", true);
        setEdited(*entry, 300);
        const QByteArray last = start->write();
        const auto phone = open(seen ? last : before);
        removeEntry(*phone, places(*phone).at(0), 700);
        ASSERT_TRUE(places(*phone).at(0).binned);
        const QByteArray binned = phone->write();
        for (const bool here : {false, true}) {
            const auto into = open(here ? last : binned), from = open(here ? binned : last);
            absorb(*into, *from);
            ASSERT_EQ(places(*into).size(), 1);
            const Place place = places(*into).at(0);
            EXPECT_EQ(place.binned, seen) << here;
            EXPECT_EQ(kdbx::field(*place.entry, kPassword), "second");
            EXPECT_TRUE(holds(*place.entry, "first"));
            EXPECT_FALSE(absorb(*into, *from)) << "and once is enough";
        }
    }
}

// A program whose clock is behind changed an entry: its change is dated before the version that it took the place of, which the history has. An entry that was
// deleted before that one is not deleted, and one that is deleted now is.
TEST(Kdbx, AChangeOfAClockThatIsBehind)
{
    const auto start = File::make("word", s("x"), light());
    Node *entry = addEntry(*start, 100);
    setField(*entry, kPassword, "first", true);
    const auto deleted = open(start->write());
    removeEntry(*deleted, places(*deleted).at(0), 130);
    remember(*start, *entry, version(*entry));
    setField(*entry, kPassword, "second", true);
    setEdited(*entry, 400);
    remember(*start, *entry, version(*entry));
    setField(*entry, kPassword, "third", true);
    setChanged(*entry, 120);
    const QByteArray changed = start->write();
    for (const bool here : {false, true}) {
        const auto into = open(here ? changed : deleted->write()), from = open(here ? deleted->write() : changed);
        absorb(*into, *from);
        ASSERT_EQ(places(*into).size(), 1) << here;
        EXPECT_EQ(kdbx::field(*places(*into).at(0).entry, kPassword), "third");
    }
    const auto now = open(changed);
    removeEntry(*now, places(*now).at(0), lastOf(*places(*now).at(0).entry) + 1);
    absorb(*now, *open(changed));
    EXPECT_EQ(places(*now).size(), 0);
}

// Two entries of one login were made one, and another device had written the one that went: what it wrote is in the history of the one that stays.
TEST(Kdbx, WhatWasWrittenInAnEntryThatWasFolded)
{
    const auto file = File::make("word", s("x"), light());
    const auto add = [&](const char *password, qint64 when) {
        Node *entry = addEntry(*file, when);
        setField(*entry, kUrl, "https://a.example");
        setField(*entry, kPassword, password, true);
        return entry->value(L("UUID"));
    };
    const auto find = [](const File &in, const QString &uuid) {
        const QList<Place> all = places(in);
        const auto it = std::find_if(all.cbegin(), all.cend(), [&](const Place &place) { return place.uuid == uuid; });
        return it == all.cend() ? Place() : *it;
    };
    const QString first = add("first", 200), stays = add("stays", 300);
    const auto here = open(file->write()), there = open(file->write());
    Deletions folded;
    fold(*here, *find(*here, stays).entry, find(*here, first), &folded);
    markDeleted(*here, folded);
    EXPECT_EQ(find(*here, first).entry, nullptr);
    EXPECT_TRUE(holds(*find(*here, stays).entry, "first"));
    EXPECT_EQ(gone(*here).value(first), 201) << "of when it was, not of now: one that is changed after it is another matter";
    // (it was written twice in one second, and here is the other of the two)
    setField(*find(*there, first).entry, kPassword, "of the same second", true);
    const QByteArray theirs = there->write();
    EXPECT_TRUE(absorb(*here, *there));
    EXPECT_EQ(find(*here, first).entry, nullptr);
    EXPECT_TRUE(holds(*find(*here, stays).entry, "of the same second"));
    EXPECT_FALSE(absorb(*here, *open(theirs)));
    // The other way round it is the same.
    EXPECT_TRUE(absorb(*there, *here));
    EXPECT_EQ(find(*there, first).entry, nullptr);
    EXPECT_TRUE(holds(*find(*there, stays).entry, "of the same second"));
}

// What no program writes: one identifier for two entries, in groups that are not the same.
TEST(Kdbx, ACopyThatNamesTwoEntriesTheSame)
{
    const auto one = [](const char *password, int day) {
        return QByteArray("<Entry><UUID>AAAAAAAAAAAAAAAAAAAAAg==</UUID><Times><LastModificationTime>2026-01-01T00:00:00Z</LastModificationTime><LocationChanged>2026-01-0") + QByteArray::number(day)
            + "T00:00:00Z</LocationChanged></Times><String><Key>Password</Key><Value>" + password + "</Value></String></Entry>";
    };
    const auto group = [](int number, const QByteArray &inside) {
        return "<Group><UUID>" + (QByteArray(15, '\0') + char(number)).toBase64() + "</UUID><Name>g</Name>" + inside + "</Group>";
    };
    const auto here = open(Forge().seal(document({}, one("a", 1)))), there = open(Forge().seal(document({}, group(5, one("b", 2)) + group(6, one("c", 3)))));
    EXPECT_TRUE(absorb(*here, *there));
    QList<Place> all = places(*here);
    ASSERT_EQ(all.size(), 1);
    EXPECT_EQ(all.at(0).group->value(L("UUID")), QString::fromLatin1((QByteArray(15, '\0') + char(6)).toBase64())) << "where it was moved last";
    EXPECT_FALSE(here->write().isEmpty());
    // And one that was not here: it is added once.
    const auto empty = open(Forge().seal(document()));
    EXPECT_TRUE(absorb(*empty, *there));
    EXPECT_EQ(places(*empty).size(), 1);
}

// Deleted in a copy, and put back in its place here since: the later of the two dates wins, on whichever side it is.
TEST(Kdbx, ADeletionInACopyThatWasTakenBack)
{
    const auto file = [](int placed, int deleted) {
        const QByteArray id = "<UUID>AAAAAAAAAAAAAAAAAAAAAg==</UUID>", day = "2026-01-0";
        QByteArray text = document({}, "<Entry>" + id + "<Times><LastModificationTime>2026-01-01T00:00:00Z</LastModificationTime><LocationChanged>" + day + QByteArray::number(placed) + "T00:00:00Z</LocationChanged></Times></Entry>");
        if (deleted)
            text = document().replace("<DeletedObjects/>", "<DeletedObjects><DeletedObject>" + id + "<DeletionTime>" + day + QByteArray::number(deleted) + "T00:00:00Z</DeletionTime></DeletedObject></DeletedObjects>");
        return open(Forge().seal(text));
    };
    const auto left = [](const std::unique_ptr<File> &into, const std::unique_ptr<File> &from) {
        absorb(*into, *from);
        return places(*into).size();
    };
    EXPECT_EQ(left(file(5, 0), file(0, 3)), 1);
    EXPECT_EQ(left(file(2, 0), file(0, 3)), 0);
    EXPECT_EQ(left(file(0, 3), file(5, 0)), 1);
    EXPECT_EQ(left(file(0, 3), file(2, 0)), 0);
}

TEST(Kdbx, TheAgeOfAFile)
{
    const auto file = File::make("word", s("x"), light());
    const QString a = addEntry(*file, 100000)->value(L("UUID"));
    const qint64 made = newest(*file, QDateTime::currentSecsSinceEpoch() + 5); // (its group is of now)
    const auto date = [&](qint64 when) { return newest(*file, when); };
    EXPECT_LE(made, QDateTime::currentSecsSinceEpoch() + 5);
    EXPECT_GT(made, 100000);
    const qint64 later = made + 1000;
    Node *entry = places(*file).at(0).entry;
    entry->child(L("Times"))->set(L("LastAccessTime"), writeDate(later));
    entry->child(L("Times"))->set(L("ExpiryTime"), writeDate(later));
    EXPECT_EQ(date(later), made) << "it was looked at, and it expires: that is no change";
    entry->child(L("Times"))->set(L("LocationChanged"), writeDate(later));
    EXPECT_EQ(placedAt(*entry), later);
    EXPECT_EQ(date(later), later);
    EXPECT_EQ(date(later - 1), made) << "a date that is still to come is a clock that is wrong";
    removeEntry(*file, places(*file).at(0), later + 7);
    EXPECT_EQ(date(later + 100), later + 7);
    EXPECT_TRUE(gone(*file).contains(a));
}

// Run by tests/integration/passwords_kdbx.sh with a file of another program (GF_KDBX, GF_KDBX_PASSWORD): what it says, as lines, and the same file written
// again by this app at GF_KDBX_OUT, with one login more.
TEST(OtherPrograms, AFileOfAnother)
{
    const QString path = qEnvironmentVariable("GF_KDBX"), out = qEnvironmentVariable("GF_KDBX_OUT");
    if (path.isEmpty())
        GTEST_SKIP() << "run by tests/integration/passwords_kdbx.sh";
    const QByteArray password = qgetenv("GF_KDBX_PASSWORD");
    std::unique_ptr<File> file;
    if (qEnvironmentVariableIsSet("GF_KDBX_MAKE")) {
        file = File::make(password, s("Shared"));
        ASSERT_NE(file, nullptr);
    } else {
        QFile in(path);
        ASSERT_TRUE(in.open(QIODevice::ReadOnly));
        Error error = Error::None;
        file = File::read(in.readAll(), password, &error);
        ASSERT_NE(file, nullptr) << int(error);
        EXPECT_FALSE(file->readOnly());
    }
    for (const Place &place : places(*file))
        printf("ENTRY %s|%s|%s|%s|%s|%d|%d\n", kdbx::field(*place.entry, kTitle).constData(), kdbx::field(*place.entry, kUser).constData(), kdbx::field(*place.entry, kPassword).constData(),
               kdbx::field(*place.entry, kUrl).constData(), kdbx::field(*place.entry, kNotes).replace('\n', '~').constData(), int(place.usable),
               int(place.entry->child(L("History")) ? place.entry->child(L("History"))->children.size() : 0));
    if (out.isEmpty())
        return;
    const auto keep = [&] {
        const QByteArray bytes = file->write();
        ASSERT_FALSE(bytes.isEmpty());
        QFile to(out);
        ASSERT_TRUE(to.open(QIODevice::WriteOnly) && to.write(bytes) == bytes.size());
    };
    // Deleted, as the synchronisation does: dated just after what the entry was.
    if (const QByteArray title = qgetenv("GF_KDBX_DELETE"); !title.isEmpty()) {
        for (const Place &place : places(*file)) {
            if (kdbx::field(*place.entry, kTitle) == title)
                removeEntry(*file, place, std::max(changedAt(*place.entry), placedAt(*place.entry)) + 1);
        }
        keep();
        return;
    }
    Node *entry = addEntry(*file, 1767090000);
    setField(*entry, kTitle, "added.example");
    setField(*entry, kUser, s("élodie").toUtf8());
    setField(*entry, kPassword, s("of ours & <ours> ☀").toUtf8(), true);
    setField(*entry, kUrl, "https://added.example");
    for (const Place &place : places(*file)) {
        if (kdbx::field(*place.entry, kTitle) == "changed.example") {
            remember(*file, *place.entry, version(*place.entry));
            setField(*place.entry, kPassword, "changed by us", true);
            setChanged(*place.entry, 1893456000);
        }
    }
    keep();
}
