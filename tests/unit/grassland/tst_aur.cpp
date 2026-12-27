// The AUR and Omarchy's setups (docs/specs/grassland.md GL43 to GL45): off nothing is asked of it; on, each package is explained and only a
// person says yes; Omarchy's commands run under the pins Grassfield read, by the Store's script.
#include "commandtest.h"

#include "change.h"
#include "storeenv.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>

using namespace grassfield::land;

class Aur : public CommandTest
{
protected:
    void SetUp() override
    {
        CommandTest::SetUp();
        ASSERT_TRUE(QDir().mkpath(fixture + QStringLiteral("/aur/pkgbuild")) && QDir().mkpath(fixture + QStringLiteral("/omarchy/bin")));
        qputenv("GRASSFIELD_STORE_AUR_URL", "file://" + fixture.toUtf8() + "/aur");
        touch("aur/pkgbuild/some-editor-bin", "pkgname=some-editor-bin\npackage() {\n  install x\n}\n");
        packages({{QStringLiteral("some-editor-bin"), one(400, "alice", "alice")}});
        // Omarchy's commands, and what Grassfield read of them.
        QJsonObject files, commands;
        for (const char *name : {"omarchy-pkg-aur-add", "omarchy-pkg-missing", "omarchy-install-thing"}) {
            const QByteArray text = "#!/bin/bash\n# " + QByteArray(name) + '\n';
            const QString path = QStringLiteral("bin/") + QLatin1String(name);
            touch(("omarchy/" + path.toUtf8()).constData(), text);
            QFile::setPermissions(fixture + QStringLiteral("/omarchy/") + path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            files.insert(path, QString::fromLatin1(QCryptographicHash::hash(text, QCryptographicHash::Sha256).toHex()));
        }
        commands.insert(QStringLiteral("omarchy-pkg-aur-add"), QJsonArray{QStringLiteral("bin/omarchy-pkg-aur-add"), QStringLiteral("bin/omarchy-pkg-missing")});
        commands.insert(QStringLiteral("omarchy-install-thing"), QJsonArray{QStringLiteral("bin/omarchy-install-thing")});
        const QJsonObject release{{QStringLiteral("omarchy"), QStringLiteral("4.6.0-1")}, {QStringLiteral("commands"), commands}, {QStringLiteral("files"), files}};
        touch("omarchy-setups.json", QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("releases"), QJsonArray{release}}}).toJson());
    }
    void TearDown() override
    {
        qunsetenv("GRASSFIELD_STORE_AUR_URL");
        CommandTest::TearDown();
    }
    static QJsonObject one(int daysAgo, const char *maintainer, const char *submitter)
    {
        return {{QStringLiteral("Version"), QStringLiteral("2.0-1")}, {QStringLiteral("Description"), QStringLiteral("An editor")}, {QStringLiteral("URL"), QStringLiteral("https://example.org/")},
                {QStringLiteral("NumVotes"), 42}, {QStringLiteral("Maintainer"), maintainer ? QJsonValue(QLatin1String(maintainer)) : QJsonValue()}, {QStringLiteral("Submitter"), QLatin1String(submitter)},
                {QStringLiteral("FirstSubmitted"), 1600000000}, {QStringLiteral("LastModified"), QDateTime::currentSecsSinceEpoch() - daysAgo * 86400ll}};
    }
    void packages(const QList<std::pair<QString, QJsonObject>> &list)
    {
        QJsonArray results;
        for (auto [name, o] : list) {
            o.insert(QStringLiteral("Name"), name);
            o.insert(QStringLiteral("PackageBase"), name);
            results.append(o);
        }
        touch("aur/info.json", QJsonDocument(QJsonObject{{QStringLiteral("version"), 5}, {QStringLiteral("type"), QStringLiteral("multiinfo")}, {QStringLiteral("resultcount"), results.size()}, {QStringLiteral("results"), results}}).toJson());
        QDir(grassfield::store::env::cacheDir() + QStringLiteral("/aur")).removeRecursively(); // an hour's answers
    }
    void aurOn()
    {
        EXPECT_EQ(System::get().setSource(QStringLiteral("aur"), true), QString());
        EXPECT_EQ(System::get().setSource(QStringLiteral("flathub"), false), QString()); // decided: not offered at the first install
    }
};

TEST_F(Aur, OffItIsNotAsked)
{
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/aur/info.json")));
    EXPECT_EQ(go("install some-editor-bin"), exits::Failed);
    EXPECT_EQ(go("install --from-repo=aur some-editor-bin"), exits::Failed);
    EXPECT_TRUE((said + wrong).contains(QStringLiteral("grassland repo enable aur"))) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, TurningItOnIsAPersonsYes)
{
    EXPECT_EQ(go("repo enable aur -y"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("Anyone may publish"))) << qPrintable(said);
    EXPECT_FALSE(System::get().aurOn());
    aurOn();
    EXPECT_EQ(go("repo enable aur"), exits::Done);
    EXPECT_EQ(go("repo disable aur"), exits::Done) << qPrintable(wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("some-aur-tool"))) << qPrintable(said); // stays, and is no longer updated
    EXPECT_FALSE(System::get().aurOn());
}

TEST_F(Aur, ExplainedAndNeverAnsweredByY)
{
    aurOn();
    EXPECT_EQ(go("install -y some-editor-bin"), exits::Failed);
    for (const char *fact : {"alice, who created it", "42", "2.0-1", "nobody checks it for you", "some-editor-bin"})
        EXPECT_TRUE(said.contains(QLatin1String(fact))) << fact << qPrintable(said);
    EXPECT_FALSE(said.contains(QStringLiteral("! "))) << qPrintable(said); // nothing to be careful about
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland install --from-repo=aur some-editor-bin"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, WhatToBeCarefulAbout)
{
    aurOn();
    packages({{QStringLiteral("some-editor-bin"), one(400, nullptr, "alice")}});
    go("install some-editor-bin");
    EXPECT_TRUE(said.contains(QStringLiteral("Nobody maintains some-editor-bin"))) << qPrintable(said + wrong);
    packages({{QStringLiteral("some-editor-bin"), one(2, "mallory", "alice")}});
    go("install some-editor-bin");
    EXPECT_TRUE(said.contains(QStringLiteral("alice created it, mallory maintains it now"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("little time to look at it"))) << qPrintable(said);
}

TEST_F(Aur, WhatItNeedsFromTheAurIsExplainedToo)
{
    aurOn();
    QJsonObject app = one(400, "alice", "alice");
    app.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("some-lib"), QStringLiteral("pcre2"), QStringLiteral("openssl")});
    packages({{QStringLiteral("some-editor-bin"), app}, {QStringLiteral("some-lib"), one(3, "bob", "bob")}});
    go("install some-editor-bin");
    EXPECT_TRUE(said.contains(QStringLiteral("some-editor-bin, some-lib"))) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("some-lib changed on"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("openssl"))) << qPrintable(said); // from the repositories
}

TEST_F(Aur, BuiltByTheStoresScriptUnderItsPins)
{
    aurOn();
    EXPECT_EQ(answer("install some-editor-bin", "y\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("  package() {\n    install x\n"))) << qPrintable(said); // the script, read first
    EXPECT_EQ(asked, QStringLiteral("sudo -k\nstore-run aur omarchy-pkg-aur-add some-editor-bin")); // no password given before is left to the recipe
    QFile pins(fixture + QStringLiteral("/pins.txt"));
    ASSERT_TRUE(pins.open(QIODevice::ReadOnly));
    const QByteArray text = pins.readAll();
    EXPECT_TRUE(text.contains("  bin/omarchy-pkg-aur-add\n") && text.contains("  bin/omarchy-pkg-missing\n")) << text.constData();
    EXPECT_TRUE(QDir(fixture + QStringLiteral("/run/store")).entryList(QDir::Files).isEmpty()); // nothing left behind
    EXPECT_EQ(go("install some-editor-bin"), exits::Done);
    EXPECT_TRUE(said.contains(QStringLiteral("already installed")));
}

TEST_F(Aur, NoIsNo)
{
    aurOn();
    EXPECT_EQ(answer("install some-editor-bin", "n\n\n"), exits::Failed); // Return is No
    EXPECT_EQ(asked, QString());
    touch("omarchy-fails");
    EXPECT_EQ(answer("install some-editor-bin", "n\ny\n"), exits::Failed);
    EXPECT_FALSE(said.contains(QStringLiteral("Installed:")));
}

TEST_F(Aur, NothingSaysNothingChangedOnceSomethingDid)
{
    aurOn();
    // The repositories' package is there when the person says no to the AUR's.
    EXPECT_EQ(answer("install openssl some-editor-bin", "y\nn\nn\n"), exits::Failed) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("install openssl"));
    EXPECT_TRUE(said.contains(QStringLiteral("What was done before that stays."))) << qPrintable(said);
    EXPECT_FALSE((said + wrong).contains(QStringLiteral("othing was changed"))) << qPrintable(said + wrong);
}

TEST_F(Aur, UpdateThenInstallKeepsAllThatWasAsked)
{
    aurOn();
    touch("updates.json", R"({"state":"available","otherPackages":[{"name":"ripgrep","installed":"15.1.0-1","available":"16.0.0-1"}]})");
    touch("run-end.txt", "\"result\":\"done\",\"restart\":\"\"");
    const QString file = QStringLiteral("/openssl-3.6.0-1-any.pkg.tar.zst");
    ASSERT_TRUE(QDir().mkpath(fixture + QStringLiteral("/mirror-later")));
    ASSERT_TRUE(QFile::rename(fixture + QStringLiteral("/mirror") + file, fixture + QStringLiteral("/mirror-later") + file));
    // The update, then the package and what comes from the AUR, which asks for itself.
    EXPECT_EQ(answer("install openssl some-editor-bin", "y\nn\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("the update, then openssl, some-editor-bin."))) << qPrintable(said);
    EXPECT_EQ(asked, QStringLiteral("grassfield-update-run\ninstall openssl\nsudo -k\nstore-run aur omarchy-pkg-aur-add some-editor-bin"));
}

TEST_F(Aur, ACommandOfOmarchysThatChangedIsNotRun)
{
    aurOn();
    touch("omarchy/bin/omarchy-pkg-aur-add", "#!/bin/bash\necho something else\n");
    EXPECT_EQ(answer("install some-editor-bin", "n\ny\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("changed since Grassfield read it"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, NamesTheAurMayNotTake)
{
    aurOn();
    for (const char *name : {"grassfield-extra", "omarchy-extra", "systemd-extra"}) {
        packages({{QString::fromLatin1(name), one(400, "mallory", "mallory")}});
        EXPECT_EQ(answer(QByteArray("install ") + name, "n\ny\n"), exits::Failed) << name;
        EXPECT_EQ(asked, QString()) << name << qPrintable(said + wrong);
    }
    EXPECT_EQ(go("install --from-repo=aur not-on-the-aur"), exits::Failed);
}

TEST_F(Aur, UpdatedTogetherAfterAPersonsYes)
{
    aurOn();
    packages({{QStringLiteral("some-aur-tool"), one(1, "mallory", "alice")}});
    EXPECT_EQ(go("upgrade -y some-aur-tool"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("changed hands"))) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QStringLiteral("sudo -k\nomarchy-update-aur-pkgs"));
}

TEST_F(Aur, AnOmarchySetup)
{
    grassfield::store::CatalogApp app;
    app.id = QStringLiteral("org.example.Thing");
    app.name.en = QStringLiteral("Thing");
    app.source.kind = grassfield::store::CatalogSource::Kind::OmarchySetup;
    app.source.install = QStringLiteral("omarchy-install-thing");
    app.source.packages = {QStringLiteral("gimp")};
    app.source.changes.en = QStringLiteral("Installs Thing and its drivers.");
    touch("setup-packages.txt", "gimp");
    Invocation in = parseArguments({QStringLiteral("install"), QStringLiteral("--from-repo=setup"), QStringLiteral("thing")});
    Terminal::get().setup(QStringLiteral("never"), false);
    ::testing::internal::CaptureStdout();
    EXPECT_EQ(installSetup(in, app), exits::Failed); // nobody to say yes
    in.yes = true;
    EXPECT_EQ(installSetup(in, app), exits::Done);
    fflush(stdout);
    const std::string text = ::testing::internal::GetCapturedStdout();
    EXPECT_NE(text.find("Installs Thing and its drivers."), std::string::npos) << text;
    EXPECT_NE(text.find("Installed: Thing"), std::string::npos) << text;
    // A setup Grassfield has not read is not run, whatever the catalogue says.
    app.source.install = QStringLiteral("omarchy-install-other");
    EXPECT_EQ(installSetup(in, app), exits::Failed);
}
