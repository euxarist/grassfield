#include "consent.h"

#include "shown.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace grassfield::passkeys {

namespace {

// More accounts than anyone reads in a list; the newest ones are first.
constexpr std::size_t kMostAccounts = 32;
constexpr qint64 kLongestAnswer = 64;

QLatin1String word(Question::Kind kind)
{
    switch (kind) {
    case Question::Kind::Create:
        return QLatin1String("create");
    case Question::Kind::Replace:
        return QLatin1String("replace");
    case Question::Kind::Exists:
        return QLatin1String("exists");
    case Question::Kind::Choose:
        return QLatin1String("choose");
    case Question::Kind::SignIn:
        break;
    }
    return QLatin1String("signin");
}

} // namespace

Consent::Consent(QString program, QObject *parent)
    : QObject(parent)
    , m_program(std::move(program))
{
}

Consent::~Consent()
{
    dismiss();
}

QByteArray Consent::toJson(const Question &question)
{
    QJsonArray accounts;
    for (std::size_t i = 0; i < std::min(question.accounts.size(), kMostAccounts); ++i)
        accounts.append(accountLine(question.accounts[i]));
    return QJsonDocument(QJsonObject{{QStringLiteral("kind"), word(question.kind)},
                                     {QStringLiteral("site"), QString::fromStdString(question.site)}, // a domain in ASCII (validSite)
                                     {QStringLiteral("accounts"), accounts}})
        .toJson(QJsonDocument::Compact);
}

std::optional<std::size_t> Consent::fromAnswer(const QByteArray &answer, std::size_t accounts)
{
    if (!answer.startsWith("yes ") || !answer.endsWith('\n'))
        return std::nullopt;
    bool number = false;
    const uint index = answer.sliced(4, answer.size() - 5).toUInt(&number);
    // A question that names no account is answered "yes 0".
    if (!number || index >= std::max<std::size_t>(1, std::min(accounts, kMostAccounts)))
        return std::nullopt;
    return index;
}

void Consent::ask(const Question &question, std::function<void(std::optional<std::size_t>)> done)
{
    dismiss();
    auto *window = new QProcess(this);
    m_window = window;
    window->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    const std::size_t accounts = question.accounts.size();
    // Its one line counts once it has ended well: a window that crashes has answered nothing.
    const auto end = [window, accounts, done = std::move(done)](bool well) {
        window->disconnect();
        window->deleteLater();
        done(well && window->bytesAvailable() <= kLongestAnswer ? fromAnswer(window->readAllStandardOutput(), accounts) : std::nullopt);
    };
    connect(window, &QProcess::finished, this, [end](int code, QProcess::ExitStatus status) { end(status == QProcess::NormalExit && code == 0); });
    connect(window, &QProcess::errorOccurred, this, [end](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            qWarning("grassfield-passkeys: the window did not start");
            end(false);
        }
    });
    window->start(m_program, QStringList());
    window->write(toJson(question));
    window->closeWriteChannel();
}

void Consent::dismiss()
{
    QProcess *window = m_window.data();
    m_window = nullptr;
    if (!window || window->state() == QProcess::NotRunning)
        return;
    window->disconnect(this);
    connect(window, &QProcess::finished, window, &QObject::deleteLater);
    window->terminate();
    QTimer::singleShot(1000, window, &QProcess::kill);
}

} // namespace grassfield::passkeys
