#include "passkeys.h"

#include "foldtext.h"
#include "passwordlogic.h"
#include "tool.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace passwords {

namespace {

constexpr int kMaxKeys = 5000;
constexpr int kMaxShown = 253; // the longest domain

// The exit codes of the program, as its specification has them.
enum Exit { Done = 0, NotFound = 4, Locked = 5 };

// Text that came from a site, whatever the program did with it before: bounded, on one line, in the order it is written.
QString shown(const QString &text)
{
    return text.left(kMaxShown).removeIf([](QChar c) { return turnsText(c) || c.category() == QChar::Other_Control; }).simplified();
}

QJsonObject objectOf(const QByteArray &output)
{
    return QJsonDocument::fromJson(output).object();
}

} // namespace

Passkeys::Passkeys(const QString &program, QObject *parent)
    : QObject(parent)
    , m_program(program)
{
}

void Passkeys::refresh()
{
    readStatus();
    readList();
}

void Passkeys::readStatus()
{
    const int asked = ++m_status;
    runTool(this, m_program, {QStringLiteral("--status")}, readMs, [this, asked](int code, const QByteArray &output) {
        if (asked != m_status || m_busy)
            return;
        if (code == Done)
            takeStatus(objectOf(output));
    });
}

void Passkeys::takeStatus(const QJsonObject &answer)
{
    m_on = answer.value(QStringLiteral("on")).toBool();
    m_running = answer.value(QStringLiteral("running")).toBool();
    m_known = true;
    emit changed();
}

void Passkeys::readList()
{
    const int asked = ++m_list;
    runTool(this, m_program, {QStringLiteral("--list")}, readMs, [this, asked](int code, const QByteArray &output) {
        if (asked != m_list)
            return;
        m_state = code == Done ? QStringLiteral("ready") : code == Locked ? QStringLiteral("locked") : QStringLiteral("failed");
        m_keys.clear();
        static const QRegularExpression kId(QStringLiteral("^[A-Za-z0-9_-]{1,128}$"));
        const QJsonArray list = code == Done ? objectOf(output).value(QStringLiteral("passkeys")).toArray() : QJsonArray();
        for (const QJsonValue &one : list) {
            const QJsonObject o = one.toObject();
            const QString id = o.value(QStringLiteral("id")).toString();
            if (m_keys.size() < kMaxKeys && kId.match(id).hasMatch() && !id.startsWith(QLatin1String("--")))
                m_keys.append({id, shown(o.value(QStringLiteral("site")).toString()), shown(o.value(QStringLiteral("account")).toString()), o.value(QStringLiteral("created")).toInteger()});
        }
        show();
    });
}

void Passkeys::show()
{
    QVariantList rows;
    const QString words = grassfield::apps::foldText(m_query.trimmed());
    bool here = false;
    for (const Key &key : std::as_const(m_keys)) {
        here = here || key.id == m_current;
        if (!words.isEmpty() && !grassfield::apps::foldText(key.site + QLatin1Char('\n') + key.account).contains(words))
            continue;
        rows.append(QVariantMap{{QStringLiteral("key"), key.id},
                                {QStringLiteral("kind"), QStringLiteral("passkey")},
                                {QStringLiteral("title"), key.site},
                                {QStringLiteral("user"), key.account},
                                {QStringLiteral("first"), false},
                                {QStringLiteral("easy"), false},
                                {QStringLiteral("uses"), 1}});
    }
    if (!here)
        m_current.clear();
    m_rows.setRows(rows);
    emit changed();
}

void Passkeys::setQuery(const QString &query)
{
    if (query.left(kMaxShown) == m_query)
        return;
    m_query = query.left(kMaxShown);
    show();
}

void Passkeys::setCurrent(const QString &id)
{
    if (id == m_current)
        return;
    m_current = id;
    show();
}

QVariantMap Passkeys::entry() const
{
    for (const Key &key : m_keys) {
        if (key.id == m_current)
            return {{QStringLiteral("key"), key.id},
                    {QStringLiteral("site"), key.site},
                    {QStringLiteral("account"), key.account},
                    {QStringLiteral("added"), key.created > 0 && dateText ? dateText(key.created) : QString()}};
    }
    return {};
}

void Passkeys::turn(bool on)
{
    if (m_busy)
        return;
    m_busy = true;
    emit changed();
    runTool(this, m_program, {on ? QStringLiteral("--on") : QStringLiteral("--off")}, changeMs, [this, on](int code, const QByteArray &output) {
        m_busy = false;
        if (code == Done) {
            takeStatus(objectOf(output));
            return;
        }
        emit failed(on ? tr("Passkeys could not be turned on.") : tr("Passkeys could not be turned off."));
        // What it is, and not what was asked for.
        readStatus();
        emit changed();
    });
}

void Passkeys::forget()
{
    if (m_busy || m_current.isEmpty())
        return;
    m_busy = true;
    emit changed();
    runTool(this, m_program, {QStringLiteral("--forget"), m_current}, changeMs, [this](int code, const QByteArray &) {
        m_busy = false;
        if (code == Done || code == NotFound)
            emit told(tr("Passkey removed."));
        else
            emit failed(code == Locked ? tr("The Vault is locked.") : tr("The passkey could not be removed."));
        emit changed();
        readList();
    });
}

} // namespace passwords
