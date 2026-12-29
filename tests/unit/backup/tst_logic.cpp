// The rules of grassfield-backup (apps/backup/src/logic.h, ADR-0104, docs/specs/backup.md): the key, the destinations, restic's words and
// lists, a file's versions, the names of what is put back. The program against the real restic: tests/integration/backup.sh.
#include "logic.h"

#include <QJsonDocument>
#include <gtest/gtest.h>

using namespace grassfield::backup;

namespace {

QString hex(char c)
{
    return QString(64, QLatin1Char(c));
}

QByteArray snapshot(char id, const char *time, const char *host = "one", const char *root = "/home/a", const char *tag = "grassfield", const char *owner = "",
                    const QByteArray &original = {})
{
    return "{\"id\":\"" + hex(id).toLatin1() + "\",\"time\":\"" + time + "\",\"hostname\":\"" + host + "\",\"paths\":[\"" + root + "\"],\"tags\":[\"" + tag + '\"' + (*owner ? QByteArray(",\"grassfield-") + owner + '\"' : QByteArray()) + ']'
        + (original.isEmpty() ? QByteArray() : ",\"original\":\"" + original + '\"') + '}';
}

Destination server(const char *kind)
{
    Destination d;
    d.kind = QLatin1String(kind);
    d.endpoint = QStringLiteral("s3.example.org");
    d.bucket = QStringLiteral("my-files");
    d.host = QStringLiteral("nas.local");
    d.user = QStringLiteral("ada");
    return d;
}

} // namespace

TEST(Key, FormAndReading)
{
    EXPECT_EQ(makeKey(QByteArray(29, 'a')), QString());
    const QString key = makeKey(QByteArray::fromHex("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d"));
    EXPECT_EQ(key, QStringLiteral("01234-56789-ABCDE-FGHJK-MNPQR-STVWX"));
    EXPECT_EQ(makeKey(QByteArray(30, char(0xff))), QStringLiteral("ZZZZZ-ZZZZZ-ZZZZZ-ZZZZZ-ZZZZZ-ZZZZZ"));
    EXPECT_EQ(normalizeKey(QStringLiteral(" o1234 56789 abcde fghjk mnpqr stvwx\n")), key);
    EXPECT_EQ(normalizeKey(QStringLiteral("oI234-56789-abcde-fghjk-mnpqr-stvwx")), key);
    EXPECT_EQ(normalizeKey(QStringLiteral("0123456789ABCDEFGHJKMNPQRSTVW")), QString());    // one short
    EXPECT_EQ(normalizeKey(QStringLiteral("0123456789ABCDEFGHJKMNPQRSTVWXY")), QString()); // one more
    EXPECT_EQ(normalizeKey(QStringLiteral("01234-56789-ABCDE-FGHJK-MNPQR-STVWU")), QString()); // U is not in the alphabet
    EXPECT_EQ(normalizeKey(QString()), QString());
}

TEST(Key, InASheet)
{
    const QString key = QStringLiteral("01234-56789-ABCDE-FGHJK-MNPQR-STVWX");
    EXPECT_EQ(keysInSheet(QStringLiteral("Recovery key:\n\n    %1\n\nIt opens…").arg(key)), QStringList{key});
    EXPECT_EQ(keysInSheet(QStringLiteral("----------------------------\nno key here")), QStringList());
    EXPECT_EQ(keysInSheet(key + QStringLiteral("-01234")), QStringList());
    // One of ours has them all, the password of another program's backups too, and nothing else of it is one.
    const QString line = QString(72, QLatin1Char('-')), other = QStringLiteral("ZZZZZ-ZZZZZ-ZZZZZ-ZZZZZ-ZZZZZ-ZZZZZ");
    const QString sheet = QStringLiteral("Grassfield — Recovery sheet\n%1\nSaved\n\nRecovery key:\n\n    my own words 1\n\nIt opens:\n  • Old — /mnt/old\n\n"
                                         "Recovery key:\n\n    %2\n\nIt opens:\n  • New — /mnt/new\n\n%1\nTo get them back:\n\n    restic -r '/mnt/old' restore latest\n").arg(line, key);
    EXPECT_EQ(keysInSheet(sheet), (QStringList{QStringLiteral("my own words 1"), key}));
    EXPECT_EQ(keysInSheet(QString(sheet).replace(QLatin1Char('\n'), QLatin1String("\r\n"))), (QStringList{QStringLiteral("my own words 1"), key})) << "edited on another system";
    EXPECT_EQ(placesInSheet(sheet), (QStringList{QStringLiteral("• Old — /mnt/old"), QStringLiteral("• New — /mnt/new")}));
    EXPECT_EQ(placesInSheet(QString(sheet).replace(QLatin1Char('\n'), QLatin1String("\r\n"))), placesInSheet(sheet));
    EXPECT_EQ(placesInSheet(QString(sheet).replace(QStringLiteral("/mnt/new\n\n"), QStringLiteral("/mnt/new\n\nYou also need:\n  • NAS — Paris: an SSH key\n\n"))), placesInSheet(sheet)) << "a name, not a place";
    EXPECT_EQ(placesInSheet(QStringLiteral("A list\n  • Bread — two\n")), QStringList()) << "not a sheet";
    EXPECT_EQ(keysInSheet(sheet + other), (QStringList{QStringLiteral("my own words 1"), key, other}));
    EXPECT_EQ(keysInSheet(QStringLiteral("A report\n%1\n    some words\n%1\n").arg(line)), QStringList()) << "not every text with two lines of dashes";
}

TEST(Key, OfOurs)
{
    EXPECT_TRUE(isOwnKey(QStringLiteral("01234-56789-ABCDE-FGHJK-MNPQR-STVWX")));
    for (const QString &other : {QString(), QStringLiteral("1234"), QStringLiteral("my own words 1"), QStringLiteral("01234 56789 abcde fghjk mnpqr stvwx")})
        EXPECT_FALSE(isOwnKey(other)) << other.toStdString();
}

TEST(Destinations, Servers)
{
    Destination s3 = server("s3");
    EXPECT_EQ(checkServer(s3), QString());
    EXPECT_EQ(s3.location(), QStringLiteral("s3:https://s3.example.org/my-files/grassfield-backups"));
    EXPECT_FALSE(isPlain(s3));
    s3.endpoint = QStringLiteral("HTTP://nas:9000/");
    EXPECT_EQ(checkServer(s3), QString());
    EXPECT_TRUE(isPlain(s3)); // asked for only
    EXPECT_EQ(s3.location(), QStringLiteral("s3:http://nas:9000/my-files/grassfield-backups"));
    for (const char *wrong : {"", "file:///etc", "https://a:b@host", "https://host/path", "https://host?x=1", "-x"}) {
        s3.endpoint = QLatin1String(wrong);
        EXPECT_EQ(checkServer(s3), QStringLiteral("address")) << wrong;
    }
    s3 = server("s3");
    s3.bucket = QStringLiteral("My/Files");
    EXPECT_EQ(checkServer(s3), QStringLiteral("bucket"));

    Destination sftp = server("sftp");
    EXPECT_EQ(checkServer(sftp), QString());
    EXPECT_EQ(sftp.location(), QStringLiteral("sftp://ada@nas.local/grassfield-backups"));
    EXPECT_EQ(sftp.address(), QStringLiteral("ada@nas.local:grassfield-backups"));
    sftp.port = 2222;
    sftp.folder = QStringLiteral("/srv/backups/");
    EXPECT_EQ(checkServer(sftp), QString());
    EXPECT_EQ(sftp.location(), QStringLiteral("sftp://ada@nas.local:2222//srv/backups"));
    EXPECT_EQ(sftp.address(), sftp.location()) << "the port is said";
    // Nothing that ssh could read as an option, nothing that climbs.
    for (const char *wrong : {"-oProxyCommand=x", "a b", "", "host/x"}) {
        sftp.host = QLatin1String(wrong);
        EXPECT_EQ(checkServer(sftp), QStringLiteral("address")) << wrong;
    }
    sftp = server("sftp");
    sftp.user = QStringLiteral("-l");
    EXPECT_EQ(checkServer(sftp), QStringLiteral("user"));
    sftp = server("sftp");
    sftp.folder = QStringLiteral("a/../../b");
    EXPECT_EQ(checkServer(sftp), QStringLiteral("folder"));
}

TEST(Destinations, SharedFolders)
{
    const auto share = [](const char *address, const char *user = "ada", const char *folder = "") {
        Destination d;
        d.kind = QStringLiteral("smb");
        d.host = QString::fromUtf8(address);
        d.user = QString::fromUtf8(user);
        d.folder = QString::fromUtf8(folder);
        return d;
    };
    // However people have the address.
    for (const char *address : {"smb://nas.local/Données", "\\\\nas.local\\Données", "//nas.local/Données/", "nas.local/Données", " SMB://nas.local/Données "}) {
        Destination d = share(address);
        EXPECT_EQ(checkServer(d), QString()) << address;
        EXPECT_EQ(d.location(), QStringLiteral("rclone:grassfield:Données/grassfield-backups")) << address;
        EXPECT_EQ(d.address(), QStringLiteral("smb://nas.local/Données/grassfield-backups")) << address;
        const QString first = d.location();
        EXPECT_EQ(checkServer(d), QString()); // read again from backup.json: the same
        EXPECT_EQ(d.location(), first);
    }
    Destination d = share("smb://192.168.1.4:4455/Home/Backups/Moss", "WORK\\ada", "old");
    EXPECT_EQ(checkServer(d), QString());
    EXPECT_EQ(d.location(), QStringLiteral("rclone:grassfield:Home/Backups/Moss/old"));
    EXPECT_EQ(d.port, 4455);
    EXPECT_EQ(d.domain, QStringLiteral("WORK"));
    EXPECT_EQ(d.user, QStringLiteral("ada"));
    d = share("smb://[fe80::1]/x");
    EXPECT_EQ(checkServer(d), QString());
    EXPECT_EQ(d.host, QStringLiteral("fe80::1"));
    EXPECT_EQ(d.address(), QStringLiteral("smb://[fe80::1]/x/grassfield-backups"));

    for (const auto &[address, why] : {std::pair{"", "address"}, {"smb://", "address"}, {"smb://-x/a", "address"}, {"smb://a b/c", "address"}, {"smb://a:b@nas/c", "address"}, {"http://nas/c", "address"},
                                       {"smb://nas", "share"}, {"smb://nas/--config=x", "share"}, {"smb://nas/a:b", "share"}, {"smb://nas/a*", "share"}, {"smb://nas/..", "share"},
                                       {"smb://nas/a/../b", "folder"}, {"smb://nas:99999/a", "port"}}) {
        d = share(address);
        EXPECT_EQ(checkServer(d), QLatin1String(why)) << address;
    }
    for (const char *user : {"", "a\nb", "A\\B\\c", "-x\\ada"}) {
        d = share("nas/a", user);
        EXPECT_EQ(checkServer(d), QStringLiteral("user")) << user;
    }
}

TEST(Destinations, WebDav)
{
    const auto dav = [](const char *address, const char *user = "ada@example.org", const char *folder = "") {
        Destination d;
        d.kind = QStringLiteral("webdav");
        d.endpoint = QString::fromUtf8(address);
        d.user = QString::fromUtf8(user);
        d.folder = QString::fromUtf8(folder);
        return d;
    };
    Destination d = dav("cloud.example.org/remote.php/dav/files/ada%20b/");
    EXPECT_EQ(checkServer(d), QString());
    EXPECT_EQ(d.endpoint, QStringLiteral("https://cloud.example.org/remote.php/dav/files/ada%20b"));
    EXPECT_EQ(d.location(), QStringLiteral("rclone:grassfield:grassfield-backups")); // no address there: it is in the environment
    EXPECT_EQ(d.address(), QStringLiteral("https://cloud.example.org/remote.php/dav/files/ada%20b/grassfield-backups"));
    EXPECT_FALSE(isPlain(d));
    const QString first = d.endpoint;
    EXPECT_EQ(checkServer(d), QString());
    EXPECT_EQ(d.endpoint, first);
    d = dav("davs://cloud.example.org:8443");
    EXPECT_EQ(checkServer(d), QString());
    EXPECT_EQ(d.endpoint, QStringLiteral("https://cloud.example.org:8443"));
    for (const char *plain : {"http://nas/dav", "dav://nas/dav"}) {
        d = dav(plain);
        EXPECT_EQ(checkServer(d), QString());
        EXPECT_TRUE(isPlain(d)) << plain;
    }
    for (const char *wrong : {"", "file:///etc", "https://a:b@host/", "https://host/?x=1", "https://host/#x", "https://-x/", "ftp://host/"}) {
        d = dav(wrong);
        EXPECT_EQ(checkServer(d), QStringLiteral("address")) << wrong;
    }
    for (const char *user : {"", "a:b", "a\nb"}) {
        d = dav("https://host", user);
        EXPECT_EQ(checkServer(d), QStringLiteral("user")) << user;
    }
    d = dav("https://host", "ada", "../x");
    EXPECT_EQ(checkServer(d), QStringLiteral("folder"));
}

TEST(Destinations, Clouds)
{
    const auto cloud = [](const QString &remote, const char *folder = "") {
        Destination d;
        d.kind = QStringLiteral("rclone");
        d.remote = remote;
        d.folder = QString::fromUtf8(folder);
        return d;
    };
    Destination d = cloud(QStringLiteral("Google Drive"), "Backups/moss");
    EXPECT_EQ(checkServer(d), QString());
    EXPECT_EQ(d.location(), QStringLiteral("rclone:Google Drive:Backups/moss"));
    // Never an option, a place on this computer, a remote made on the spot, or settings after the name.
    for (const char *wrong : {"", "-x", "--config=/x", "/etc", ":local", "a:b", "a,shell_type=x", "a/b", "..", "a\nb", "a\"b", "a "}) {
        d = cloud(QLatin1String(wrong));
        EXPECT_EQ(checkServer(d), QStringLiteral("cloud")) << wrong;
    }
    const QList<Cloud> list = parseClouds("[{\"name\":\"drive\",\"type\":\"drive\"},{\"name\":\"--x\",\"type\":\"drive\"},{\"name\":\"n\",\"type\":\"\\n\"},{\"name\":\"Mes photos\",\"type\":\"onedrive\"},7]");
    ASSERT_EQ(list.size(), 2);
    EXPECT_EQ(list.at(1).name, QStringLiteral("Mes photos"));
    EXPECT_TRUE(parseClouds("not json").isEmpty());
}

TEST(Destinations, TheEnvironmentOfRclone)
{
    const auto of = [](const Destination &d) {
        QStringList out;
        for (const auto &[name, value] : remoteSettings(d, QStringLiteral("OBSCURED")))
            out << name + QLatin1Char('=') + value;
        return out;
    };
    Destination smb = server("smb");
    smb.host = QStringLiteral("nas:4455/share");
    smb.user = QStringLiteral("WORK\\ada");
    ASSERT_EQ(checkServer(smb), QString());
    EXPECT_EQ(of(smb), (QStringList{QStringLiteral("RCLONE_CONFIG_GRASSFIELD_TYPE=smb"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_HOST=nas"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_PORT=4455"),
                                    QStringLiteral("RCLONE_CONFIG_GRASSFIELD_DOMAIN=WORK"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_USER=ada"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_PASS=OBSCURED")}));
    Destination dav = server("webdav");
    dav.endpoint = QStringLiteral("https://nas/dav");
    ASSERT_EQ(checkServer(dav), QString());
    EXPECT_EQ(of(dav), (QStringList{QStringLiteral("RCLONE_CONFIG_GRASSFIELD_TYPE=webdav"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_URL=https://nas/dav"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_VENDOR=other"),
                                    QStringLiteral("RCLONE_CONFIG_GRASSFIELD_USER=ada"), QStringLiteral("RCLONE_CONFIG_GRASSFIELD_PASS=OBSCURED")}));
    // A cloud has its own settings, a server of another kind has none.
    EXPECT_TRUE(of(server("rclone")).isEmpty());
    EXPECT_TRUE(of(server("s3")).isEmpty());
}

TEST(Destinations, KeptAndRead)
{
    Destination d = server("sftp");
    ASSERT_EQ(checkServer(d), QString());
    d.id = QStringLiteral("0a1b2c3d");
    d.name = QStringLiteral("NAS");
    d.repository = hex('a');
    d.sheet = d.sheetOlder = true;
    d.lastSuccess = 1766700000123;
    d.lastResult = QStringLiteral("ok");
    d.bytes = 5000000000;
    d.trouble = 1766700000124;
    d.warned = 1766700000125;
    d.others = 3;
    d.unreadNames = QStringList{QStringLiteral("/home/ada/a b"), QStringLiteral("/home/ada/c")};
    const Destination r = destinationFrom(toJson(d));
    EXPECT_EQ(r.id, d.id);
    EXPECT_EQ(r.location(), d.location());
    EXPECT_EQ(r.lastSuccess, d.lastSuccess);
    EXPECT_EQ(r.bytes, d.bytes);
    EXPECT_EQ(r.trouble, d.trouble);
    EXPECT_EQ(r.warned, d.warned);
    EXPECT_EQ(r.others, d.others);
    EXPECT_EQ(r.unreadNames, d.unreadNames);
    EXPECT_TRUE(r.sheet && r.sheetOlder);
    // An entry that is not a destination has no id: it is dropped.
    for (const char *key : {"id", "kind", "repository", "host"}) {
        QJsonObject o = toJson(d);
        o.insert(QLatin1String(key), QStringLiteral("-x y"));
        EXPECT_EQ(destinationFrom(o).id, QString()) << key;
    }
    QJsonObject local{{QStringLiteral("id"), d.id}, {QStringLiteral("kind"), QStringLiteral("folder")}, {QStringLiteral("repository"), hex('b')}, {QStringLiteral("path"), QStringLiteral("relative")},
                      {QStringLiteral("device"), QStringLiteral("uuid:x")}};
    EXPECT_EQ(destinationFrom(local).id, QString());
    local.insert(QStringLiteral("path"), QStringLiteral("/mnt/x"));
    EXPECT_EQ(destinationFrom(local).location(QStringLiteral("/media/y")), QStringLiteral("local:/media/y"));
}

// backup.json keeps names that another program chose (an archive): bounded, on one line, still readable.
TEST(Destination, ShownName)
{
    EXPECT_EQ(shownName(QStringLiteral("/home/ada/été 🌿.txt")), QStringLiteral("/home/ada/été 🌿.txt"));
    EXPECT_EQ(shownName(QStringLiteral("/home/ada/a\nb\x01")), QStringLiteral("/home/ada/a\uFFFDb\uFFFD"));
    const QString longest = QStringLiteral("/home/ada/") + QStringLiteral("🌿").repeated(2000) + QStringLiteral("/end.txt");
    const QString shown = shownName(longest);
    EXPECT_LE(shown.size(), 513);
    EXPECT_TRUE(shown.startsWith(QLatin1String("/home/ada/")) && shown.endsWith(QLatin1String("/end.txt")));
    EXPECT_EQ(QString::fromUtf8(shown.toUtf8()), shown) << "no half of a character";
}

TEST(Restic, Reasons)
{
    EXPECT_EQ(reasonFor(10, {}), QStringLiteral("missing"));
    EXPECT_EQ(reasonFor(11, {}), QStringLiteral("busy"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("Fatal: invalid lock file: LoadRaw(<lock/eaf16bc079>): invalid data returned")), QStringLiteral("busy"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("unable to create lock in backend: ciphertext verification failed")), QStringLiteral("busy"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("ciphertext verification failed")), QStringLiteral("failed")) << "the data, not a lock";
    EXPECT_EQ(reasonFor(12, {}), QStringLiteral("key"));
    EXPECT_EQ(reasonFor(130, {}), QStringLiteral("stopped"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("write /mnt/x: no space left on device")), QStringLiteral("full"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("subprocess ssh: Host key verification failed.")), QStringLiteral("hostkey"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("subprocess ssh: ada@nas: Permission denied (publickey).")), QStringLiteral("login"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("client.GetObject: Access Denied")), QStringLiteral("login"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("dial tcp: lookup s3.example.org: no such host")), QStringLiteral("offline"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("subprocess ssh: ssh: connect to host nas port 22: Connection refused\nunable to start the sftp session")), QStringLiteral("offline"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("open /mnt/x/config: permission denied")), QStringLiteral("readonly"));
    EXPECT_EQ(reasonFor(1, QStringLiteral("something else")), QStringLiteral("failed"));
    // Trying again is of use for a server that went away only.
    EXPECT_TRUE(isRefusal(QStringLiteral("full")));
    EXPECT_TRUE(isRefusal(QStringLiteral("login")));
    EXPECT_FALSE(isRefusal(QStringLiteral("offline")));
    EXPECT_FALSE(isRefusal(QStringLiteral("failed")));
    EXPECT_FALSE(isRefusal(QStringLiteral("busy")));
    EXPECT_FALSE(isRefusal({}));
    // What rclone 1.76 says, as restic passes it on.
    for (const auto &[words, reason] : {
             std::pair{"couldn't connect SMB: response error: The attempted logon is invalid. This is either due to a bad username or authentication information.", "login"},
             {"read metadata failed: 401 Unauthorized: 401 Unauthorized", "login"},
             {"couldn't initialize SMB: response error: {Network Name Not Found} The specified share name cannot be found on the remote server.", "share"},
             {"tls: failed to verify certificate: x509: certificate signed by unknown authority", "certificate"},
             {"didn't find section in config file (\"gone\")", "cloud"},
             {"response error: An operation failed because the disk was full.", "full"},
             {"unchunked simple update failed: Insufficient Storage: 507 Insufficient Storage", "full"},
             {"Failed to load config file \"/home/a/.config/rclone/rclone.conf\": unable to decrypt configuration", "locked"}})
        EXPECT_EQ(reasonFor(1, QStringLiteral("rclone: CRITICAL: Failed to create file system: ") + QLatin1String(words) + QStringLiteral("\nFatal: unable to open repository")), QLatin1String(reason)) << words;
}

TEST(Restic, PatternsAndExclusions)
{
    EXPECT_EQ(escapePattern(QStringLiteral("/a/we[ir]d*?\\x")), QStringLiteral("/a/we\\[ir]d\\*\\?\\\\x"));
    const QStringList out = excludesFor(QStringLiteral("/home/a"), {QStringLiteral("/home/a/B [1]"), QStringLiteral("/mnt/disk/B")},
                                        {QStringLiteral("/home/a/Videos"), QStringLiteral("/home/a"), QStringLiteral("/home/ab")});
    EXPECT_TRUE(out.contains(QStringLiteral("/home/a/.cache")));
    EXPECT_TRUE(out.contains(QStringLiteral("/home/a/.local/share/Trash")));
    EXPECT_TRUE(out.contains(QStringLiteral(".grassfield-restore-*")));
    EXPECT_TRUE(out.contains(QStringLiteral("/home/a/B \\[1]")));
    EXPECT_TRUE(out.contains(QStringLiteral("/home/a/Videos")));
    EXPECT_FALSE(out.contains(QStringLiteral("/home/a"))); // never the home itself
    EXPECT_FALSE(out.contains(QStringLiteral("/home/ab")));
    EXPECT_FALSE(out.contains(QStringLiteral("/mnt/disk/B")));
}

// One item is one line that restic reads as that item: it trims the line, takes "$" for a variable and "#" for a comment.
TEST(Restic, PatternFiles)
{
    EXPECT_EQ(patternLine(QStringLiteral("/a $HOME/b")), QByteArray("/a $$HOME/b"));
    EXPECT_EQ(patternLine(QStringLiteral("/a\nb ")), QByteArray("/a?b?"));
    EXPECT_EQ(patternLine(QStringLiteral("/a\u00a0")), QByteArray("/a?"));
    EXPECT_EQ(patternLine(QStringLiteral("/caf\ufffd.txt")), QByteArray("/caf?.txt")); // a name that is not UTF-8
    EXPECT_EQ(patternFile({QStringLiteral("#x"), QStringLiteral("a/we[ir]d*")}), QByteArray("/#x\n/a/we\\[ir]d\\*\n"));
    EXPECT_EQ(patternFile({}), QByteArray());
    // Too many: folders stand for what is in them, the deepest first; never the whole home.
    const QStringList deep{QStringLiteral("a/b/1"), QStringLiteral("a/b/2"), QStringLiteral("a/c/3"), QStringLiteral("d"), QStringLiteral("e")};
    EXPECT_EQ(patternFile(deep, 4), QByteArray("/a/b\n/a/c\n/d\n/e\n"));
    EXPECT_EQ(patternFile(deep, 3), QByteArray("/a\n/d\n/e\n"));
    EXPECT_EQ(patternFile(deep, 1), QByteArray("/a\n/d\n/e\n"));
}

TEST(Restic, Locks)
{
    EXPECT_EQ(lockTime("{\"time\":\"2026-12-24T09:00:00.5Z\",\"exclusive\":true,\"hostname\":\"one\"}"), 1798102800500);
    EXPECT_EQ(lockTime("not json"), 0);
    EXPECT_EQ(lockTime("{}"), 0);
}

TEST(Restic, LocksWhoseAgeNothingSays)
{
    constexpr qint64 hour = 60 * 60 * 1000, now = 1798102800000;
    EXPECT_EQ(lockAge({now - 3 * hour, now - 2 * hour}, now), now - 2 * hour) << "the latest";
    EXPECT_EQ(lockAge({now + hour / 2}, now), now + hour / 2) << "two clocks are never the same";
    EXPECT_EQ(lockAge({now + 2 * hour, now - 2 * hour}, now), now - 2 * hour) << "a date of 2031 says nothing, the file's does";
    EXPECT_EQ(lockAge({now + 2 * hour, now + 3 * hour}, now), 0);
    EXPECT_EQ(lockAge({0}, now), 0);
    EXPECT_TRUE(isDamagedLock("LoadRaw(<lock/eaf16bc079>): invalid data returned\n"));
    EXPECT_TRUE(isDamagedLock("invalid data in lock file, too short\n"));
    EXPECT_TRUE(isDamagedLock("ciphertext verification failed\n"));
    EXPECT_FALSE(isDamagedLock("Load(<lock/eaf16bc079>, 0, 0) failed: open /mnt/x/locks/eaf1: permission denied\n"));
    EXPECT_FALSE(isDamagedLock("open /mnt/invalid data/locks/eaf1: input/output error\n"));
    EXPECT_FALSE(isDamagedLock("dial tcp 127.0.0.1:445: connect: connection refused\n"));
}

TEST(Restic, SnapshotsAndCopies)
{
    // Two computers of the same name in one place, and another program's backup.
    const char *me = "0123456789abcdef";
    const QString mine = QLatin1String(me);
    const QList<Snapshot> source = parseSnapshots('[' + snapshot('2', "2026-12-24T10:00:00.5Z", "one", "/home/a", kTag, me) + ',' + snapshot('1', "2026-12-24T09:00:00Z", "one", "/home/a", kTag, me)
                                                  + ',' + snapshot('3', "2026-12-24T12:00:00+01:00", "one", "/home/a", kTag, "fedcba9876543210") + ','
                                                  + snapshot('4', "2026-12-24T11:00:00Z", "one", "/home/a", "other") + ']');
    ASSERT_EQ(source.size(), 4); // another program's backup is there too, and nobody's
    EXPECT_EQ(source.at(3).owner, QString());
    EXPECT_EQ(toCopy(source, source.mid(0, 3), mine, hex('2'), source.at(3).time + 1), QStringList());
    EXPECT_EQ(source.at(0).id, hex('1'));
    EXPECT_EQ(source.at(0).owner, mine);
    EXPECT_EQ(source.at(2).time - source.at(0).time, 2 * 3600 * 1000);
    const qint64 now = source.at(2).time + 1;
    EXPECT_EQ(toCopy(source, {}, mine, hex('2'), now), (QStringList{hex('1'), hex('2')}));
    EXPECT_EQ(toCopy(source, {source.at(0)}, mine, hex('2'), now), QStringList{hex('2')});
    EXPECT_EQ(toCopy(source, source, mine, hex('2'), now), QStringList());
    // The other one's newer backup hides nothing.
    EXPECT_EQ(toCopy(source, {source.at(2)}, mine, hex('2'), now).size(), 2);
    // A backup dated years ahead (the clock was wrong) hides nothing either, is not copied for its date, and the new one always goes.
    const Snapshot ahead = parseSnapshots('[' + snapshot('5', "2031-01-01T00:00:00Z", "one", "/home/a", kTag, me) + ']').at(0);
    EXPECT_EQ(toCopy(source, {source.at(0), ahead}, mine, hex('2'), now), QStringList{hex('2')});
    EXPECT_EQ(toCopy({source.at(1), ahead}, {source.at(0)}, mine, hex('2'), now), QStringList{hex('2')});
    EXPECT_EQ(toCopy({source.at(1), ahead}, {source.at(1)}, mine, hex('5'), now), QStringList{hex('5')});
    // A copy has an identifier of its own, and names the first one.
    const Snapshot copied = parseSnapshots('[' + snapshot('6', "2026-12-24T10:00:00.5Z", "one", "/home/a", kTag, me, hex('2').toLatin1()) + ']').at(0);
    EXPECT_TRUE(hasBackup({copied}, {}, hex('2')));
    EXPECT_FALSE(hasBackup({copied}, {}, hex('1')));
    EXPECT_FALSE(hasBackup({copied}, {}, QString()));
    EXPECT_TRUE(hasBackup({source.at(1)}, {copied}, hex('6')));
    EXPECT_EQ(parseSnapshots('[' + snapshot('7', "2026-12-24T10:00:00Z", "one", "/home/a", kTag, "../x") + ']').at(0).owner, QString());
    // Several folders at once: the one that holds them all.
    const auto of = [](const char *paths) {
        const QList<Snapshot> list = parseSnapshots("[{\"id\":\"" + hex('8').toLatin1() + "\",\"time\":\"2026-12-24T10:00:00Z\",\"paths\":[" + paths + "]}]");
        return list.isEmpty() ? QString() : list.at(0).root;
    };
    EXPECT_EQ(of("\"/home/a/D\",\"/home/a/Dx\""), QStringLiteral("/home/a"));
    EXPECT_EQ(of("\"/home/a\",\"/home/a/.cache/x\""), QStringLiteral("/home/a"));
    EXPECT_EQ(of("\"/home/a\",\"/etc\""), QStringLiteral("/"));
    EXPECT_EQ(of("\"/\""), QStringLiteral("/"));
    EXPECT_EQ(of("\"home\""), QString());
    EXPECT_EQ(of(""), QString());
    EXPECT_TRUE(parseSnapshots("not json").isEmpty());
    EXPECT_FALSE(isSnapshotId(QStringLiteral("latest")));
    EXPECT_FALSE(isSnapshotId(hex('a').left(8)));
}

TEST(Restic, TheOldestGoFirst)
{
    QList<Snapshot> all;
    for (int i = 0; i < 9; ++i) {
        Snapshot s;
        s.id = QString::number(i);
        s.owner = i == 1 ? QStringLiteral("two") : QStringLiteral("one");
        all << s;
    }
    EXPECT_EQ(oldest(all, QStringLiteral("one")), (QStringList{QStringLiteral("0"), QStringLiteral("2")})); // a quarter of its own eight, never another computer's
    EXPECT_EQ(oldest(all.mid(6), QStringLiteral("one")), QStringList{QStringLiteral("6")});
    EXPECT_TRUE(oldest(all.mid(8), QStringLiteral("one")).isEmpty()); // the only one stays
    EXPECT_TRUE(oldest({}, QStringLiteral("one")).isEmpty());
}

TEST(Restic, TheRoomThatOldBackupsLeave)
{
    // restic 0.20: forget --prune --dry-run --json, after the list of what goes.
    EXPECT_EQ(prunedBytes("[{\"tags\":null}]\n{\"message_type\":\"summary\",\"blobs\":{\"remove_total\":5},\"bytes\":{\"used\":3000858,\"unused\":6001567,\"unreferenced\":18000000,\"total\":27002425,\"remove\":6001567,\"remove_total\":24001567}}\n"), 24001567) << "24002121 bytes went when it was done";
    EXPECT_EQ(prunedBytes("{\"message_type\":\"summary\",\"bytes\":{\"remove_total\":0}}"), 0);
    EXPECT_EQ(prunedBytes("{\"message_type\":\"summary\",\"bytes\":{}}"), -1) << "another version that says it otherwise";
    EXPECT_EQ(prunedBytes("[]"), -1);
    EXPECT_EQ(prunedBytes({}), -1);
    constexpr qint64 mb = 1024 * 1024;
    EXPECT_TRUE(fits(100 * mb, 103 * mb));
    EXPECT_FALSE(fits(100 * mb, 102 * mb)) << "nothing is left for its lists";
    EXPECT_FALSE(fits(-1, 100 * mb));
    EXPECT_FALSE(fits(0, -1));
}

TEST(Restic, WhatABackupAddsBesideTheNewest)
{
    // The date is in seconds after 2026-12-24T09:00:00Z, and a file takes its size on the disk when nothing else is said.
    const auto of = [](qint64 size, int seconds, qint64 held = -1) { return Addition::File{size, held < 0 ? size : held, nanoseconds(QStringLiteral("2026-12-24T09:00:%1.5Z").arg(seconds, 2, 10, QLatin1Char('0')))}; };
    const QHash<QString, Addition::File> home{{"/h/new", of(2000, 1)}, {"/h/twin", of(2000, 1)}, {"/h/back", of(45000, 2)}, {"/h/moved", of(7000, 3)}, {"/h/restored", of(800, 4)},
                                              {"/h/disk.img", of(90000, 5)}, {"/h/grown.log", of(5100, 6)}, {"/h/back.part", of(3000, 7)}, {"/h/again", of(45000, 2)}};
    const auto find = [&home](const QString &path) { return home.value(path); };
    const auto line = [](const char *action, const char *item, int sent) {
        return QByteArray("{\"message_type\":\"verbose_status\",\"action\":\"") + action + "\",\"item\":\"" + item + "\",\"data_size\":" + QByteArray::number(sent) + "}";
    };
    const QByteArray end = "{\"message_type\":\"summary\",\"data_added\":4000,\"data_added_packed\":3500}";
    const auto file = [](const char *path, int size, int seconds) {
        return QByteArray("{\"name\":\"x\",\"type\":\"file\",\"path\":\"") + path + "\",\"size\":" + QByteArray::number(size) + ",\"mtime\":\"2026-12-24T10:00:" + QByteArray::number(seconds).rightJustified(2, '0') + ".5+01:00\"}";
    };
    Addition none;
    EXPECT_EQ(none.bytes(), -1);
    none.tried(line("unchanged", "/h/back", 0), find);
    none.tried(line("new", "/h/", 0), find);
    none.tried(line("new", "/h/a link", 0), find);
    none.tried("not json", find);
    none.tried(end, find);
    EXPECT_FALSE(none.isInDoubt());
    EXPECT_EQ(none.bytes(), 3500);

    Addition a;
    a.tried(line("new", "/h/new", 1200), find); // the two were read together: each sent a part of the same content
    a.tried(line("new", "/h/twin", 800), find);
    a.tried(line("modified", "/h/restored", 0), find);
    a.tried(line("new", "/h/moved", 0), find);
    a.tried(line("modified", "/h/disk.img", 500), find);
    a.tried(line("modified", "/h/grown.log", 100), find);
    a.tried(end, find);
    EXPECT_TRUE(a.isInDoubt());
    for (const QByteArray &one : {file("/h/restored", 800, 4), file("/h/old place/moved", 7000, 3), file("/h/disk.img", 90000, 1), file("/h/grown.log", 5000, 1), QByteArray("{\"type\":\"dir\",\"path\":\"/h\"}"), QByteArray("{}")})
        a.listed(one);
    EXPECT_EQ(a.bytes(), 3500) << "all in the newest backup, or sent now";

    a.tried(line("new", "/h/back", 0), find);
    a.tried(line("new", "/h/again", 0), find);
    a.tried(line("new", "/h/back.part", 1000), find);
    EXPECT_EQ(a.bytes(), 3500 + 45000 + 2000) << "what only older ones hold, once; and the rest of what they hold a part of";
}

TEST(Restic, FilesOfOneSizeAreNotOneFile)
{
    const QHash<QString, Addition::File> home{{"/h/one", {15000, 15000, 1000000001}}, {"/h/two", {15000, 15000, 1000000002}}, {"/h/three", {15000, 15000, 3000000000}},
                                              {"/h/box.img", {30000, 30000, 4000000000}}, {"/h/vm.img", {2000000000, 4096, 5000000000}}, {"/h/vm2.img", {2000000000, 8192, 6000000000}}};
    const auto find = [&home](const QString &path) { return home.value(path); };
    const auto line = [](const char *item, int sent) { return QByteArray("{\"message_type\":\"verbose_status\",\"action\":\"new\",\"item\":\"") + item + "\",\"data_size\":" + QByteArray::number(sent) + "}"; };
    const auto end = QByteArrayLiteral("{\"message_type\":\"summary\",\"data_added_packed\":100}");
    const auto file = [](const char *path, qint64 size, const char *time) { return QByteArray("{\"type\":\"file\",\"path\":\"") + path + "\",\"size\":" + QByteArray::number(size) + ",\"mtime\":\"" + time + "\"}"; };

    Addition pieces; // cut from one film in the same second, and the newest backup holds one of them
    for (const char *item : {"/h/one", "/h/two", "/h/three"})
        pieces.tried(line(item, 0), find);
    pieces.tried(end, find);
    pieces.listed(file("/h/one", 15000, "1970-01-01T00:00:01.000000001Z"));
    EXPECT_EQ(pieces.bytes(), 100 + 2 * 15000);

    Addition back; // the image of a disk as it was a month ago; the newest backup holds the one of yesterday, of that size and in that place
    back.tried(line("/h/box.img", 0), find);
    back.tried(end, find);
    back.listed(file("/h/box.img", 30000, "1970-01-01T00:00:09Z"));
    EXPECT_EQ(back.bytes(), 100 + 30000);

    Addition holes; // two gigabytes that take one block, or two
    holes.tried(line("/h/vm.img", 4096), find);
    holes.tried(line("/h/vm2.img", 1000), find);
    holes.tried(end, find);
    EXPECT_EQ(holes.bytes(), 100 + 8192 - 1000);
    holes.listed(file("/h/vm2.img", 1900000000, "1970-01-01T00:00:01Z"));
    EXPECT_EQ(holes.bytes(), 100) << "changed in a part";
}

TEST(Restic, Dates)
{
    EXPECT_EQ(nanoseconds(QStringLiteral("1970-01-01T00:00:01.000000002Z")), 1000000002);
    EXPECT_EQ(nanoseconds(QStringLiteral("1970-01-01T01:00:00+01:00")), 0);
    EXPECT_EQ(nanoseconds(QStringLiteral("1970-01-01T01:00:01.5+01:00")), 1500000000);
    EXPECT_EQ(nanoseconds(QStringLiteral("yesterday")), 0);
}

TEST(Versions, FoundAndMerged)
{
    const QList<Snapshot> list = parseSnapshots('[' + snapshot('1', "2026-12-24T09:00:00Z") + ',' + snapshot('2', "2026-12-24T10:00:00Z") + ',' + snapshot('3', "2026-12-24T11:00:00Z") + ']');
    const auto match = [](const char *path, const char *mtime, int size, const char *type = "file") {
        return QByteArray("{\"path\":\"") + path + "\",\"type\":\"" + type + "\",\"mtime\":\"" + mtime + "\",\"size\":" + QByteArray::number(size) + '}';
    };
    const auto in = [](char id, const QByteArray &m) { return "{\"snapshot\":\"" + hex(id).toLatin1() + "\",\"matches\":[" + m + "]}"; };
    const QByteArray json = '[' + in('1', match("/home/a/f", "2026-12-20T00:00:00.000000001Z", 3) + ',' + match("/home/a/x/home/a/f", "2026-12-20T00:00:00Z", 9)) + ','
        + in('2', match("/home/a/f", "2026-12-20T00:00:00.000000001Z", 3)) + ',' + in('3', match("/home/a/f", "2026-12-20T00:00:00.000000002Z", 3)) + ','
        + in('9', match("/home/a/f", "2026-12-20T00:00:00Z", 3)) + ']';
    const QList<Found> found = parseFind(json, QStringLiteral("/home/a/f"), QStringLiteral("d1"), list);
    ASSERT_EQ(found.size(), 3); // not the longer path, not a backup we do not list
    QList<Found> both = found;
    both << Found{QStringLiteral("d2"), hex('7'), found.at(0).taken, QStringLiteral("file"), 3, QStringLiteral("2026-12-20T00:00:00.000000001Z"), QStringLiteral("/home/a/f"), {}, QStringLiteral("two")};
    const QJsonArray versions = mergeVersions(both, {});
    ASSERT_EQ(versions.size(), 2);
    EXPECT_EQ(versions.at(0).toObject().value(QLatin1String("taken")).toDouble(), double(list.at(2).time));
    const QJsonArray places = versions.at(1).toObject().value(QLatin1String("places")).toArray();
    ASSERT_EQ(places.size(), 2);
    EXPECT_EQ(places.at(0).toObject().value(QLatin1String("snapshot")).toString(), hex('2')); // the newest backup that has it
    EXPECT_EQ(places.at(1).toObject().value(QLatin1String("destination")).toString(), QStringLiteral("d2"));

    // One that only another computer has says so; one that this computer has too does not.
    both[0].owner = both[1].owner = QStringLiteral("me");
    both[2].owner = QStringLiteral("other");
    both[2].host = QStringLiteral("two");
    const QJsonArray whose = mergeVersions(both, QStringLiteral("me"));
    EXPECT_EQ(whose.at(0).toObject().value(QLatin1String("from")).toString(), QStringLiteral("two"));
    EXPECT_EQ(whose.at(1).toObject().value(QLatin1String("from")).toString(), QString());

    // A folder has one version per backup.
    QList<Found> folder;
    for (const Snapshot &s : list)
        folder << Found{QStringLiteral("d1"), s.id, s.time, QStringLiteral("dir"), 0, QStringLiteral("2026-12-20T00:00:00Z"), QStringLiteral("/home/a/d"), s.owner, s.host};
    EXPECT_EQ(mergeVersions(folder, {}).size(), 3);
}

TEST(Names, Beside)
{
    const QDateTime when(QDate(2026, 12, 24), QTime(14, 5));
    EXPECT_EQ(besideName(QStringLiteral("Report.pdf"), when, false), QStringLiteral("Report (2026-12-24 14.05).pdf"));
    EXPECT_EQ(besideName(QStringLiteral("a.tar.gz"), when, false, 2), QStringLiteral("a (2026-12-24 14.05) 2.tar.gz"));
    EXPECT_EQ(besideName(QStringLiteral(".bashrc"), when, false), QStringLiteral(".bashrc (2026-12-24 14.05)"));
    EXPECT_EQ(besideName(QStringLiteral("v1.2"), when, true), QStringLiteral("v1.2 (2026-12-24 14.05)"));
    const QString longName = besideName(QString(200, QChar(0xe9)) + QStringLiteral(".txt"), when, false);
    EXPECT_LE(longName.toUtf8().size(), 255);
    EXPECT_TRUE(longName.endsWith(QStringLiteral(" (2026-12-24 14.05).txt")));
}

TEST(Names, Paths)
{
    bool ok = false;
    EXPECT_EQ(cleanRelative(QStringLiteral("Documents//Work/"), &ok), QStringLiteral("Documents/Work"));
    EXPECT_TRUE(ok);
    for (const char *wrong : {"/etc", "../x", "a/../b", "./a"}) {
        cleanRelative(QLatin1String(wrong), &ok);
        EXPECT_FALSE(ok) << wrong;
    }
    EXPECT_TRUE(isPlainPath(QStringLiteral("/home/a/..b/.c")));
    for (const char *wrong : {"", "/", "a", "/a/", "/a//b", "/a/./b", "/a/..", "/.."})
        EXPECT_FALSE(isPlainPath(QLatin1String(wrong))) << wrong;
    EXPECT_TRUE(isWithin(QStringLiteral("/home/a/b"), QStringLiteral("/home/a")));
    EXPECT_FALSE(isWithin(QStringLiteral("/home/ab"), QStringLiteral("/home/a")));
    EXPECT_TRUE(isWithin(QStringLiteral("/x"), QStringLiteral("/")));
}

TEST(Backup, TheDisksThatOpenInTheHome)
{
    const QByteArray mounts = "36 1 254:1 / / rw - ext4 /dev/a rw\n"
                              "40 36 0:35 /@home /home rw,relatime shared:2 - btrfs /dev/b rw\n"
                              "41 40 8:17 / /home/ada/Photos\\040de\\040vacances rw - ext4 /dev/c rw\n"
                              "42 41 8:18 / /home/ada/Photos\\040de\\040vacances/raw rw - ext4 /dev/d rw\n"
                              "43 40 0:35 /@music /home/ada/Music rw - btrfs /dev/b rw\n"
                              "44 40 0:35 /@home/ada/x /home/ada/Bound rw - btrfs /dev/b rw\n"
                              "45 40 0:60 / /home/ada/Server rw - fuse.sshfs nas rw\n"
                              "46 40 0:60 / /home/ada/Server rw - fuse.sshfs nas rw\n"
                              "47 40 8:19 / /home/adam/Other rw - ext4 /dev/e rw\n"
                              "48 36 8:20 / /mnt/disk rw - ext4 /dev/f rw\nnot a line\n";
    QStringList asked;
    const auto isAnother = [&asked](const QString &path) {
        asked << path;
        return path == QLatin1String("/home/ada/Music"); // a subvolume; the other one is a second way to a folder of the home
    };
    EXPECT_EQ(mountsIn(mounts, QStringLiteral("/home/ada"), isAnother),
              (QStringList{QStringLiteral("/home/ada/Music"), QStringLiteral("/home/ada/Photos de vacances"), QStringLiteral("/home/ada/Server")}));
    EXPECT_EQ(asked, (QStringList{QStringLiteral("/home/ada/Bound"), QStringLiteral("/home/ada/Music")})) << "no other disk and no server is asked";
    EXPECT_EQ(mountsIn({}, QStringLiteral("/home/ada"), isAnother), QStringList());
}

TEST(Backup, WhatWouldGoAndWhoseTheOthersAre)
{
    EXPECT_EQ(forgottenDates(R"([{"tags":null,"keep":[{"time":"2026-01-01T00:00:00Z"}],"remove":[{"time":"2024-02-01T09:00:00.5Z"},{"time":"2023-02-01T09:00:00Z"}]},{"keep":[],"remove":null}])"),
              (QStringList{QStringLiteral("2024-02-01T09:00:00.5Z"), QStringLiteral("2023-02-01T09:00:00Z")}));
    EXPECT_EQ(forgottenDates("Fatal: x"), QStringList());
    Snapshot mine, theirs;
    mine.owner = QStringLiteral("0123456789abcdef");
    EXPECT_EQ(madeByOthers({mine, theirs, mine}, mine.owner), 1) << "one without a name is not ours";
}

TEST(Backup, TheComputerThatWroteTheState)
{
    const QByteArray id("0123456789abcdef0123456789abcdef");
    const QString mark = machineMark(id + '\n');
    EXPECT_EQ(mark.size(), 32);
    EXPECT_NE(mark, QString::fromLatin1(id)) << "the identifier itself is not to be given away";
    EXPECT_EQ(machineMark(id), mark);
    EXPECT_NE(machineMark("0123456789abcdef0123456789abcdee"), mark);
    for (const char *none : {"", "uninitialized\n", "00000000000000000000000000000000", "0123"})
        EXPECT_EQ(machineMark(none), QString()) << none;
}

TEST(Backup, ALockThatWasTakenAway)
{
    constexpr qint64 minute = 60 * 1000;
    EXPECT_TRUE(lockHadTime(0, 5));
    EXPECT_FALSE(lockHadTime(100 * minute, 100 * minute));
    EXPECT_FALSE(lockHadTime(100 * minute, 109 * minute));
    EXPECT_TRUE(lockHadTime(100 * minute, 110 * minute));
    EXPECT_FALSE(lockHadTime(100 * minute, 3 * minute)) << "the computer started again since: three minutes at least";
    EXPECT_TRUE(lockHadTime(100 * minute, 11 * minute));
    EXPECT_TRUE(isExclusiveLock("{\"time\":\"2026-12-26T10:00:00Z\",\"exclusive\":true}"));
    EXPECT_FALSE(isExclusiveLock("{\"time\":\"2026-12-26T10:00:00Z\",\"exclusive\":false}"));
    EXPECT_TRUE(isExclusiveLock("nothing"));
    EXPECT_FALSE(lockHadTime(100 * minute, 129 * minute, 30 * minute));
    EXPECT_TRUE(lockHadTime(100 * minute, 130 * minute, 30 * minute));
    Destination d;
    d.unlocked = 7;
    d.barred = true;
    d.undated = {QString(64, QLatin1Char('a'))};
    d.undatedSince = 9;
    d.gaveUp = true;
    d.id = QStringLiteral("0a1b2c3d");
    d.kind = QStringLiteral("folder");
    d.path = QStringLiteral("/mnt/x");
    QJsonObject o = toJson(d);
    EXPECT_EQ(destinationFrom(o).undated, d.undated);
    EXPECT_EQ(destinationFrom(o).undatedSince, 9);
    EXPECT_TRUE(destinationFrom(o).gaveUp);
    o.insert(QLatin1String("undated"), QJsonArray{QStringLiteral("--remove-all"), 3});
    EXPECT_TRUE(destinationFrom(o).undated.isEmpty());
    EXPECT_TRUE(toJson(d).value(QLatin1String("barred")).toBool());
    EXPECT_EQ(toJson(d).value(QLatin1String("unlocked")).toInt(), 7);
}
