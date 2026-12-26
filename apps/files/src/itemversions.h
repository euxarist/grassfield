#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

class QProcess;

// Files' door to the backups (ADR-0104, docs/specs/backup.md): "Previous Versions…". It runs grassfield-backup with one of the
// four verbs made for Files and hands its JSON answer to VersionsWindow.qml. Files never runs restic, never sees a key, and
// changes nothing itself: the program puts a version back, whole or not at all.
class ItemVersions : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qint64 pictureBytes READ pictureBytes CONSTANT)

public:
    // A version is taken out for its picture only up to this size; past it, when the person asks to look at it.
    static constexpr qint64 kPictureBytes = 16 * 1024 * 1024;
    qint64 pictureBytes() const { return kPictureBytes; }

    explicit ItemVersions(QObject *parent = nullptr);
    ~ItemVersions() override;

    // Whether backups are set up here and their program is installed: the menus' item.
    Q_INVOKABLE bool available() const;
    // The path whose versions can be asked for `url`, "" for what is never in a backup (not on this computer, outside the home).
    Q_INVOKABLE QString pathOf(const QUrl &url) const;

    // Each starts the program and returns the request's number (0: refused); answered() follows once, on a later turn of the event
    // loop, unless cancel() came first.
    // The item's versions, newest first. Each also says whether it is what the item is now (`current`: the same date and size).
    Q_INVOKABLE int versions(const QString &path);
    // What the folder `path` held in that backup, folders first; `here` is where that folder is now, so that each item also says
    // whether it is gone (`missing`). `icon`: its type's icon.
    Q_INVOKABLE int contents(const QString &destination, const QString &snapshot, const QString &path, const QString &here);
    // Takes one version out, to look at it: {file}, a copy in the cache.
    Q_INVOKABLE int take(const QString &destination, const QString &snapshot, const QString &path);
    // Puts a version back: {destination, snapshot, path, target, taken, mode: "beside" | "replace"} -> {path, trashed}.
    Q_INVOKABLE int put(const QVariantMap &request);
    // The picture of a file take() gave, through the desktop's own thumbnailers (their process, never this one): {picture}.
    Q_INVOKABLE int picture(const QString &file);
    // No answer is wanted any more. A put goes on to its end: it leaves either the old state or the new one.
    Q_INVOKABLE void cancel(int id);

    Q_INVOKABLE bool present(const QString &path) const;
    Q_INVOKABLE QUrl urlOf(const QString &path) const { return QUrl::fromLocalFile(path); }
    // The icon name of a file or folder called `name`.
    Q_INVOKABLE QString iconFor(const QString &name, bool folder) const;

    // The tests' program and state file.
    void setTool(const QString &program) { m_tool = program; }

Q_SIGNALS:
    void answered(int id, const QVariantMap &answer);

private:
    int start(const QStringList &args, const QVariantMap &request, int timeoutMs);
    void answer(int id, const QVariantMap &answer);

    QString m_tool;
    int m_last = 0;
    QHash<int, QPointer<QObject>> m_running; // the process or the thumbnail job of each request without an answer
    QHash<int, QString> m_here;              // versions(): the item; contents(): the folder now
    QStringList m_pictures;                  // the thumbnails kept, oldest first
};
