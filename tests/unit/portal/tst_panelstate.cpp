// docs/specs/system-dialogs.md FC5: what the Open and Save panels remember per application (portal-filechooser.json).
#include <gtest/gtest.h>

#include "panelstate.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <csignal>

#include <sys/resource.h>

using grassfield::portal::PanelState;

TEST(PanelState, RemembersEachApplicationsFolderViewAndSize)
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("state/portal-filechooser.json"));
    {
        PanelState state(file);
        EXPECT_TRUE(state.entry(QStringLiteral("org.example.A")).folder.isEmpty()); // nothing yet, nothing created
        EXPECT_FALSE(QFile::exists(file));
        EXPECT_TRUE(state.remember(QStringLiteral("org.example.A"), {QStringLiteral("file:///home/u/Pictures"), QStringLiteral("gallery"), true, 0}, 10));
        EXPECT_TRUE(state.remember(QString(), {QStringLiteral("file:///tmp"), QStringLiteral("list"), false, 0}, 11));
    }
    PanelState again(file);
    const PanelState::Entry a = again.entry(QStringLiteral("org.example.A"));
    EXPECT_EQ(a.folder, QStringLiteral("file:///home/u/Pictures"));
    EXPECT_EQ(a.view, QStringLiteral("gallery"));
    EXPECT_TRUE(a.expanded);
    EXPECT_EQ(a.used, 10);
    EXPECT_EQ(again.entry(QString()).view, QStringLiteral("list"));
}

// A folder with a space or any letter, as QML prints its URL (the space as it is) or encoded: the same folder, kept encoded
// (review of step 4b, BLOCKER 1).
TEST(PanelState, KeepsAFolderWithASpace)
{
    QTemporaryDir dir;
    PanelState state(dir.filePath(QStringLiteral("portal-filechooser.json")));
    const QString kept = QStringLiteral("file:///home/u/My%20Documents/R%C3%A9sum%C3%A9s");
    state.remember(QStringLiteral("a"), {QString::fromUtf8("file:///home/u/My Documents/R\u00e9sum\u00e9s"), QStringLiteral("list"), false, 0}, 1);
    EXPECT_EQ(state.entry(QStringLiteral("a")).folder, kept);
    state.remember(QStringLiteral("b"), {kept, QStringLiteral("list"), false, 0}, 2);
    EXPECT_EQ(state.entry(QStringLiteral("b")).folder, kept);
    // A query or a fragment is no folder.
    state.remember(QStringLiteral("c"), {QStringLiteral("file:///home/u/a#b"), QStringLiteral("list"), false, 0}, 3);
    EXPECT_TRUE(state.entry(QStringLiteral("c")).folder.isEmpty());
}

TEST(PanelState, KeepsOnlyWhatItCanUse)
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("portal-filechooser.json"));
    PanelState state(file);
    // A remote folder, a relative one and an unknown view are not kept.
    state.remember(QStringLiteral("a"), {QStringLiteral("smb://host/share"), QStringLiteral("cover-flow"), false, 0}, 1);
    EXPECT_TRUE(state.entry(QStringLiteral("a")).folder.isEmpty());
    EXPECT_TRUE(state.entry(QStringLiteral("a")).view.isEmpty());
    state.remember(QStringLiteral("b"), {QStringLiteral("file:relative"), QStringLiteral("icons"), false, 0}, 2);
    EXPECT_TRUE(state.entry(QStringLiteral("b")).folder.isEmpty());

    // Bounded: the least recently used application goes first.
    for (int i = 0; i < PanelState::kMaxApps + 5; ++i)
        state.remember(QStringLiteral("app%1").arg(i), {QStringLiteral("file:///tmp"), QStringLiteral("list"), false, 0}, 100 + i);
    PanelState read(file);
    EXPECT_TRUE(read.entry(QStringLiteral("app0")).folder.isEmpty());
    EXPECT_EQ(read.entry(QStringLiteral("app%1").arg(PanelState::kMaxApps + 4)).folder, QStringLiteral("file:///tmp"));
    QFile f(file);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    EXPECT_EQ(QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("apps")).toObject().size(), PanelState::kMaxApps);
}

TEST(PanelState, AnUnusableFileIsAnEmptyMemory)
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("portal-filechooser.json"));
    for (const QByteArray &content : {QByteArray("not json"), QByteArray("[1,2]"), QByteArray(R"({"version": 2, "apps": {}})"),
                                      QByteArray(R"({"version": 1, "apps": {"a": "x"}})")}) {
        QFile f(file);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(content);
        f.close();
        PanelState state(file);
        EXPECT_TRUE(state.entry(QStringLiteral("a")).folder.isEmpty()) << content.constData();
        // And it is replaced whole by the next write.
        EXPECT_TRUE(state.remember(QStringLiteral("a"), {QStringLiteral("file:///tmp"), {}, false, 0}, 1));
        EXPECT_EQ(PanelState(file).entry(QStringLiteral("a")).folder, QStringLiteral("file:///tmp"));
    }
    // Oversized: not read.
    QFile big(file);
    ASSERT_TRUE(big.open(QIODevice::WriteOnly | QIODevice::Truncate));
    big.write(R"({"version": 1, "apps": {"a": {"folder": "file:///tmp"}}})");
    big.write(QByteArray(PanelState::kMaxFileBytes, ' '));
    big.close();
    EXPECT_TRUE(PanelState(file).entry(QStringLiteral("a")).folder.isEmpty());
}

namespace {
// No file of this process grows past `bytes` while this lives: a write stops there, as on a disk that is full.
struct SmallFiles {
    explicit SmallFiles(rlim_t bytes)
    {
        ::getrlimit(RLIMIT_FSIZE, &was);
        handler = ::signal(SIGXFSZ, SIG_IGN);
        const rlimit small{bytes, was.rlim_max};
        ::setrlimit(RLIMIT_FSIZE, &small);
    }
    ~SmallFiles()
    {
        ::setrlimit(RLIMIT_FSIZE, &was);
        ::signal(SIGXFSZ, handler);
    }
    rlimit was{};
    void (*handler)(int) = SIG_DFL;
};
} // namespace

// Stability audit ST-F10: all of the memory is written, or the file stays as it was. Qt reports no error for a part of a text
// larger than its buffer (16 KiB) that a full disk took, and the cut file replaced the whole one: every application's folder,
// view and size lost at the next start.
TEST(PanelState, AMemoryTheDiskTakesOnlyAPartOfLeavesTheFileAsItWas)
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("portal-filechooser.json"));
    const auto read = [&file] {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(missing)");
    };
    PanelState state(file);
    const QString deep = QStringLiteral("file:///home/u/") + QString(400, QLatin1Char('d'));
    for (int i = 0; i < 60; ++i)
        ASSERT_TRUE(state.remember(QStringLiteral("org.example.App%1").arg(i), {deep, QStringLiteral("list"), false, 0}, 100 + i));
    const QByteArray whole = read();
    ASSERT_GT(whole.size(), 20000) << "larger than Qt's buffer: the case its own check does not see";
    bool kept = true;
    {
        const SmallFiles limit(4096);
        kept = state.remember(QStringLiteral("org.example.Late"), {deep, QStringLiteral("list"), false, 0}, 999);
    }
    EXPECT_FALSE(kept) << "a memory cut at 4096 bytes was reported as written";
    EXPECT_EQ(read(), whole) << "the file was replaced by a part of the new memory";
    EXPECT_EQ(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{QStringLiteral("portal-filechooser.json")}) << "no part of it is left beside";
    EXPECT_EQ(PanelState(file).entry(QStringLiteral("org.example.App7")).folder, deep);
    // With room again it is written whole.
    EXPECT_TRUE(state.remember(QStringLiteral("org.example.Late"), {deep, QStringLiteral("list"), false, 0}, 1000));
    EXPECT_EQ(PanelState(file).entry(QStringLiteral("org.example.Late")).used, 1000);
}
