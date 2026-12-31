// Each account is read in a process of its own (ADR-0113, section 6): what a calendar holds is written by others, and one that takes all the
// time or the memory there is stops its own reader and no other. The process is this program again, with one of the two verbs that nobody
// else uses; it finds what it needs in the state and in the Vault, so nothing secret goes from one to the other.
#pragma once

#include <QJsonObject>
#include <QProcess>
#include <QStringList>

#include <memory>
#include <optional>

namespace grassfield::agenda::child {

// Nothing when no process could be started. It ends with this one.
std::unique_ptr<QProcess> start(const QStringList &arguments);
// What it answered; nothing when it was stopped, by its limits or after `milliseconds`.
std::optional<QJsonObject> answerOf(QProcess *child, int milliseconds);

} // namespace grassfield::agenda::child
