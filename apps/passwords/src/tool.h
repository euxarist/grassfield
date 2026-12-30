// A program of the system that answers a question and ends: named by its whole path, with a bound on what it says and on how long it takes.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>

#include <functional>
#include <optional>

namespace passwords {

constexpr int kMaxAnswer = 1024 * 1024;

// `done(exit code, what it printed)`, once and later, on the main loop; -1: it did not start, was too slow, said too much, or fell. Nothing when `owner`
// went. No argument is ever a name or a password: every program of the session can read them. `input` is what it reads, when there is something: it may hold
// a key, so what comes back is overwritten once it has served, and what the program says of its troubles goes nowhere.
void runTool(QObject *owner, const QString &program, const QStringList &arguments, int ms, std::function<void(int, const QByteArray &)> done,
             const std::optional<QByteArray> &input = std::nullopt);

} // namespace passwords
