#include "itemversions.h"
#include "imageproviders.h"
#include "runmode.h"

#include <KFileItem>
#include <KIO/PreviewJob>

#include <QCollator>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QTimer>

#include <algorithm>

namespace
{
constexpr int kReadMs = 130 * 1000;      // versions, contents: a slow disk waking up, a server far away
constexpr int kTakeMs = 10 * 60 * 1000;  // a large file from a server
constexpr int kPictureSize = 512;        // the gallery's thumbnail
constexpr int kPicturesKept = 16;

bool exists(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink(); // a link to nothing is there too
}
} // namespace

ItemVersions::ItemVersions(QObject *parent)
    : QObject(parent)
    , m_tool(grassfield::apps::runmode::dev() ? QCoreApplication::applicationDirPath() + QStringLiteral("/grassfield-backup")
                                              : QStringLiteral("/usr/lib/grassfield/grassfield-backup"))
{
}

ItemVersions::~ItemVersions()
{
    for (const QPointer<QObject> &running : std::as_const(m_running)) {
        auto *p = qobject_cast<QProcess *>(running.data());
        if (!p)
            continue;
        p->disconnect();
        if (p->property("put").toBool()) {
            p->setParent(nullptr); // Files quits while a version is put back: the program ends on its own, whole
            continue;
        }
        p->terminate();
        if (!p->waitForFinished(500))
            p->kill();
    }
    for (const QString &key : std::as_const(m_pictures))
        ThumbnailStore::remove(key);
}

bool ItemVersions::available() const
{
    if (!QFileInfo(m_tool).isExecutable())
        return false;
    // The program's own file, read here so that a menu starts no process.
    QFile f(grassfield::apps::runmode::stateDir() + QStringLiteral("/backup.json"));
    if (!f.open(QIODevice::ReadOnly) || f.size() > 1024 * 1024)
        return false;
    return !QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("destinations")).toArray().isEmpty();
}

QString ItemVersions::pathOf(const QUrl &url) const
{
    if (!url.isLocalFile())
        return {};
    const QString path = QDir::cleanPath(url.toLocalFile());
    const QString home = QDir::cleanPath(QDir::homePath());
    return path == home || path.startsWith(home + QLatin1Char('/')) ? path : QString();
}

bool ItemVersions::present(const QString &path) const
{
    return exists(path);
}

QString ItemVersions::iconFor(const QString &name, bool folder) const
{
    if (folder)
        return QStringLiteral("folder");
    return QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).iconName();
}

int ItemVersions::versions(const QString &path)
{
    if (!path.startsWith(QLatin1Char('/')))
        return 0;
    const int id = start({QStringLiteral("versions"), path}, {}, kReadMs);
    m_here.insert(id, path);
    return id;
}

int ItemVersions::contents(const QString &destination, const QString &snapshot, const QString &path, const QString &here)
{
    if (!path.startsWith(QLatin1Char('/')) || !here.startsWith(QLatin1Char('/')))
        return 0;
    const int id = start({QStringLiteral("list"), destination, snapshot, path}, {}, kReadMs);
    m_here.insert(id, here);
    return id;
}

int ItemVersions::take(const QString &destination, const QString &snapshot, const QString &path)
{
    return path.startsWith(QLatin1Char('/')) ? start({QStringLiteral("fetch"), destination, snapshot, path}, {}, kTakeMs) : 0;
}

int ItemVersions::put(const QVariantMap &request)
{
    return request.isEmpty() ? 0 : start({QStringLiteral("put")}, request, 0);
}

int ItemVersions::picture(const QString &file)
{
    const QFileInfo info(file);
    if (!info.isFile() || info.isSymLink())
        return 0;
    const int id = ++m_last;
    const QStringList plugins = KIO::PreviewJob::availablePlugins();
    auto *job = KIO::filePreview(KFileItemList{KFileItem(QUrl::fromLocalFile(file))}, QSize(kPictureSize, kPictureSize), &plugins);
    m_running.insert(id, job);
    connect(job, &KIO::PreviewJob::generated, this, [this, id](const KFileItem &, const QImage &image) {
        if (image.isNull())
            return;
        const QString key = ThumbnailStore::insert(image);
        m_pictures << key;
        while (m_pictures.size() > kPicturesKept)
            ThumbnailStore::remove(m_pictures.takeFirst());
        answer(id, {{QStringLiteral("ok"), true}, {QStringLiteral("picture"), QStringLiteral("image://thumbnail/") + key}});
    });
    // No thumbnailer for this type, or it could not: the type's icon stays.
    connect(job, &KJob::result, this, [this, id] { answer(id, {{QStringLiteral("ok"), false}, {QStringLiteral("reason"), QStringLiteral("picture")}}); });
    return id;
}

void ItemVersions::cancel(int id)
{
    const QPointer<QObject> running = m_running.value(id);
    if (!running)
        return;
    if (running->property("put").toBool())
        return;
    m_running.remove(id);
    m_here.remove(id);
    if (auto *job = qobject_cast<KJob *>(running.data())) {
        job->disconnect(this);
        job->kill();
        return;
    }
    auto *p = qobject_cast<QProcess *>(running.data());
    if (p->state() == QProcess::NotRunning) { // asked and dropped in one turn: never started
        delete p;
        return;
    }
    p->disconnect(this);
    connect(p, &QProcess::finished, p, &QObject::deleteLater);
    p->terminate(); // the program stops restic and leaves no lock
    QTimer::singleShot(5000, p, [p] { p->kill(); });
}

int ItemVersions::start(const QStringList &args, const QVariantMap &request, int timeoutMs)
{
    const int id = ++m_last;
    auto *p = new QProcess(this);
    p->setProperty("put", !request.isEmpty());
    m_running.insert(id, p);
    const auto refuse = [this, p, id](const QString &reason) {
        p->deleteLater();
        answer(id, {{QStringLiteral("ok"), false}, {QStringLiteral("reason"), reason}});
    };
    connect(p, &QProcess::errorOccurred, this, [refuse](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            refuse(QStringLiteral("program"));
    });
    connect(p, &QProcess::finished, this, [this, p, id, refuse, verb = args.first()](int, QProcess::ExitStatus) {
        const QByteArray said = p->readAllStandardError().trimmed().left(2048); // a reason, never a key
        if (!said.isEmpty())
            qWarning().noquote() << "files: grassfield-backup" << verb << QString::fromUtf8(said);
        const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
        if (o.isEmpty()) {
            refuse(QStringLiteral("failed"));
            return;
        }
        p->deleteLater();
        QVariantMap map = o.toVariantMap();
        const QString here = m_here.value(id);
        if (verb == QLatin1String("versions")) {
            const QFileInfo now(here);
            QVariantList list = map.value(QStringLiteral("versions")).toList();
            for (QVariant &v : list) {
                QVariantMap version = v.toMap();
                version.insert(QStringLiteral("current"), version.value(QStringLiteral("type")) == QLatin1String("file") && now.isFile() && !now.isSymLink()
                                   && now.size() == version.value(QStringLiteral("size")).toLongLong()
                                   && now.lastModified().toMSecsSinceEpoch() == version.value(QStringLiteral("modified")).toLongLong());
                v = version;
            }
            map.insert(QStringLiteral("versions"), list);
        } else if (verb == QLatin1String("list")) {
            QList<QVariantMap> items;
            const QVariantList list = map.value(QStringLiteral("items")).toList();
            for (const QVariant &v : list) {
                QVariantMap item = v.toMap();
                const QString name = item.value(QStringLiteral("name")).toString();
                const bool folder = item.value(QStringLiteral("type")) == QLatin1String("dir");
                item.insert(QStringLiteral("folder"), folder);
                item.insert(QStringLiteral("missing"), !exists(here + QLatin1Char('/') + name));
                item.insert(QStringLiteral("icon"), iconFor(name, folder));
                items << item;
            }
            // The order of Files' own lists (FolderModel): the C locale's collator has no numeric mode.
            QLocale locale;
            if (locale.language() == QLocale::C)
                locale = QLocale(QLocale::English, QLocale::UnitedStates);
            QCollator collator(locale);
            collator.setNumericMode(true);
            collator.setCaseSensitivity(Qt::CaseInsensitive);
            std::stable_sort(items.begin(), items.end(), [&collator](const QVariantMap &a, const QVariantMap &b) {
                const bool fa = a.value(QStringLiteral("folder")).toBool();
                const bool fb = b.value(QStringLiteral("folder")).toBool();
                return fa != fb ? fa : collator.compare(a.value(QStringLiteral("name")).toString(), b.value(QStringLiteral("name")).toString()) < 0;
            });
            map.insert(QStringLiteral("items"), QVariant::fromValue(QVariantList(items.cbegin(), items.cend())));
        }
        answer(id, map);
    });
    if (timeoutMs > 0) {
        auto *timer = new QTimer(p);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, p, [p] { p->terminate(); });
        timer->start(timeoutMs);
    }
    // On the next turn: a program that is not there would otherwise answer before the caller has the number.
    QTimer::singleShot(0, p, [this, p, args, request] {
        p->start(m_tool, args);
        if (!request.isEmpty())
            p->write(QJsonDocument(QJsonObject::fromVariantMap(request)).toJson(QJsonDocument::Compact));
        p->closeWriteChannel();
    });
    return id;
}

void ItemVersions::answer(int id, const QVariantMap &answer)
{
    if (!m_running.contains(id))
        return;
    m_running.remove(id);
    m_here.remove(id);
    Q_EMIT answered(id, answer);
}
