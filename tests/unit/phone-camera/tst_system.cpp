// What grassfield-phone-camera reads of this computer (ADR-0119): its networks, its camera devices, its certificate, the code of qrencode; the
// colours of its page; and what it gives up before it listens.
#include "camera.h"
#include "certificate.h"
#include "code.h"
#include "network.h"
#include "sandbox.h"

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSslCertificateExtension>
#include <QTemporaryDir>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace grassfield::phonecamera;

namespace {

void put(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(text);
}

QByteArray source(const char *path)
{
    // This file's place in the repository, whatever directory the test runs from.
    QFile file(QFileInfo(QStringLiteral(__FILE__)).path() + QStringLiteral("/../../../") + QLatin1String(path));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

TEST(Network, OfAHomeOnly)
{
    for (const char *in : {"10.0.0.4", "172.16.0.1", "172.31.255.1", "192.168.1.20", "169.254.3.4"})
        EXPECT_TRUE(isHome(QHostAddress(QLatin1String(in)))) << in;
    for (const char *out : {"8.8.8.8", "172.32.0.1", "192.169.0.1", "100.64.0.1", "127.0.0.1", "0.0.0.0", "::1", "fe80::1", "fd00::1"})
        EXPECT_FALSE(isHome(QHostAddress(QLatin1String(out)))) << out;
}

TEST(Network, TheOneInUse)
{
    const QByteArray routes = "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"
                              "wlan0\t00000000\t0101A8C0\t0003\t0\t0\t600\t00000000\t0\t0\t0\n"
                              "eth0\t00000000\t0102A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\n"
                              "docker0\t000011AC\t00000000\t0001\t0\t0\t0\t0000FFFF\t0\t0\t0\n";
    EXPECT_EQ(defaultInterface(routes), "eth0");
    EXPECT_EQ(defaultInterface(""), "");
    EXPECT_EQ(defaultInterface("a b c\n"), "");
}

// A modem's card has an address that looks like a home's.
TEST(Network, NotTheMobileOne)
{
    QTemporaryDir sys;
    put(sys.filePath("wwan0/uevent"), "DEVTYPE=wwan\nINTERFACE=wwan0\nIFINDEX=5\n");
    put(sys.filePath("wlan0/uevent"), "DEVTYPE=wlan\nINTERFACE=wlan0\nIFINDEX=3\n");
    put(sys.filePath("eth0/uevent"), "INTERFACE=eth0\nIFINDEX=2\n");
    EXPECT_TRUE(isMobile(sys.filePath("wwan0")));
    EXPECT_FALSE(isMobile(sys.filePath("wlan0")));
    EXPECT_FALSE(isMobile(sys.filePath("eth0")));
    EXPECT_FALSE(isMobile(sys.filePath("none")));
}

TEST(Camera, TheDevicesOfTheModule)
{
    QTemporaryDir sys;
    const auto at = [&sys](const char *path) { return sys.filePath(QLatin1String(path)); };
    put(at("video0/name"), "Integrated Camera\n");
    EXPECT_TRUE(loopbacks(sys.path()).isEmpty());
    put(at("video1/name"), "OBS Virtual Camera\n");
    put(at("video1/max_openers"), "10\n");
    put(at("video2/name"), "Phone Camera\n");
    put(at("video2/max_openers"), "10\n");
    const QList<Loopback> found = loopbacks(sys.path());
    ASSERT_EQ(found.size(), 2);
    EXPECT_EQ(found.at(0).name, "Phone Camera");
    EXPECT_EQ(found.at(0).path, "/dev/video2");
    EXPECT_EQ(found.at(1).name, "OBS Virtual Camera");
    EXPECT_TRUE(loopbacks(sys.filePath("none")).isEmpty());
    // Not the module's device: never written to.
    EXPECT_EQ(openLoopback({{QStringLiteral("/dev/null"), QStringLiteral("Phone Camera")}}), nullptr);
}

TEST(Camera, WhatThePersonDoesOnce)
{
    EXPECT_EQ(setupCommand("linux-omarchy"), "sudo pacman -S --needed linux-omarchy-v4l2loopback && sudo modprobe v4l2loopback");
    EXPECT_EQ(setupCommand("linux-omarchy-eevdf"), "sudo pacman -S --needed linux-omarchy-eevdf-v4l2loopback && sudo modprobe v4l2loopback");
    EXPECT_EQ(setupCommand("linux-lts"), "sudo pacman -S --needed v4l2loopback-dkms linux-lts-headers && sudo modprobe v4l2loopback");
    // Nothing of a file reaches a command as it is.
    EXPECT_EQ(setupCommand("x; rm -rf ~"), setupCommand("linux"));
    EXPECT_EQ(setupCommand(""), setupCommand("linux"));
}

TEST(Certificate, MadeOnceAndKeptForThePerson)
{
    QTemporaryDir state;
    const QString folder = state.filePath("phone-camera");
    const auto one = identity(folder, {"192.168.1.20", "10.0.0.4"});
    ASSERT_TRUE(one);
    EXPECT_FALSE(one->key.isNull());
    EXPECT_EQ(one->key.algorithm(), QSsl::Ec);
    EXPECT_EQ(QFileInfo(folder).permissions() & QFileDevice::Permissions(0x0077), QFileDevice::Permissions());
    for (const char *file : {"certificate.pem", "key.pem"})
        EXPECT_EQ(QFileInfo(folder + '/' + QLatin1String(file)).permissions() & QFileDevice::Permissions(0x0077), QFileDevice::Permissions()) << file;
    EXPECT_EQ(one->certificate.subjectInfo(QSslCertificate::CommonName), QStringList({"Grassfield Phone Camera"}));
    const auto names = one->certificate.subjectAlternativeNames();
    EXPECT_TRUE(names.contains(QSsl::IpAddressEntry, QStringLiteral("192.168.1.20")));
    EXPECT_TRUE(names.contains(QSsl::IpAddressEntry, QStringLiteral("10.0.0.4")));
    EXPECT_LE(QDateTime::currentDateTimeUtc().daysTo(one->certificate.expiryDate()), 398);
    EXPECT_TRUE(QRegularExpression("^([0-9A-F]{2}:){3,}[0-9A-F]{2}$").match(shortFingerprint(one->certificate)).hasMatch());

    // The same one again, on another network too: the phone's warning came once.
    const auto two = identity(folder, {"172.16.0.9"});
    ASSERT_TRUE(two);
    EXPECT_EQ(two->certificate, one->certificate);
    // Spoiled: another one.
    put(folder + "/key.pem", "nothing");
    const auto three = identity(folder, {"192.168.1.20"});
    ASSERT_TRUE(three);
    EXPECT_NE(three->certificate, one->certificate);
    EXPECT_FALSE(identity("/proc/nothing", {"192.168.1.20"}));
}

TEST(Code, OfQrencode)
{
    QByteArray printed;
    for (int y = 0; y < 29; ++y) {
        for (int x = 0; x < 29; ++x)
            printed += (x + y) % 2 ? "##" : "  ";
        printed += '\n';
    }
    const QStringList rows = codeRows(printed);
    ASSERT_EQ(rows.size(), 29);
    EXPECT_TRUE(rows.first().startsWith("0101"));
    EXPECT_TRUE(codeRows("").isEmpty());
    EXPECT_TRUE(codeRows("Failed to encode\n").isEmpty());
    EXPECT_TRUE(codeRows(printed.chopped(1) + "x").isEmpty());
    EXPECT_TRUE(codeRows(printed + printed).isEmpty());
    printed[0] = '#';
    EXPECT_TRUE(codeRows(printed).isEmpty());
}

// The colours of the page are the tokens', by their names.
TEST(Page, TheColoursOfTheTokens)
{
    const QByteArray page = source("apps/phone-camera/page/index.html");
    const QJsonObject color = QJsonDocument::fromJson(source("ui/tokens/tokens.json")).object().value("color").toObject();
    ASSERT_FALSE(page.isEmpty());
    ASSERT_FALSE(color.isEmpty());
    const qsizetype light = page.indexOf(":root {"), dark = page.indexOf(":root {", light + 1);
    ASSERT_GT(dark, light);
    int compared = 0;
    static const QRegularExpression named("--([a-z-]+): (#[0-9A-F]{6});");
    auto all = named.globalMatch(QString::fromUtf8(page));
    while (all.hasNext()) {
        const auto one = all.next();
        QString role = one.captured(1);
        if (role == "edge")
            role = "window-text-secondary";
        for (qsizetype at = role.indexOf('-'); at >= 0; at = role.indexOf('-'))
            role.replace(at, 2, role.at(at + 1).toUpper());
        const QJsonObject token = color.value(QLatin1String(one.capturedStart() > dark ? "dark" : "light")).toObject().value(role).toObject();
        EXPECT_EQ(one.captured(2), token.value("value").toString()) << role.toStdString();
        ++compared;
    }
    EXPECT_EQ(compared, 18);
    // Nothing from anywhere else, nothing that the policy of its answers would refuse.
    for (const char *other : {"http:", "https:", " src=\"", "<link", "@import", "url(", "style=\"", "onclick", "eval(", "innerHTML"})
        EXPECT_FALSE(page.contains(other)) << other;
    EXPECT_EQ(page.count("nonce=\"NONCE\""), 2);
    EXPECT_EQ(page.count("NONCE"), 2);
}

// In a process of its own, which can give up what this one needs.
TEST(Sandbox, WhatIsLeft)
{
    QTemporaryDir home;
    const QString downloads = home.filePath("Downloads"), other = home.filePath("private");
    QDir().mkpath(downloads);
    put(other, "x");
    put(downloads + "/there", "x");
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(::bind(listener, reinterpret_cast<sockaddr *>(&at), sizeof at), 0);
    ASSERT_EQ(::listen(listener, 1), 0);
    socklen_t size = sizeof at;
    ::getsockname(listener, reinterpret_cast<sockaddr *>(&at), &size);

    const pid_t child = ::fork();
    if (child == 0) {
        const auto opens = [](const QString &path, int how) { return ::open(QFile::encodeName(path).constData(), how, 0600) >= 0; };
        if (!confine(downloads, {}))
            ::_exit(77);
        int wrong = 0;
        wrong |= !opens("/usr/lib/os-release", O_RDONLY) ? 1 : 0;
        wrong |= opens(other, O_RDONLY) || opens(home.filePath("new"), O_WRONLY | O_CREAT) ? 2 : 0;
        wrong |= opens(downloads + "/there", O_RDONLY) || ::unlink(QFile::encodeName(downloads + "/there").constData()) == 0 ? 4 : 0;
        wrong |= !opens(downloads + "/new", O_WRONLY | O_CREAT | O_EXCL) ? 8 : 0;
        const int out = ::socket(AF_INET, SOCK_STREAM, 0);
        wrong |= ::connect(out, reinterpret_cast<const sockaddr *>(&at), sizeof at) == 0 ? 16 : 0;
        if (::fork() == 0) {
            ::execl("/usr/bin/true", "true", nullptr);
            ::_exit(126);
        }
        int status = 0;
        ::wait(&status);
        wrong |= WEXITSTATUS(status) != 126 ? 32 : 0;
        ::_exit(wrong);
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    ::close(listener);
    ASSERT_TRUE(WIFEXITED(status));
    if (WEXITSTATUS(status) == 77)
        GTEST_SKIP() << "this kernel has no Landlock with the network";
    EXPECT_EQ(WEXITSTATUS(status), 0);
}
