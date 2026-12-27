// The AUR and Omarchy's setups (docs/specs/grassland.md GL43 to GL45): off nothing is asked of it; on, each package is explained and only a
// person says yes; Omarchy's commands run under the pins Grassfield read, by the Store's script.
#include "commandtest.h"

#include "change.h"
#include "storeenv.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

using namespace grassfield::land;

class Aur : public CommandTest
{
protected:
    void SetUp() override
    {
        CommandTest::SetUp();
        ASSERT_TRUE(QDir().mkpath(fixture + QStringLiteral("/aur/pkgbuild")) && QDir().mkpath(fixture + QStringLiteral("/omarchy/bin")));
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
    static QJsonObject one(int daysAgo, const char *maintainer, const char *submitter)
    {
        return {{QStringLiteral("Version"), QStringLiteral("2.0-1")}, {QStringLiteral("Description"), QStringLiteral("An editor")}, {QStringLiteral("URL"), QStringLiteral("https://example.org/")},
                {QStringLiteral("NumVotes"), 42}, {QStringLiteral("Maintainer"), maintainer ? QJsonValue(QLatin1String(maintainer)) : QJsonValue()}, {QStringLiteral("Submitter"), QLatin1String(submitter)},
                {QStringLiteral("FirstSubmitted"), 1600000000}, {QStringLiteral("LastModified"), QDateTime::currentSecsSinceEpoch() - daysAgo * 86400ll}};
    }
    static QJsonObject at(const char *version)
    {
        QJsonObject o = one(400, "alice", "alice");
        o.insert(QStringLiteral("Version"), QLatin1String(version));
        return o;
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
    // They stay, all of them, and it says what still updates them.
    EXPECT_TRUE(said.contains(QStringLiteral("(3): grassfield-desktop, kio-extras, some-aur-tool"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("Omarchy’s own update still takes their new versions"))) << qPrintable(said);
    EXPECT_FALSE(System::get().aurOn());
}

TEST_F(Aur, ExplainedAndNeverAnsweredByY)
{
    aurOn();
    EXPECT_EQ(go("install -y some-editor-bin"), exits::Failed);
    for (const char *fact : {"alice, who created it", "42", "2.0-1", "nobody checks it for you", "install script runs as root", "PKGBUILD alone", "some-editor-bin"})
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
    // No password given before is left to the recipe, nor the one it asked for to what comes next.
    EXPECT_EQ(asked, QStringLiteral("sudo -k\nstore-run aur omarchy-pkg-aur-add some-editor-bin\nsudo -k"));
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
    EXPECT_EQ(asked, QStringLiteral("grassfield-update-run\ninstall openssl\nsudo -k\nstore-run aur omarchy-pkg-aur-add some-editor-bin\nsudo -k"));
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
    for (const char *name : {"grassfield-extra", "omarchy-extra", "systemd-extra", "cmake"}) { // cmake: what Grassfield uses as an option comes from Arch
        packages({{QString::fromLatin1(name), one(400, "mallory", "mallory")}});
        EXPECT_EQ(answer(QByteArray("install ") + name, "n\ny\n"), exits::Failed) << name;
        EXPECT_EQ(asked, QString()) << name << qPrintable(said + wrong);
        EXPECT_TRUE(wrong.contains(QStringLiteral("part of"))) << name << qPrintable(wrong);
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
    EXPECT_EQ(asked, QStringLiteral("sudo -k\nomarchy-update-aur-pkgs\nsudo -k"));
}

TEST_F(Aur, EveryPackageThatWillBeBuiltIsShown)
{
    aurOn();
    // One that is refused for removal or for an installation is updated by Omarchy's command like the others.
    append("local.txt", "\nName            : linux-tuned\nVersion         : 6.1-1\nInstall Reason  : Explicitly installed\n");
    packages({{QStringLiteral("some-aur-tool"), one(400, "alice", "alice")}, {QStringLiteral("kio-extras"), at("99-1")}, {QStringLiteral("linux-tuned"), at("6.2-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\nn\n"), exits::Failed);
    for (const char *name : {"(3)", "kio-extras", "linux-tuned", "some-aur-tool"})
        EXPECT_TRUE(said.contains(QLatin1String(name))) << name << qPrintable(said + wrong);
    packages({{QStringLiteral("linux-tuned"), at("6.2-1")}});
    EXPECT_EQ(go("upgrade linux-tuned"), exits::Failed);
    EXPECT_FALSE(said.contains(QStringLiteral("Already up to date"))) << qPrintable(said);
    EXPECT_EQ(go("check-upgrade"), exits::Updates);
    EXPECT_TRUE(said.contains(QStringLiteral("linux-tuned"))) << qPrintable(said);
}

TEST_F(Aur, ANameOfGrassfieldsOrOmarchysIsNeverUpdatedFromThere)
{
    aurOn();
    append("local.txt", "\nName            : omarchy-thing\nVersion         : 1-1\nInstall Reason  : Explicitly installed\n");
    for (const auto &[name, version] : {std::pair{"grassfield-desktop", "99-1"}, std::pair{"omarchy-thing", "99-1"}, std::pair{"grassfield-desktop", "99@1-1"}}) {
        packages({{QStringLiteral("some-aur-tool"), one(400, "alice", "alice")}, {QString::fromLatin1(name), at(version)}});
        EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed) << name;
        EXPECT_TRUE(wrong.simplified().contains(QStringLiteral("somebody took the name"))) << name << qPrintable(wrong);
        EXPECT_EQ(asked, QString()) << name;
        // Nor by Omarchy's update, which asks the AUR itself, whether it is on here or not.
        QFile::remove(fixture + QStringLiteral("/bin/grassfield-update-run"));
        touch("updates.json", R"({"state":"available","otherPackages":[{"name":"ripgrep","installed":"15.1.0-1","available":"16.0.0-1"}]})");
        EXPECT_EQ(System::get().setSource(QStringLiteral("aur"), false), QString());
        EXPECT_EQ(answer("upgrade", "y\ny\n"), exits::Failed) << name;
        EXPECT_TRUE(wrong.simplified().contains(QStringLiteral("somebody took the name"))) << name << qPrintable(wrong);
        EXPECT_EQ(asked, QString()) << name;
        aurOn();
    }
}

TEST_F(Aur, WhatAnUpdateNeedsIsShownToo)
{
    aurOn();
    QJsonObject tool = one(400, "alice", "alice");
    tool.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("some-lib>=2"), QStringLiteral("pcre2"), QStringLiteral("openssl")});
    touch("aur/pkgbuild/some-aur-tool", "pkgname=some-aur-tool\n");
    touch("aur/pkgbuild/some-lib", "pkgname=some-lib\n");
    packages({{QStringLiteral("some-aur-tool"), tool}, {QStringLiteral("some-lib"), one(3, "bob", "bob")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "y\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("Built with them    some-lib"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("some-lib changed on")) && said.contains(QStringLiteral("PKGBUILD · some-lib"))) << qPrintable(said);
    EXPECT_TRUE(said.contains(QStringLiteral("openssl (to download"))) << qPrintable(said); // from the repositories
    EXPECT_FALSE(said.contains(QStringLiteral("may bring more"))) << qPrintable(said);
    // What cannot be read whole is said; what may not come from there is refused.
    tool.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("not-anywhere")});
    packages({{QStringLiteral("some-aur-tool"), tool}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\nn\n"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("may bring more"))) << qPrintable(said + wrong);
    tool.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("grassfield-extra")});
    packages({{QStringLiteral("some-aur-tool"), tool}, {QStringLiteral("grassfield-extra"), one(400, "mallory", "mallory")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassfield-extra is part of Grassfield"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, AVersionThatIsNotReadIsShown)
{
    aurOn();
    append("local.txt", "\nName            : omarchy-thing\nVersion         : 1-1\nInstall Reason  : Explicitly installed\n");
    const QByteArray longest(65, '9');
    for (const char *version : {"3.0@1-1", longest.constData()}) {
        packages({{QStringLiteral("some-aur-tool"), at(version)}});
        EXPECT_EQ(answer("upgrade some-aur-tool", "n\nn\n"), exits::Failed) << version;
        EXPECT_TRUE(said.contains(QStringLiteral("some-aur-tool")) && said.simplified().contains(QStringLiteral("some-aur-tool: what the AUR says of it cannot be read here"))) << qPrintable(said + wrong);
        EXPECT_FALSE(said.contains(QLatin1String(version))) << version;
        EXPECT_EQ(go("check-upgrade"), exits::Updates) << version;
        EXPECT_TRUE(QRegularExpression(QStringLiteral("some-aur-tool +\\S+ +\\? ")).match(said).hasMatch()) << qPrintable(said);
        // A name that is not somebody's to take is refused all the same, updated or brought by another.
        for (const char *name : {"grassfield-desktop", "omarchy-thing"}) {
            packages({{QString::fromLatin1(name), at(version)}});
            EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Done) << name; // it has no update
            EXPECT_EQ(answer("upgrade grassfield-desktop omarchy-thing", "n\ny\n"), exits::Failed) << name;
            EXPECT_TRUE(wrong.simplified().contains(QStringLiteral("somebody took the name"))) << name << qPrintable(said + wrong);
        }
        QJsonObject tool = at("3.0-1");
        tool.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("grassfield-extra")});
        packages({{QStringLiteral("some-aur-tool"), tool}, {QStringLiteral("grassfield-extra"), at(version)}});
        EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed);
        EXPECT_TRUE(wrong.contains(QStringLiteral("grassfield-extra is part of Grassfield"))) << qPrintable(said + wrong);
        EXPECT_EQ(asked, QString());
    }
    // One that is not read hides nothing of the others, and the same version, or an older one, is no update.
    QJsonObject tuned = at("6.2-1");
    tuned.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("some-lib")});
    append("local.txt", "\nName            : linux-tuned\nVersion         : 6.1-1\nInstall Reason  : Explicitly installed\n");
    packages({{QStringLiteral("some-aur-tool"), at("3.0@1-1")}, {QStringLiteral("linux-tuned"), tuned}, {QStringLiteral("some-lib"), at("1-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\nn\n"), exits::Failed);
    EXPECT_TRUE(said.contains(QStringLiteral("Built with them    some-lib"))) << qPrintable(said);
    packages({{QStringLiteral("some-aur-tool"), at("0@1-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Done) << qPrintable(said + wrong);
    EXPECT_TRUE(said.contains(QStringLiteral("Already up to date"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, NeverWhileAnUpdateOfTheSystemIsUnfinished)
{
    aurOn();
    packages({{QStringLiteral("some-aur-tool"), at("2.0-1")}});
    touch("outdated.txt", "glibc 2.42-1 -> 2.43-1\n");
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassland upgrade"))) << qPrintable(wrong);
    EXPECT_FALSE(said.contains(QStringLiteral("Build and update them?"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
    // Another terminal renews the lists while the question waits.
    QFile::remove(fixture + QStringLiteral("/outdated.txt"));
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n", {}, [&] { touch("outdated.txt", "glibc 2.42-1 -> 2.43-1\n"); }), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("no longer what was shown"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
    QFile::remove(fixture + QStringLiteral("/outdated.txt"));
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Done) << qPrintable(said + wrong);
}

TEST_F(Aur, WhatWasShownIsWhatIsBuilt)
{
    aurOn();
    packages({{QStringLiteral("some-aur-tool"), at("2.0-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n", {}, [&] { packages({{QStringLiteral("some-aur-tool"), at("2.1-1")}}); }), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("no longer what was shown"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
    // One more came from outside the repositories meanwhile: Omarchy's command would take it too.
    packages({{QStringLiteral("some-aur-tool"), at("2.0-1")}, {QStringLiteral("linux-tuned"), at("6.2-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n", {}, [&] { append("local.txt", "\nName            : linux-tuned\nVersion         : 6.1-1\nInstall Reason  : Explicitly installed\n"); }), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("no longer what was shown"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
    packages({{QStringLiteral("some-editor-bin"), at("2.0-1")}});
    EXPECT_EQ(answer("install some-editor-bin", "n\ny\n", {}, [&] { packages({{QStringLiteral("some-editor-bin"), at("2.1-1")}}); }), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("no longer what was shown"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, WhenItDoesNotAnswer)
{
    aurOn();
    ASSERT_TRUE(QFile::remove(fixture + QStringLiteral("/aur/info.json")));
    EXPECT_EQ(go("upgrade some-aur-tool"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("The AUR did not answer"))) << qPrintable(wrong);
    EXPECT_FALSE(said.contains(QStringLiteral("Already up to date"))) << qPrintable(said);
    QFile::remove(fixture + QStringLiteral("/updates.json"));
    EXPECT_EQ(go("check-upgrade"), exits::Failed);
    EXPECT_FALSE(said.contains(QStringLiteral("Everything is up to date"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, WhenItStopsAnswering)
{
    // The versions were read, but not who maintains the packages: nothing is asked without it.
    aurOn();
    QJsonObject tool = at("2.0-1");
    tool.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("openssl")});
    packages({{QStringLiteral("some-aur-tool"), tool}});
    touch("aur-silent-after", "openssl");
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("The AUR did not answer"))) << qPrintable(said + wrong);
    EXPECT_FALSE(said.contains(QStringLiteral("Build and update them?"))) << qPrintable(said);
    QJsonObject editor = at("2.0-1"), lib = at("1-1");
    editor.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("some-lib")});
    lib.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("openssl")});
    packages({{QStringLiteral("some-editor-bin"), editor}, {QStringLiteral("some-lib"), lib}});
    EXPECT_EQ(answer("install some-editor-bin", "n\ny\n"), exits::Failed);
    EXPECT_TRUE(wrong.contains(QStringLiteral("The AUR did not answer"))) << qPrintable(said + wrong);
    EXPECT_FALSE(said.contains(QStringLiteral("Build and install it?"))) << qPrintable(said);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, AnUnreadNeedHidesNoOther)
{
    aurOn();
    const auto needs = [this](const QStringList &depends) {
        QJsonObject tool = at("3.0-1");
        tool.insert(QStringLiteral("Depends"), QJsonArray::fromStringList(depends));
        return tool;
    };
    // Beside it, in either order.
    for (const QStringList &depends : {QStringList{QStringLiteral("grassfield-extra"), QStringLiteral("some-lib")}, QStringList{QStringLiteral("some-lib"), QStringLiteral("grassfield-extra")}}) {
        packages({{QStringLiteral("some-aur-tool"), needs(depends)}, {QStringLiteral("some-lib"), at("1@2-1")}, {QStringLiteral("grassfield-extra"), at("1-1")}});
        EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed) << qPrintable(depends.join(QLatin1Char(' ')) + said + wrong);
        EXPECT_TRUE(wrong.contains(QStringLiteral("grassfield-extra is part of Grassfield"))) << qPrintable(said + wrong);
        EXPECT_EQ(asked, QString());
        asked.clear();
    }
    // What another need brings.
    QJsonObject other = at("1-1");
    other.insert(QStringLiteral("Depends"), QJsonArray{QStringLiteral("grassfield-extra")});
    packages({{QStringLiteral("some-aur-tool"), needs({QStringLiteral("some-lib"), QStringLiteral("other-lib")})}, {QStringLiteral("some-lib"), at("1@2-1")}, {QStringLiteral("other-lib"), other}, {QStringLiteral("grassfield-extra"), at("1-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n"), exits::Failed) << qPrintable(said + wrong);
    EXPECT_TRUE(wrong.contains(QStringLiteral("grassfield-extra is part of Grassfield"))) << qPrintable(said + wrong);
    EXPECT_EQ(asked, QString());
}

TEST_F(Aur, AnUnreadVersionThatMovesIsAnotherOne)
{
    aurOn();
    packages({{QStringLiteral("some-aur-tool"), at("3.0@1-1")}});
    EXPECT_EQ(answer("upgrade some-aur-tool", "n\ny\n", {}, [&] { packages({{QStringLiteral("some-aur-tool"), at("9.9@1-1")}}); }), exits::Failed) << qPrintable(said + wrong);
    EXPECT_TRUE(wrong.contains(QStringLiteral("no longer what was shown"))) << qPrintable(wrong);
    EXPECT_EQ(asked, QString());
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
