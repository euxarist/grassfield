#include "colorprofiles.h"
#include "fontfiles.h"

#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <gtest/gtest.h>

// The person's own fonts (Settings > General > Fonts; audit 2, A11-41): what is taken for a font, where it goes, and what may be taken out.
using namespace grassfield::settings;

namespace {

// A font's first four bytes and nothing of a font after them: what was installed before the scan (stability audit 2026-12-30, ST-F07).
const QByteArray kFont = QByteArray("\0\1\0\0", 4) + "the rest of a font";

QString put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    EXPECT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(data);
    return path;
}

QByteArray read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// A font fontconfig reads: the repository's own (the binary is in .dev/build).
QByteArray realFont()
{
    return read(QFileInfo(QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath()).path() + QStringLiteral("/../../ui/Grassfield/Ui/fonts/GrassfieldSans-Regular.ttf"));
}

bool hasScanner()
{
    return !QStandardPaths::findExecutable(QStringLiteral("fc-scan")).isEmpty();
}

// A scanner of the test's own: a script that takes fc-scan's arguments.
QString scanner(const QTemporaryDir &dir, const char *name, const QByteArray &body)
{
    const QString path = dir.filePath(QString::fromLatin1(name));
    QFile f(path);
    EXPECT_TRUE(f.open(QIODevice::WriteOnly));
    f.write("#!/bin/sh\n" + body + "\n");
    f.close();
    EXPECT_TRUE(QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    return path;
}

} // namespace

TEST(FontFiles, InstallsAFontAndKeepsBothOfOneName)
{
    if (!hasScanner())
        GTEST_SKIP() << "fc-scan is not installed";
    const QByteArray real = realFont();
    ASSERT_GT(real.size(), 1000);
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("share/fonts"));
    const QString font = put(dir.filePath(QStringLiteral("Écriture d’été.ttf")), real);
    EXPECT_EQ(fontfiles::install(font, folder), QString());
    EXPECT_EQ(read(folder + QStringLiteral("/Écriture d’été.ttf")), real);
    // The same again: nothing more. Another file of the same name: both.
    EXPECT_EQ(fontfiles::install(font, folder), QString());
    EXPECT_EQ(fontfiles::filesIn(folder).size(), 1);
    put(font, real + "two");
    EXPECT_EQ(fontfiles::install(font, folder), QString());
    EXPECT_EQ(read(folder + QStringLiteral("/Écriture d’été.ttf")), real);
    EXPECT_EQ(read(folder + QStringLiteral("/Écriture d’été (2).ttf")), real + "two");
    EXPECT_TRUE(QFile::exists(font)) << "the file one chose stays where it is";
}

// Stability audit 2026-12-30, ST-F07: a file with a font's first bytes was copied where every app loads its fonts from.
TEST(FontFiles, ADamagedFontIsRefusedBeforeAnythingIsWritten)
{
    if (!hasScanner())
        GTEST_SKIP() << "fc-scan is not installed";
    const QByteArray real = realFont();
    ASSERT_GT(real.size(), 1000);
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("fonts"));
    for (const auto &[name, data] : {std::pair{"magic.ttf", kFont}, {"cut.ttf", real.left(3000)}, {"otto.otf", QByteArray("OTTO") + QByteArray(4096, 'x')}}) {
        const QString font = put(dir.filePath(QString::fromLatin1(name)), data);
        EXPECT_FALSE(fontfiles::scansAsFont(font)) << name;
        EXPECT_EQ(fontfiles::install(font, folder), QStringLiteral("the font file is damaged")) << name;
    }
    EXPECT_FALSE(QFileInfo::exists(folder)) << "nothing was made";
    EXPECT_TRUE(fontfiles::scansAsFont(put(dir.filePath(QStringLiteral("real.ttf")), real)));
}

// The scan is a process of its own: what it does with the file stays there.
TEST(FontFiles, AScannerThatCrashesNeverEndsOrSaysNothingRefusesTheFont)
{
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("fonts"));
    const QString font = put(dir.filePath(QStringLiteral("a.ttf")), kFont);
    EXPECT_FALSE(fontfiles::scansAsFont(font, scanner(dir, "crashes", "kill -SEGV $$")));
    EXPECT_FALSE(fontfiles::scansAsFont(font, scanner(dir, "fails", "echo TrueType; exit 1")));
    EXPECT_FALSE(fontfiles::scansAsFont(font, scanner(dir, "silent", "exit 0")));
    QElapsedTimer t;
    t.start();
    EXPECT_FALSE(fontfiles::scansAsFont(font, scanner(dir, "hangs", "exec sleep 30"), 300));
    EXPECT_LT(t.elapsed(), 5000) << "the scan was waited for past its limit";
    EXPECT_NE(fontfiles::install(font, folder, scanner(dir, "crashes2", "kill -SEGV $$")), QString());
    EXPECT_FALSE(QFileInfo::exists(folder));
    // The scanner's word is what counts, and it is given the file's path.
    const QString reads = scanner(dir, "reads", "[ \"$3\" = \"" + QFile::encodeName(font) + "\" ] && echo TrueType");
    EXPECT_TRUE(fontfiles::scansAsFont(font, reads));
    EXPECT_EQ(fontfiles::install(font, folder, reads), QString());
    EXPECT_EQ(read(folder + QStringLiteral("/a.ttf")), kFont);
    // No fontconfig tools at all: the first bytes decide alone, as they did.
    EXPECT_TRUE(fontfiles::scansAsFont(font, dir.filePath(QStringLiteral("absent"))));
}

TEST(FontFiles, RefusesWhatIsNotAFont)
{
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("fonts"));
    // By its name or its first bytes, whatever a scanner would say of it.
    const QString any = scanner(dir, "any", "echo TrueType");
    EXPECT_NE(fontfiles::install(put(dir.filePath(QStringLiteral("a.ttf")), "PK\3\4 a zip"), folder, any), QString());
    EXPECT_NE(fontfiles::install(put(dir.filePath(QStringLiteral("a.sh")), kFont), folder, any), QString());
    EXPECT_NE(fontfiles::install(put(dir.filePath(QStringLiteral("empty.otf")), ""), folder), QString());
    EXPECT_NE(fontfiles::install(dir.filePath(QStringLiteral("absent.ttf")), folder), QString());
    EXPECT_NE(fontfiles::install(dir.path(), folder), QString());
    EXPECT_NE(fontfiles::install(QStringLiteral("a.ttf"), folder), QString());
    EXPECT_FALSE(QFileInfo::exists(folder)) << "nothing was made";
    EXPECT_TRUE(fontfiles::isFont("OTTO...."));
    EXPECT_TRUE(fontfiles::isFont("ttcf...."));
    EXPECT_FALSE(fontfiles::isFont("wOF2...."));
}

TEST(FontFiles, TakesOutOnlyTheirOwn)
{
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("fonts"));
    const QString own = put(folder + QStringLiteral("/Serif/a.ttf"), kFont);
    const QString other = put(dir.filePath(QStringLiteral("elsewhere/b.ttf")), kFont);
    put(folder + QStringLiteral("/notes.txt"), "keep");
    ASSERT_TRUE(QFile::link(dir.filePath(QStringLiteral("elsewhere")), folder + QStringLiteral("/out")));
    ASSERT_TRUE(QFile::link(other, folder + QStringLiteral("/link.ttf")));
    EXPECT_TRUE(fontfiles::isOwn(own, folder));
    EXPECT_TRUE(fontfiles::isOwn(folder + QStringLiteral("/link.ttf"), folder)) << "the link goes, not what it names";
    EXPECT_FALSE(fontfiles::isOwn(folder + QStringLiteral("/out/b.ttf"), folder)) << "through a link to another folder";
    EXPECT_FALSE(fontfiles::isOwn(other, folder));
    EXPECT_FALSE(fontfiles::isOwn(folder + QStringLiteral("/../elsewhere/b.ttf"), folder));
    EXPECT_FALSE(fontfiles::isOwn(folder + QStringLiteral("/notes.txt"), folder));
    EXPECT_FALSE(fontfiles::isOwn(folder, folder));
    EXPECT_NE(fontfiles::remove(other, folder), QString());
    EXPECT_TRUE(QFile::exists(other));
    // The links to folders are not walked: what they hold is not the person's list.
    EXPECT_EQ(fontfiles::filesIn(folder), (QStringList{folder + QStringLiteral("/Serif/a.ttf"), folder + QStringLiteral("/link.ttf")}));
}

// Displays > Colour profile: a display's profile is copied, a printer's or anything else is refused.
TEST(ColorProfiles, CopiesADisplaysProfileAndNothingElse)
{
    QTemporaryDir dir;
    const QString folder = dir.filePath(QStringLiteral("share/icc"));
    const auto profile = [](const char *kind) { return QByteArray(12, 'x') + kind + QByteArray(20, 'x') + "acsp" + QByteArray(200, 'x'); };
    QString error;
    const QString copy = colorprofiles::install(put(dir.filePath(QStringLiteral("Écran.icc")), profile("mntr")), folder, &error);
    EXPECT_EQ(copy, folder + QStringLiteral("/Écran.icc"));
    EXPECT_EQ(error, QString());
    EXPECT_EQ(read(copy), profile("mntr"));
    EXPECT_EQ(colorprofiles::install(copy, folder, &error), copy) << "the copy chosen again";
    for (const auto &[name, data] : {std::pair{"printer.icc", profile("prtr")}, {"text.icc", QByteArray("hello")}, {"profile.txt", profile("mntr")}}) {
        error.clear();
        EXPECT_EQ(colorprofiles::install(put(dir.filePath(QString::fromLatin1(name)), data), folder, &error), QString()) << name;
        EXPECT_NE(error, QString()) << name;
    }
    EXPECT_FALSE(colorprofiles::isProfilePath(QStringLiteral("/a\tb.icc")));
}
