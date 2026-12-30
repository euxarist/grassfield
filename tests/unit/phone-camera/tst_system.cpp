// What grassfield-phone-camera reads of this computer (ADR-0119): its networks, its camera devices, its certificate, the code of qrencode; the
// colours of its page; and what it gives up before it listens.
#include "camera.h"
#include "certificate.h"
#include "code.h"
#include "documents.h"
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
#include <QThreadPool>

#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/un.h>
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

TEST(Certificate, OneForEachAddress)
{
    QTemporaryDir state;
    const QString folder = state.filePath("phone-camera");
    const QHostAddress home(QStringLiteral("192.168.1.20")), work(QStringLiteral("10.0.0.4"));
    const auto one = identity(folder, home);
    ASSERT_TRUE(one);
    EXPECT_FALSE(one->key.isNull());
    EXPECT_EQ(one->key.algorithm(), QSsl::Ec);
    EXPECT_EQ(QFileInfo(folder).permissions() & QFileDevice::Permissions(0x0077), QFileDevice::Permissions());
    EXPECT_EQ(QFileInfo(folder + "/192.168.1.20.pem").permissions() & QFileDevice::Permissions(0x0077), QFileDevice::Permissions());
    EXPECT_LE(QDateTime::currentDateTimeUtc().daysTo(one->certificate.expiryDate()), 398);
    EXPECT_TRUE(QRegularExpression("^([0-9A-F]{2}:){3,}[0-9A-F]{2}$").match(shortFingerprint(one->certificate)).hasMatch());

    // The address that the phone speaks with, and no word of this computer or of its other networks.
    const auto two = identity(folder, work);
    ASSERT_TRUE(two);
    EXPECT_NE(two->certificate.publicKey(), one->certificate.publicKey());
    for (const auto &[own, address] : {std::pair(*one, home), std::pair(*two, work)}) {
        EXPECT_EQ(own.certificate.subjectInfo(QSslCertificate::CommonName), QStringList({address.toString()}));
        EXPECT_EQ(own.certificate.subjectInfoAttributes().size(), 1);
        EXPECT_EQ(own.certificate.subjectAlternativeNames().size(), 1);
        EXPECT_TRUE(own.certificate.subjectAlternativeNames().contains(QSsl::IpAddressEntry, address.toString()));
    }

    // The same one again on the same network: the phone's warning came once.
    const auto again = identity(folder, home);
    ASSERT_TRUE(again);
    EXPECT_EQ(again->certificate, one->certificate);
    // Spoiled, or with the key of another: a new one.
    for (const QByteArray &spoiled : {QByteArray("nothing"), one->certificate.toPem() + two->key.toPem()}) {
        put(folder + "/192.168.1.20.pem", spoiled);
        QFile::setPermissions(folder + "/192.168.1.20.pem", QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        const auto three = identity(folder, home);
        ASSERT_TRUE(three);
        EXPECT_NE(three->certificate, one->certificate);
        EXPECT_NE(three->certificate.publicKey(), two->certificate.publicKey());
    }
    EXPECT_FALSE(identity("/proc/nothing", home));

    for (int i = 0; i < 20; ++i)
        ASSERT_TRUE(identity(folder, QHostAddress(QStringLiteral("10.0.1.%1").arg(i))));
    EXPECT_EQ(QDir(folder).entryList(QDir::Files).size(), 12);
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

// In a process of its own, which can give up what this one needs. What it still reaches and should not, or no longer does and should, it names on
// its standard error.
TEST(Sandbox, WhatIsLeft)
{
    QTemporaryDir home;
    const QString downloads = home.filePath("Downloads"), other = home.filePath("private");
    QDir().mkpath(downloads);
    put(other, "x");
    put(downloads + "/there", "x");
    // Another program of the person: a port, a socket with a name, one without, and a process.
    const int port = ::socket(AF_INET, SOCK_STREAM, 0), datagrams = ::socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in at{}, to{};
    at.sin_family = to.sin_family = AF_INET;
    at.sin_addr.s_addr = to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(::bind(port, reinterpret_cast<sockaddr *>(&at), sizeof at), 0);
    ASSERT_EQ(::listen(port, 1), 0);
    ASSERT_EQ(::bind(datagrams, reinterpret_cast<sockaddr *>(&to), sizeof to), 0);
    socklen_t size = sizeof at;
    ::getsockname(port, reinterpret_cast<sockaddr *>(&at), &size);
    ::getsockname(datagrams, reinterpret_cast<sockaddr *>(&to), &size);
    const auto listens = [](const QByteArray &name) {
        sockaddr_un where{};
        where.sun_family = AF_UNIX;
        std::memcpy(where.sun_path, name.constData(), size_t(name.size()));
        const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
        EXPECT_EQ(::bind(fd, reinterpret_cast<sockaddr *>(&where), socklen_t(offsetof(sockaddr_un, sun_path) + size_t(name.size()))), 0);
        EXPECT_EQ(::listen(fd, 1), 0);
        return where;
    };
    const sockaddr_un named = listens(QFile::encodeName(home.filePath("bus"))), abstract = listens(QByteArray(1, '\0') + "grassfield-test-" + QByteArray::number(::getpid()));

    const pid_t child = ::fork();
    if (child == 0) {
        const auto path = [](const QString &p) { return QFile::encodeName(p); };
        const auto opens = [&path](const QString &p, int how) { return ::open(path(p).constData(), how, 0600) >= 0; };
        const auto connects = [](int family, const auto &where, size_t length = sizeof where) {
            return ::connect(::socket(family, SOCK_STREAM, 0), reinterpret_cast<const sockaddr *>(&where), socklen_t(length)) == 0;
        };
        const pid_t outside = ::getppid();
        // One that was there before: it may speak with nobody new.
        const int before = ::socket(AF_INET, SOCK_DGRAM, 0), stream = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (!confine(downloads, {}))
            ::_exit(77);
        int wrong = 0;
        const auto refused = [&wrong](const char *what, bool reached) { reached ? wrong += std::fprintf(stderr, "reached: %s\n", what) > 0 : 0; };
        const auto allowed = [&wrong](const char *what, bool reached) { reached ? 0 : wrong += std::fprintf(stderr, "refused: %s (%s)\n", what, std::strerror(errno)) > 0; };
        const QString there = downloads + "/there";
        refused("a file of the person", opens(other, O_RDONLY));
        refused("a new file elsewhere", opens(home.filePath("new"), O_WRONLY | O_CREAT | O_EXCL));
        refused("reading in Downloads", opens(there, O_RDONLY) || opens(downloads, O_RDONLY | O_DIRECTORY));
        refused("writing over a file", opens(there, O_WRONLY) || opens(there, O_WRONLY | O_CREAT) || opens(there, O_RDWR) || opens(there, O_WRONLY | O_APPEND));
        refused("emptying a file", opens(there, O_RDONLY | O_TRUNC) || opens(there, O_WRONLY | O_CREAT | O_TRUNC) || ::truncate(path(there).constData(), 0) == 0);
        refused("a file that can be run", ::open(path(downloads + "/run").constData(), O_WRONLY | O_CREAT | O_EXCL, 0700) >= 0);
        refused("the rights of a file", ::chmod(path(there).constData(), 0777) == 0 || ::utimensat(AT_FDCWD, path(other).constData(), nullptr, 0) == 0);
        refused("taking a file away", ::unlink(path(there).constData()) == 0 || ::rename(path(there).constData(), path(downloads + "/else").constData()) == 0);
        refused("a link", ::symlink("/etc/passwd", path(downloads + "/link").constData()) == 0);
        refused("news of a folder", ::inotify_init1(0) >= 0);
        refused("a TCP connection", connects(AF_INET, at));
        refused("a UDP datagram", ::sendto(before, "x", 1, 0, reinterpret_cast<const sockaddr *>(&to), sizeof to) == 1);
        refused("a socket by its name", connects(AF_UNIX, named) || ::connect(stream, reinterpret_cast<const sockaddr *>(&named), sizeof named) == 0);
        refused("an abstract socket", connects(AF_UNIX, abstract, offsetof(sockaddr_un, sun_path) + 1 + std::strlen(abstract.sun_path + 1)));
        refused("another process", ::kill(outside, 0) == 0 || ::syscall(SYS_tgkill, outside, outside, 0) == 0 || ::setpriority(PRIO_PROCESS, id_t(outside), 19) == 0);
        const rlimit little{0, 0};
        refused("the limits of another process", ::prlimit(outside, RLIMIT_CORE, &little, nullptr) == 0);
        refused("memory that can be written and runs", ::mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED);
        const pid_t another = ::fork();
        if (another == 0)
            ::_exit(0);
        refused("another process of its own", another > 0);
        refused("a program", ::execl("/usr/bin/true", "true", nullptr) == 0); // gone, with 0, if it runs
        allowed("the system's files", opens("/usr/lib/os-release", O_RDONLY));
        allowed("a new file in Downloads", opens(downloads + "/new", O_WRONLY | O_CREAT | O_EXCL));
        allowed("a document", writeNew(downloads, "Scan", ".pdf", "one") == "Scan.pdf");
        allowed("a thread", QThreadPool::globalInstance()->tryStart([] {}) && QThreadPool::globalInstance()->waitForDone(5000));
        ::_exit(wrong == 0 ? 42 : 1);
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    ASSERT_TRUE(WIFEXITED(status)) << WTERMSIG(status);
    if (WEXITSTATUS(status) == 77)
        GTEST_SKIP() << "this kernel has no Landlock with the network";
    EXPECT_EQ(WEXITSTATUS(status), 42);
    QFile one(downloads + "/Scan.pdf"), there(downloads + "/there");
    EXPECT_TRUE(one.open(QIODevice::ReadOnly) && one.readAll() == "one");
    EXPECT_TRUE(there.open(QIODevice::ReadOnly) && there.readAll() == "x");
}
