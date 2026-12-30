#include "phoneapp.h"

#include "appscope.h"

#include <QCoreApplication>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>

#include <algorithm>

namespace phone {

namespace {
const QString kService = QStringLiteral("org.grassfield.Connect1");
const QString kPath = QStringLiteral("/org/grassfield/Connect1");
constexpr int kAskMs = 5000;
// The phone dials, then says that it does.
constexpr int kPlaceMs = 30000;
constexpr int kMaxWords = 80;

// A program of Grassfield's: next to this one (a build tree), or on the PATH.
QString program(const QString &name)
{
    const QString sibling = QCoreApplication::applicationDirPath() + QLatin1Char('/') + name;
    return QFileInfo(sibling).isExecutable() ? sibling : name;
}
} // namespace

PhoneApp::PhoneApp(const QDBusConnection &bus, QObject *parent)
    : AppearanceSettings(parent)
    , start(&grassfield::apps::startApplication)
    , m_bus(bus)
    , m_watcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange)
{
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &PhoneApp::refresh);
    m_bus.connect(kService, kPath, kService, QStringLiteral("Changed"), this, SLOT(refresh()));
    refresh();
}

void PhoneApp::call(const QString &method, const QVariantList &arguments, int timeout, Answered answered)
{
    QDBusMessage message = QDBusMessage::createMethodCall(kService, kPath, kService, method);
    message.setAutoStartService(false);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, timeout), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [answered = std::move(answered)](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        answered(reply.type() != QDBusMessage::ErrorMessage, reply.arguments().value(0).toString());
    });
}

const Line *PhoneApp::line(const QString &address) const
{
    const auto it = std::find_if(m_lines.cbegin(), m_lines.cend(), [&address](const Line &l) { return l.address == address; });
    return it == m_lines.cend() ? nullptr : &*it;
}

QString PhoneApp::phoneName() const
{
    const Line *one = line(m_phone);
    if (!one)
        one = speaksOf(m_lines);
    return one ? one->name : QString();
}

QVariantList PhoneApp::phones() const
{
    QVariantList out;
    for (const Line &l : m_lines) {
        if (l.ready())
            out.append(QVariantMap{{QStringLiteral("id"), l.address}, {QStringLiteral("name"), l.name}});
    }
    return out;
}

bool PhoneApp::names() const
{
    const Line *one = line(m_phone);
    return !one || one->names;
}

void PhoneApp::setPhone(const QString &address)
{
    const Line *one = line(address);
    if (address == m_phone || !one || !one->ready())
        return;
    m_phone = address;
    emit stateChanged();
}

void PhoneApp::refresh()
{
    const int asked = ++m_askedState;
    call(QStringLiteral("State"), {}, kAskMs, [this, asked](bool ok, const QString &text) {
        // Nobody answers while Connect is off.
        if (asked == m_askedState)
            setLines(ok ? linesOf(text.toUtf8()) : QList<Line>(), ok);
    });
}

void PhoneApp::setLines(const QList<Line> &lines, bool on)
{
    if (on == m_on && lines == m_lines)
        return;
    m_on = on;
    m_lines = lines;
    const Line *one = line(m_phone);
    if (!one || !one->ready()) {
        const auto first = std::find_if(m_lines.cbegin(), m_lines.cend(), [](const Line &l) { return l.ready(); });
        m_phone = first == m_lines.cend() ? QString() : first->address;
    }
    emit stateChanged();
    // A phone that came brings its people, and one that left takes them.
    look();
}

QVariantList PhoneApp::people() const
{
    QVariantList out;
    for (const Person &p : m_people) {
        const Line *one = line(p.phone);
        out.append(QVariantMap{{QStringLiteral("name"), p.name}, {QStringLiteral("number"), p.number}, {QStringLiteral("phone"), p.phone}, {QStringLiteral("phoneName"), one ? one->name : QString()}});
    }
    return out;
}

void PhoneApp::setWords(const QString &words)
{
    const QString cut = words.left(kMaxWords);
    if (cut == m_words)
        return;
    m_words = cut;
    emit wordsChanged();
    look();
}

void PhoneApp::look()
{
    const int asked = ++m_askedPeople;
    const bool wanted = !m_words.trimmed().isEmpty() && !m_phone.isEmpty();
    if (!wanted) {
        if (m_people.isEmpty() && !m_looking)
            return;
        m_people.clear();
        m_looking = false;
        emit peopleChanged();
        return;
    }
    m_looking = true;
    emit peopleChanged();
    call(QStringLiteral("Callees"), {m_words}, kAskMs, [this, asked](bool ok, const QString &text) {
        if (asked != m_askedPeople)
            return;
        m_looking = false;
        m_people = ok ? peopleOf(text.toUtf8()) : QList<Person>();
        emit peopleChanged();
    });
}

void PhoneApp::place(const QString &number)
{
    const QString to = phone::callable(number);
    if (m_placing || to.isEmpty() || m_phone.isEmpty())
        return;
    m_placing = true;
    emit placingChanged();
    call(QStringLiteral("Call"), {m_phone, to}, kPlaceMs, [this](bool ok, const QString &) {
        m_placing = false;
        emit placingChanged();
        emit placed(ok);
    });
}

void PhoneApp::openSettings(const QString &section)
{
    if (!start(program(QStringLiteral("grassfield-settings")), {QStringLiteral("--section=") + section}))
        emit failed(tr("Settings could not be opened."));
}

} // namespace phone
