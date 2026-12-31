// The window that asks (docs/specs/passkeys.md; ADR-0117), a program of its own started for each question: nothing of Qt Quick stays in
// memory between two sign-ins, and what draws a site's words never holds a key. It gets the question on its standard input and answers
// in one line.
#pragma once

#include "authenticator.h"

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>

namespace grassfield::passkeys {

class Consent : public QObject
{
    Q_OBJECT

public:
    explicit Consent(QString program, QObject *parent = nullptr);
    ~Consent() override;

    void ask(const Question &question, std::function<void(std::optional<std::size_t>)> done);
    void dismiss();

    static QByteArray toJson(const Question &question);
    // The index of the account, for an answer that is exactly one of ours.
    static std::optional<std::size_t> fromAnswer(const QByteArray &answer, std::size_t accounts);

private:
    QString m_program;
    QPointer<QProcess> m_window;
};

} // namespace grassfield::passkeys
