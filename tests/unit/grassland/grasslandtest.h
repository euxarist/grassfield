// The fixture of the tests of `grassland`: a folder made by tests/fixtures/grassland/make.sh, a home and a dev run mode, so that nothing
// of the system is read or written.
#pragma once

#include "system.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QProcess>
#include <QTemporaryDir>

#include <gtest/gtest.h>

class GrasslandTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        if (!QCoreApplication::instance()) {
            static int argc = 1;
            static char name[] = "grassland-unit-tests";
            static char *argv[] = {name, nullptr};
            static QCoreApplication app(argc, argv);
        }
        QLocale::setDefault(QLocale(QStringLiteral("en_US"))); // sizes and dates, whatever the language of who runs the tests
        ASSERT_TRUE(home.isValid());
        fixture = home.filePath(QStringLiteral("fixture"));
        ASSERT_EQ(QProcess::execute(QStringLiteral("/bin/sh"), {QStringLiteral(GRASSLAND_FIXTURES "/make.sh"), fixture}), 0);
        qputenv("GRASSFIELD_DEV", "1");
        qunsetenv("GRASSFIELD_SESSION");
        qputenv("GRASSFIELD_LANG", "en");
        qputenv("GRASSFIELD_STORE_OFFLINE", "1");
        qputenv("GRASSFIELD_STORE_FIXTURE", fixture.toUtf8());
        qputenv("GRASSFIELD_STORE_DATA", GRASSFIELD_ROOT "/packaging/store");
        for (const char *name : {"XDG_CACHE_HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_RUNTIME_DIR"})
            qputenv(name, home.filePath(QString::fromLatin1(name).toLower()).toUtf8());
        QDir().mkpath(home.filePath(QStringLiteral("xdg_runtime_dir")));
        qunsetenv("GRASSFIELD_CONFIG_HOME");
        qunsetenv("GRASSFIELD_STATE_HOME");
        settings("{\"version\":1}");
    }
    void settings(const QByteArray &json)
    {
        const QString folder = home.filePath(QStringLiteral("xdg_config_home/grassfield"));
        QDir().mkpath(folder);
        QFile f(folder + QStringLiteral("/grassfield.json"));
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write(json);
        f.close();
        grassfield::land::System::reset();
    }
    void flathub() { settings(R"({"version":1,"store":{"sources":{"flathub":true}},"dock":{"size":48}})"); }
    QTemporaryDir home;
    QString fixture;
};
