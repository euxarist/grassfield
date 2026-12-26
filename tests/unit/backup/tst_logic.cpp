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

QByteArray snapshot(char id, const char *time, const char *host = "one", const char *root = "/home/a", const char *tag = "grassfield")
{
    return "{\"id\":\"" + hex(id).toLatin1() + "\",\"time\":\"" + time + "\",\"hostname\":\"" + host + "\",\"paths\":[\"" + root + "\"],\"tags\":[\"" + tag + "\"]}";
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
    EXPECT_EQ(keyInSheet(QStringLiteral("Recovery key:\n\n    %1\n\nIt opens…").arg(key)), key);
    EXPECT_EQ(keyInSheet(QStringLiteral("----------------------------\nno key here")), QString());
    EXPECT_EQ(keyInSheet(key + QStringLiteral("-01234")), QString());
}

TEST(Destinations, Servers)
{
    Destination s3 = server("s3");
    EXPECT_EQ(checkServer(s3), QString());
    EXPECT_EQ(s3.location(), QStringLiteral("s3:https://s3.example.org/my-files/grassfield-backups"));
    s3.endpoint = QStringLiteral("http://nas:9000/");
    EXPECT_EQ(checkServer(s3), QString());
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
    sftp.port = 2222;
    sftp.folder = QStringLiteral("/srv/backups/");
    EXPECT_EQ(checkServer(sftp), QString());
    EXPECT_EQ(sftp.location(), QStringLiteral("sftp://ada@nas.local:2222//srv/backups"));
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

TEST(Destinations, KeptAndRead)
{
    Destination d = server("sftp");
    ASSERT_EQ(checkServer(d), QString());
    d.id = QStringLiteral("0a1b2c3d");
    d.name = QStringLiteral("NAS");
    d.repository = hex('a');
    d.sheet = true;
    d.lastSuccess = 1766700000123;
    d.lastResult = QStringLiteral("ok");
    d.bytes = 5000000000;
    const Destination r = destinationFrom(toJson(d));
    EXPECT_EQ(r.id, d.id);
    EXPECT_EQ(r.location(), d.location());
    EXPECT_EQ(r.lastSuccess, d.lastSuccess);
    EXPECT_EQ(r.bytes, d.bytes);
    EXPECT_TRUE(r.sheet);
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

TEST(Restic, Reasons)
{
    EXPECT_EQ(reasonFor(10, {}), QStringLiteral("missing"));
    EXPECT_EQ(reasonFor(11, {}), QStringLiteral("busy"));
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

TEST(Restic, SnapshotsAndCopies)
{
    const QList<Snapshot> source = parseSnapshots('[' + snapshot('2', "2026-12-24T10:00:00.5Z") + ',' + snapshot('1', "2026-12-24T09:00:00Z") + ','
                                                  + snapshot('3', "2026-12-24T12:00:00+01:00", "two") + ',' + snapshot('4', "2026-12-24T11:00:00Z", "one", "/home/a", "other") + ']');
    ASSERT_EQ(source.size(), 3); // another program's backup is not ours
    EXPECT_EQ(source.at(0).id, hex('1'));
    EXPECT_EQ(source.at(2).time - source.at(0).time, 2 * 3600 * 1000);
    EXPECT_EQ(toCopy(source, {}, QStringLiteral("one")), (QStringList{hex('1'), hex('2')}));
    EXPECT_EQ(toCopy(source, {source.at(0)}, QStringLiteral("one")), QStringList{hex('2')});
    EXPECT_EQ(toCopy(source, source, QStringLiteral("one")), QStringList());
    // Another computer's newer backup in the same place hides nothing.
    EXPECT_EQ(toCopy(source, {source.at(2)}, QStringLiteral("one")).size(), 2);
    EXPECT_TRUE(parseSnapshots("not json").isEmpty());
    EXPECT_FALSE(isSnapshotId(QStringLiteral("latest")));
    EXPECT_FALSE(isSnapshotId(hex('a').left(8)));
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
    both << Found{QStringLiteral("d2"), hex('7'), found.at(0).taken, QStringLiteral("file"), 3, QStringLiteral("2026-12-20T00:00:00.000000001Z"), QStringLiteral("/home/a/f")};
    const QJsonArray versions = mergeVersions(both);
    ASSERT_EQ(versions.size(), 2);
    EXPECT_EQ(versions.at(0).toObject().value(QLatin1String("taken")).toDouble(), double(list.at(2).time));
    const QJsonArray places = versions.at(1).toObject().value(QLatin1String("places")).toArray();
    ASSERT_EQ(places.size(), 2);
    EXPECT_EQ(places.at(0).toObject().value(QLatin1String("snapshot")).toString(), hex('2')); // the newest backup that has it
    EXPECT_EQ(places.at(1).toObject().value(QLatin1String("destination")).toString(), QStringLiteral("d2"));

    // A folder has one version per backup.
    QList<Found> folder;
    for (const Snapshot &s : list)
        folder << Found{QStringLiteral("d1"), s.id, s.time, QStringLiteral("dir"), 0, QStringLiteral("2026-12-20T00:00:00Z"), QStringLiteral("/home/a/d")};
    EXPECT_EQ(mergeVersions(folder).size(), 3);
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
    EXPECT_TRUE(isWithin(QStringLiteral("/home/a/b"), QStringLiteral("/home/a")));
    EXPECT_FALSE(isWithin(QStringLiteral("/home/ab"), QStringLiteral("/home/a")));
    EXPECT_TRUE(isWithin(QStringLiteral("/x"), QStringLiteral("/")));
}
