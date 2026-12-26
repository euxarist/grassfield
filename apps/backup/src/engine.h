// What grassfield-backup does (ADR-0078; docs/specs/backup.md): one method per verb. Every answer is a JSON object with `ok` and, when it is
// false, `reason`, a word that Settings and Files turn into a sentence.
#pragma once

#include "restic.h"
#include "state.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>

#include <memory>

namespace grassfield::apps {
class OngoingPublisher;
}

namespace grassfield::backup {

class Engine : public QObject
{
    Q_OBJECT
public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

    // Settings
    QJsonObject state();
    QJsonObject setup(const QJsonObject &request);
    QJsonObject remove(const QString &destination);
    QJsonObject sheet(const QString &file);
    QJsonObject set(const QJsonObject &request);
    QJsonObject now();
    QJsonObject stop();
    QJsonObject snapshots(const QString &destination);
    QJsonObject restore(const QJsonObject &request);
    // Files
    QJsonObject versions(const QString &path);
    QJsonObject list(const QString &destination, const QString &snapshot, const QString &path);
    QJsonObject fetch(const QString &destination, const QString &snapshot, const QString &path);
    QJsonObject put(const QJsonObject &request);
    // The two units
    int run(bool scheduled);
    int runRestore();

    void cancel();

private:
    enum class Ask { Never, MayAsk };
    // The destination ready to use, or the reason it is not.
    bool open(const Destination &d, Ask ask, Repository *repository, QString *reason);
    // Its repository answers with the key and is the one that was set up.
    QString verify(const Repository &repository, int limitMs);
    QString backUp(const Repository &repository, const State &state, int *unread);
    QString copyFrom(const Repository &source, const Repository &destination);
    bool makeRoom(const Repository &repository);
    bool prune(const Repository &repository);
    void tidy(const Repository &repository, Destination *result, qint64 now);
    QList<Snapshot> snapshotsOf(const Repository &repository, QString *reason);
    QString restoreInto(const Repository &repository, const Snapshot &snapshot, const QString &target, const QStringList &items);
    QString restoreInPlace(const Repository &repository, const Snapshot &snapshot, const QStringList &items, const QString &aside, int *replaced);
    // One item of a backup into a new folder beside `target`'s place; "" when it failed.
    QString stage(const Repository &repository, const QString &snapshot, const QString &path, const QString &folder, QString *reason);
    void progress(const QString &phase, const QString &name, double fraction);
    void progressLine(const QByteArray &line, const QString &phase, const QString &name);
    void endProgress(bool finished);
    void warnWhenLate();
    void notify(const QString &title, const QString &body);
    QString sheetText(const QList<QPair<Destination, QString>> &keys) const;

    QString m_home;
    QString m_host;
    Restic m_restic;
    std::unique_ptr<apps::OngoingPublisher> m_ongoing;
    QElapsedTimer m_began, m_lastWrite;
    QString m_operation;
};

} // namespace grassfield::backup
