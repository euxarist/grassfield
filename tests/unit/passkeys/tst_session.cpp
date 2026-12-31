// What grassfield-passkeys keeps and shows (apps/passkeys/src): the text of a secret, the names of a site made fit to be read, and the
// words between it and its window.
#include "consent.h"
#include "shown.h"
#include "vault.h"

#include <gtest/gtest.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include <malloc.h>

#ifndef __SANITIZE_ADDRESS__
// Memory as the next program to have it would find it: every block that is given back is searched first, whoever gives it (the C++ library, Qt).
namespace freed {
thread_local const grassfield::passkeys::Bytes *wanted = nullptr;
thread_local int found = 0;

void search(const void *block)
{
    if (block && wanted && memmem(block, malloc_usable_size(const_cast<void *>(block)), wanted->data(), wanted->size()))
        ++found;
}
} // namespace freed

extern "C" {
void __libc_free(void *);
void *__libc_malloc(std::size_t);

void free(void *block) noexcept
{
    freed::search(block);
    __libc_free(block);
}

// Always another block: whether this one could have grown where it was is luck.
void *realloc(void *block, std::size_t size) noexcept
{
    void *other = __libc_malloc(size);
    if (block && other) {
        std::memcpy(other, block, std::min(size, malloc_usable_size(block)));
        free(block);
    }
    return other;
}
}
#endif

using namespace grassfield::passkeys;

namespace {

vault::Item item()
{
    vault::Item i;
    i.site = "example.org";
    i.account = {Bytes(32, 0xfb), {0, 255}, "ewa@example.org", "Ewa \"E\"\n", "work", 1735500000};
    i.key = SecretBytes({1, 2, 3, 0, 250});
    return i;
}

} // namespace

TEST(Vault, ReadsBackWhatItKeeps)
{
    const QByteArray secret = vault::pack(item());
    // A Vault without a password is a text file: a line break would have it refused whole at the next login, and a "\\" be read as an escape.
    EXPECT_EQ(secret.count('.'), 1);
    EXPECT_TRUE(std::all_of(secret.cbegin(), secret.cend(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.'; })) << secret.constData();
    EXPECT_FALSE(secret.sliced(secret.indexOf('.')).contains(secret.first(secret.indexOf('.')))) << "the key is before the point only";
    const auto back = vault::unpack(secret, true);
    ASSERT_TRUE(back);
    EXPECT_EQ(back->site, "example.org");
    EXPECT_EQ(back->account.credential, item().account.credential);
    EXPECT_EQ(back->account.user, item().account.user);
    EXPECT_EQ(back->account.name, item().account.name);
    EXPECT_EQ(back->account.displayName, item().account.displayName);
    EXPECT_EQ(back->account.title, "work");
    EXPECT_EQ(back->account.created, 1735500000u);
    EXPECT_EQ(back->key.get(), item().key.get());
    EXPECT_TRUE(vault::unpack(secret, false)->key.empty()) << "a list has no key in it";
}

// The private key goes from the Vault to one signature, or from its making to the Vault, and no copy of it stays behind.
TEST(Vault, LeavesNoCopyOfTheKeyInMemoryThatIsGivenBack)
{
#ifdef __SANITIZE_ADDRESS__
    GTEST_SKIP() << "the sanitizer has free() for itself";
#else
    Bytes key(138);
    for (std::size_t i = 0; i < key.size(); ++i)
        key[i] = std::uint8_t(31 * i + 7);
    vault::Item made = item();
    made.key = SecretBytes(Bytes(key));
    const QByteArray text = vault::encoded(key);
    // A part of it from the middle: the first bytes of a free block are the allocator's.
    const Bytes raw(key.begin() + 48, key.begin() + 80);
    const Bytes written(text.begin() + 64, text.begin() + 96);
    const auto copies = [](const Bytes &wanted, auto &&work) {
        freed::found = 0;
        freed::wanted = &wanted;
        work();
        freed::wanted = nullptr;
        return freed::found;
    };
    // The search finds what is there, in the memory of the C++ library and in Qt's.
    const auto used = [](const void *data) { asm volatile("" : : "g"(data) : "memory"); }; // or the compiler makes no copy at all
    ASSERT_EQ(copies(raw, [&] { used(Bytes(key).data()); }), 1);
    ASSERT_EQ(copies(written, [&] { used(QByteArray(text.constData(), text.size()).constData()); }), 1);
    for (const Bytes &wanted : {raw, written}) {
        QByteArray secret;
        std::optional<vault::Item> back;
        EXPECT_EQ(copies(wanted, [&] { secret = vault::pack(made); }), 0);
        EXPECT_EQ(copies(wanted, [&] { back = vault::unpack(secret, true); }), 0);
        ASSERT_TRUE(back);
        EXPECT_EQ(back->key.get(), key);
        EXPECT_EQ(copies(wanted, [&] { back.reset(); }), 0);
    }
#endif
}

// The file that a passkey of before 1.0.0-rc22 made unreadable, as gnome-keyring 51.1 wrote it: nothing else in it changes.
TEST(VaultText, AFormerPasskeyInAFileIsPutOnOneLine)
{
    QTemporaryDir folder;
    const auto write = [&](const char *name, const QByteArray &text) {
        QFile file(folder.filePath(QLatin1String(name)));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(text);
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    };
    const auto read = [&](const char *name) {
        QFile file(folder.filePath(QLatin1String(name)));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray now = vault::pack(item()), key = now.first(now.indexOf('.'));
    const QByteArray former = key + '\n' + QByteArray::fromBase64(now.sliced(key.size() + 1), QByteArray::Base64UrlEncoding);
    const auto file = [](const QByteArray &first, const QByteArray &second) {
        return "[keyring]\ndisplay-name=Default keyring\n\n[1]\nitem-type=0\nsecret=" + first + "\nmtime=1\n\n[2]\nsecret=pass\\\\word\n\n[3]\nsecret=" + second + "\nmtime=2\n\n[3:attribute0]\nname=a\n";
    };
    write("Default_keyring.keyring", file(former, former));
    write("other.keyring", file("two\n{\"lines\":1}", "YWJj"));
    write("login.keyring", "GnomeKeyring\n\r" + former);
    write("notes.txt", file(former, former));
    ASSERT_TRUE(QFile::link(folder.filePath(QStringLiteral("notes.txt")), folder.filePath(QStringLiteral("link.keyring"))));

    EXPECT_EQ(vault::mend(folder.path()), 2);
    EXPECT_EQ(read("Default_keyring.keyring"), file(now, now));
    EXPECT_EQ(QFile::permissions(folder.filePath(QStringLiteral("Default_keyring.keyring"))) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());
    EXPECT_EQ(read("other.keyring"), file("two\n{\"lines\":1}", "YWJj")) << "another program's";
    EXPECT_EQ(read("login.keyring"), "GnomeKeyring\n\r" + former) << "one with a password";
    EXPECT_EQ(read("notes.txt"), file(former, former));
    // Once is enough; and what is cut short stays as it is.
    EXPECT_EQ(vault::mend(folder.path()), 0);
    write("cut.keyring", "[keyring]\n\n[1]\nsecret=" + former);
    EXPECT_EQ(vault::mend(folder.path()), 0);
    EXPECT_EQ(vault::mend(folder.filePath(QStringLiteral("none"))), 0);
}

TEST(Vault, WhatIsNotOursIsNoPasskey)
{
    const QByteArray good = vault::pack(item());
    const QByteArray key = good.first(good.indexOf('.') + 1);
    const QByteArray names = QByteArray::fromBase64(good.sliced(key.size()), QByteArray::Base64UrlEncoding);
    const auto said = [&](const QByteArray &json) { return key + json.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals); };
    const auto with = [&](const char *name, const QJsonValue &value) {
        QJsonObject o = QJsonDocument::fromJson(names).object();
        o.insert(QLatin1String(name), value);
        return said(QJsonDocument(o).toJson(QJsonDocument::Compact));
    };
    ASSERT_TRUE(vault::unpack(with("name", QStringLiteral("x")), true));
    // As it was kept before 1.0.0-rc22, on two lines.
    const auto before = vault::unpack(key.chopped(1) + '\n' + names, true);
    ASSERT_TRUE(before);
    EXPECT_EQ(before->key.get(), item().key.get());
    EXPECT_EQ(before->account.displayName, item().account.displayName);
    for (const QByteArray &secret : {QByteArray(), QByteArray("\n"), QByteArray("."), QByteArray(".\n{}"), QByteArray("a password"), key, key + "{}", key.chopped(1) + "\n{}", said("{}"), said("[1]"), QByteArray("****.") + good.sliced(key.size()),
                                     with("site", QString()), with("site", 3), with("credential", QStringLiteral("AAAA")), with("credential", QStringLiteral("*")),
                                     with("user", QString()), with("user", QString(200, QLatin1Char('A'))), good + QByteArray(20000, ' ')})
        EXPECT_FALSE(vault::unpack(secret, true)) << secret.left(80).constData();
}

TEST(Shown, OneLineWithNothingInvisible)
{
    EXPECT_EQ(shownText("  Ewa \t\n Nowak  "), QStringLiteral("Ewa Nowak"));
    EXPECT_EQ(shownText("a\u202egro.elgoog\u202c\u2066b\u200b\ufeffc"), QStringLiteral("agro.elgoogbc"));
    EXPECT_EQ(shownText("<b>x</b> & \"y\""), QStringLiteral("<b>x</b> & \"y\""));
    EXPECT_EQ(shownText("\xf0\x9f\x8c\xbe grass"), QString::fromUtf8("\xf0\x9f\x8c\xbe grass"));
    EXPECT_EQ(shownText("\xff\xfe"), QString::fromUtf8("\xef\xbf\xbd\xef\xbf\xbd"));
    EXPECT_EQ(shownText(std::string(1000, 'a')).size(), kLongestShown);
    EXPECT_TRUE(shownText(std::string(1000, 'a')).endsWith(QChar(0x2026)));
    EXPECT_EQ(shownText("\n\t"), QString());
    // Letters and signs that are drawn as nothing.
    for (const char *blank : {"\u115f", "\u1160", "\u2800", "\u3164", "\uffa0"}) {
        EXPECT_EQ(shownText(std::string(blank) + blank), QString()) << blank;
        EXPECT_EQ(shownText(std::string("Ewa") + blank + blank + "Nowak" + blank), QStringLiteral("Ewa Nowak")) << blank;
    }
    EXPECT_EQ(shownText("\ud55c\uae00 \u2801"), QString::fromUtf8("\ud55c\uae00 \u2801")) << "the same scripts, written";
    std::string tower = "e";
    for (int i = 0; i < 50; ++i)
        tower += "\u0301";
    EXPECT_EQ(shownText(tower).size(), 3);
}

TEST(Shown, AnAccountHasTheMostUsefulName)
{
    Account a;
    EXPECT_EQ(accountLine(a), QString());
    a.displayName = "Ewa";
    EXPECT_EQ(accountLine(a), QStringLiteral("Ewa"));
    a.name = "ewa@example.org";
    EXPECT_EQ(accountLine(a), QStringLiteral("ewa@example.org (Ewa)"));
    a.displayName = "ewa@example.org";
    EXPECT_EQ(accountLine(a), QStringLiteral("ewa@example.org"));
    a.title = "Work";
    EXPECT_EQ(accountLine(a), QStringLiteral("Work"));
}

TEST(Consent, SaysTheQuestionAndNothingElse)
{
    Question q{Question::Kind::SignIn, "example.org", {item().account, Account{}}};
    const QByteArray json = Consent::toJson(q);
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    EXPECT_EQ(o.keys(), (QStringList{QStringLiteral("accounts"), QStringLiteral("kind"), QStringLiteral("site")}));
    EXPECT_EQ(o.value(QLatin1String("kind")).toString(), QStringLiteral("signin"));
    EXPECT_EQ(o.value(QLatin1String("accounts")).toArray(), (QJsonArray{QStringLiteral("work"), QString()}));
    EXPECT_FALSE(json.contains(vault::encoded(item().account.credential)));
    q.accounts.assign(1000, Account{});
    EXPECT_EQ(QJsonDocument::fromJson(Consent::toJson(q)).object().value(QLatin1String("accounts")).toArray().size(), 32);
}

TEST(Consent, OnlyAWholeYesIsAYes)
{
    EXPECT_EQ(Consent::fromAnswer("yes 0\n", 1), 0u);
    EXPECT_EQ(Consent::fromAnswer("yes 0\n", 0), 0u);
    EXPECT_EQ(Consent::fromAnswer("yes 2\n", 3), 2u);
    for (const char *no : {"", "yes", "yes\n", "yes 0", "yes \n", "yes -1\n", "yes 3\n", "yes 0x1\n", "yes 0\nyes 1\n", "no 0\n", "YES 0\n", "yes 4294967296\n", " yes 0\n"})
        EXPECT_EQ(Consent::fromAnswer(no, 3), std::nullopt) << no;
    EXPECT_EQ(Consent::fromAnswer("yes 40\n", 100), std::nullopt) << "one that was not shown";
}
