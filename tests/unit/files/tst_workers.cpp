// Files' worker threads (apps/files/src/workers.h; stability audit of 2026-12-30): the pool's cap (ST-F05) and the reads the
// calling thread waits for with a deadline (ST-F02, ST-F03).
#include "workers.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QMutex>
#include <QSemaphore>
#include <QThread>

#include <gtest/gtest.h>

#include <atomic>
#include <functional>
#include <memory>

namespace
{
void ensureApp()
{
    static int argc = 1;
    static char name[] = "tst_workers";
    static char *argv[] = {name, nullptr};
    if (!QCoreApplication::instance())
        new QCoreApplication(argc, argv);
    Workers::startAgainForTests();
}

bool waitFor(const std::function<bool()> &done, int ms = 20000)
{
    QDeadlineTimer deadline(ms);
    while (!done() && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
}

// What the tasks of one test share: how many run now, the most that ran at once, how many ended.
struct Counts {
    std::atomic_int now{0};
    std::atomic_int most{0};
    std::atomic_int ended{0};
    void enter()
    {
        const int n = ++now;
        int seen = most.load();
        while (n > seen && !most.compare_exchange_weak(seen, n)) {
        }
    }
    void leave()
    {
        --now;
        ++ended;
    }
};
} // namespace

TEST(WorkersPool, ABurstOfTasksRunsAFewAtOnceAndEveryOneEnds)
{
    ensureApp();
    ASSERT_TRUE(Workers::waitAll(20000, false));
    QObject context;
    auto counts = std::make_shared<Counts>();
    int told = 0;
    const int tasks = Workers::kMaxThreads * 8;
    // Each task holds its place until the gate opens: how many run and how many wait does not depend on how fast threads start.
    auto gate = std::make_shared<QSemaphore>();
    for (int i = 0; i < tasks; ++i) {
        Workers::run(
            &context,
            [counts, gate] {
                counts->enter();
                gate->acquire();
                counts->leave();
            },
            [&told] { ++told; });
    }
    EXPECT_EQ(Workers::waiting(), tasks - Workers::kMaxThreads) << "the ones past the cap wait for a place";
    EXPECT_TRUE(waitFor([&] { return counts->now.load() == Workers::kMaxThreads; })) << counts->now.load();
    gate->release(tasks);
    ASSERT_TRUE(waitFor([&] { return told == tasks; })) << "ended: " << counts->ended.load() << ", told: " << told;
    EXPECT_EQ(counts->ended.load(), tasks);
    EXPECT_LE(counts->most.load(), Workers::kMaxThreads) << "one thread a task, whatever their number (ST-F05)";
    EXPECT_GT(counts->most.load(), 1);
    EXPECT_EQ(Workers::waiting(), 0);
    EXPECT_TRUE(waitFor([] { return Workers::running() == 0; }));
}

TEST(WorkersPool, TheTasksThatWaitAreWaitedForToo)
{
    ensureApp();
    ASSERT_TRUE(Workers::waitAll(20000, false));
    auto counts = std::make_shared<Counts>();
    const int tasks = Workers::kMaxThreads * 3;
    auto gate = std::make_shared<QSemaphore>();
    for (int i = 0; i < tasks; ++i) {
        Workers::run(nullptr, [counts, gate] {
            counts->enter();
            gate->acquire();
            counts->leave();
        });
    }
    EXPECT_EQ(Workers::waiting(), tasks - Workers::kMaxThreads);
    gate->release(tasks);
    // A test's wait, as the suites use it: no event is processed, the places are handed on by the threads that end.
    EXPECT_TRUE(Workers::waitAll(20000, false));
    EXPECT_EQ(counts->ended.load(), tasks);
    EXPECT_EQ(Workers::running(), 0);
}

TEST(WorkersPool, TasksThatDoNotEndTakeNoPlaceFromTheNextOnesForLong)
{
    ensureApp();
    ASSERT_TRUE(Workers::waitAll(20000, false));
    Workers::setLongRunMsForTests(150);
    auto gate = std::make_shared<QSemaphore>();
    auto stuck = std::make_shared<std::atomic_int>(0);
    // As many reads stuck on a mount that stopped answering as the pool has places.
    for (int i = 0; i < Workers::kMaxThreads; ++i) {
        Workers::run(nullptr, [gate, stuck] {
            ++*stuck;
            gate->acquire();
        });
    }
    ASSERT_TRUE(waitFor([&] { return stuck->load() == Workers::kMaxThreads; }));
    QObject context;
    bool told = false;
    auto ranFlag = std::make_shared<std::atomic_bool>(false);
    Workers::run(&context, [ranFlag] { ranFlag->store(true); }, [&told] { told = true; });
    EXPECT_EQ(Workers::waiting(), 1) << "the pool is full of young tasks: this one waits";
    // Nothing ends, and no other task comes: the pool looks again by itself once the stuck ones are old.
    EXPECT_TRUE(waitFor([&] { return told; }, 10000)) << "a task behind stuck ones never ran";
    EXPECT_TRUE(ranFlag->load());
    gate->release(Workers::kMaxThreads);
    EXPECT_TRUE(Workers::waitAll(20000, false));
    Workers::setLongRunMsForTests(0);
}

TEST(WorkersPool, WhatWaitsWhenTheAppStopsStillRuns)
{
    ensureApp();
    ASSERT_TRUE(Workers::waitAll(20000, false));
    auto gate = std::make_shared<QSemaphore>();
    auto ended = std::make_shared<std::atomic_int>(0);
    for (int i = 0; i < Workers::kMaxThreads; ++i) {
        Workers::run(nullptr, [gate, ended] {
            gate->acquire();
            ++*ended;
        });
    }
    // A removal that is owed (a staging tree): behind the others.
    Workers::run(nullptr, [ended] { ++*ended; });
    EXPECT_EQ(Workers::waiting(), 1);
    gate->release(Workers::kMaxThreads);
    EXPECT_TRUE(Workers::waitAll(20000)); // the quit's wait: stopping() is raised
    EXPECT_TRUE(Workers::stopping());
    EXPECT_EQ(ended->load(), Workers::kMaxThreads + 1);
    // And what the quit itself starts runs at once.
    Workers::run(nullptr, [ended] { ++*ended; });
    EXPECT_EQ(Workers::waiting(), 0);
    EXPECT_TRUE(Workers::waitAll(20000));
    EXPECT_EQ(ended->load(), Workers::kMaxThreads + 2);
    Workers::startAgainForTests();
}

TEST(WorkersRead, AReadThatAnswersGivesItsValueAtOnce)
{
    ensureApp();
    const auto value = Workers::readNow<int>(QStringLiteral("/answers"), [] { return 41 + 1; });
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, 42);
    EXPECT_FALSE(Workers::unanswered(QStringLiteral("/answers")));
    // The cost of the hop, on the thread that draws: a thread made and joined, well under a frame each.
    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < 200; ++i)
        ASSERT_TRUE(Workers::within(QStringLiteral("/answers"), 5000, [] {}));
    EXPECT_LT(clock.elapsed(), 4000);
    EXPECT_TRUE(Workers::waitAll(20000, false));
}

TEST(WorkersRead, AFolderThatDoesNotAnswerCostsTheWaitOnceAndNeverHoldsTheCaller)
{
    ensureApp();
    auto gate = std::make_shared<QSemaphore>();
    auto reads = std::make_shared<std::atomic_int>(0);
    const QString dead = QStringLiteral("/dead/share");
    QElapsedTimer clock;
    clock.start();
    // The system call that never returns (a network folder gone): the caller has its thread back after the wait.
    const auto first = Workers::readNow<int>(dead, [gate, reads] {
        ++*reads;
        gate->acquire();
        return 7;
    }, 100);
    EXPECT_FALSE(first.has_value());
    EXPECT_GE(clock.elapsed(), 100);
    EXPECT_LT(clock.elapsed(), 3000);
    EXPECT_TRUE(Workers::unanswered(dead));
    // Asked again: refused at once, and no second thread is left on the same folder.
    clock.restart();
    EXPECT_FALSE(Workers::within(dead, 5000, [reads] { ++*reads; }));
    EXPECT_LT(clock.elapsed(), 50);
    EXPECT_EQ(reads->load(), 1);
    // Another folder answers as ever.
    EXPECT_EQ(Workers::readNow<int>(QStringLiteral("/alive"), [] { return 3; }).value_or(-1), 3);
    // The folder answers again (the share is back): the mark goes with the read that was stuck.
    gate->release();
    ASSERT_TRUE(waitFor([&] { return !Workers::unanswered(dead); }));
    EXPECT_EQ(Workers::readNow<int>(dead, [] { return 9; }).value_or(-1), 9);
    EXPECT_TRUE(Workers::waitAll(20000, false));
}

TEST(WorkersRead, UnansweredReadsDoNotPileUpThreads)
{
    ensureApp();
    auto gate = std::make_shared<QSemaphore>();
    auto reads = std::make_shared<std::atomic_int>(0);
    for (int i = 0; i < Workers::kMostUnanswered + 5; ++i) {
        Workers::within(QStringLiteral("/dead/%1").arg(i), 1, [gate, reads] {
            ++*reads;
            gate->acquire();
        });
    }
    EXPECT_EQ(Workers::lateReads(), Workers::kMostUnanswered);
    ASSERT_TRUE(waitFor([&] { return reads->load() == Workers::kMostUnanswered; }));
    EXPECT_FALSE(Workers::within(QStringLiteral("/alive"), 1000, [] {})) << "with that many left unanswered nothing more is read on the caller's time";
    gate->release(Workers::kMostUnanswered + 5);
    ASSERT_TRUE(waitFor([] { return Workers::lateReads() == 0; }));
    EXPECT_TRUE(Workers::within(QStringLiteral("/alive"), 5000, [] {}));
    EXPECT_TRUE(Workers::waitAll(20000, false));
}

TEST(WorkersAnswer, AQuickReadGoesOnBeforeTheCallReturns)
{
    ensureApp();
    QObject context;
    auto value = std::make_shared<int>(0);
    int told = 0;
    bool answered = false;
    Workers::answer(&context, QStringLiteral("/quick"), [value] { *value = 5; }, [&](bool ok) {
        ++told;
        answered = ok;
    });
    EXPECT_EQ(told, 1) << "as immediate as the read on the caller's thread was";
    EXPECT_TRUE(answered);
    EXPECT_EQ(*value, 5);
    waitFor([] { return false; }, 100);
    EXPECT_EQ(told, 1) << "once";
    EXPECT_TRUE(Workers::waitAll(20000, false));
}

TEST(WorkersAnswer, ASlowReadGoesOnWhenItEnds)
{
    ensureApp();
    QObject context;
    auto gate = std::make_shared<QSemaphore>();
    auto value = std::make_shared<int>(0);
    int told = 0;
    bool answered = false;
    QElapsedTimer clock;
    clock.start();
    Workers::answer(&context, QStringLiteral("/slow"), [gate, value] {
        gate->acquire();
        *value = 6;
    }, [&](bool ok) {
        ++told;
        answered = ok;
    });
    EXPECT_LT(clock.elapsed(), Workers::kQuickMs + 2000) << "the caller has its thread back";
    EXPECT_EQ(told, 0);
    // Slow is not unanswered: another operation on the same folder asks for itself, and is answered.
    EXPECT_FALSE(Workers::unanswered(QStringLiteral("/slow")));
    EXPECT_EQ(Workers::lateReads(), 1);
    int second = 0;
    bool secondAnswered = false;
    Workers::answer(&context, QStringLiteral("/slow"), [] {}, [&](bool ok) {
        ++second;
        secondAnswered = ok;
    }, 5000);
    EXPECT_EQ(second, 1);
    EXPECT_TRUE(secondAnswered);
    gate->release();
    ASSERT_TRUE(waitFor([&] { return told == 1; }));
    EXPECT_TRUE(answered);
    EXPECT_EQ(*value, 6);
    EXPECT_FALSE(Workers::unanswered(QStringLiteral("/slow")));
    ASSERT_TRUE(waitFor([] { return Workers::lateReads() == 0; }));
    EXPECT_TRUE(Workers::waitAll(20000, false));
}

TEST(WorkersAnswer, AReadThatNeverEndsIsToldOnceAndItsLateAnswerDropped)
{
    ensureApp();
    QObject context;
    auto gate = std::make_shared<QSemaphore>();
    int told = 0;
    bool answered = true;
    Workers::answer(&context, QStringLiteral("/never"), [gate] { gate->acquire(); }, [&](bool ok) {
        ++told;
        answered = ok;
    });
    EXPECT_EQ(told, 0);
    ASSERT_TRUE(waitFor([&] { return told == 1; }, Workers::kAnswerMs + 5000)) << "the deadline says so";
    EXPECT_FALSE(answered);
    // From then on the folder is not asked again: said at once, and no thread is left on it.
    EXPECT_TRUE(Workers::unanswered(QStringLiteral("/never")));
    int again = 0;
    bool againAnswered = true;
    Workers::answer(&context, QStringLiteral("/never"), [] {}, [&](bool ok) {
        ++again;
        againAnswered = ok;
    });
    EXPECT_EQ(again, 1);
    EXPECT_FALSE(againAnswered);
    gate->release();
    ASSERT_TRUE(waitFor([] { return !Workers::unanswered(QStringLiteral("/never")); }));
    waitFor([] { return false; }, 100);
    EXPECT_EQ(told, 1) << "the operation that was refused does not start after all";
    EXPECT_TRUE(Workers::waitAll(20000, false));
}

TEST(WorkersAnswer, NothingRunsOnceTheContextIsGone)
{
    ensureApp();
    auto gate = std::make_shared<QSemaphore>();
    int told = 0;
    {
        QObject context;
        Workers::answer(&context, QStringLiteral("/gone"), [gate] { gate->acquire(); }, [&](bool) { ++told; });
    }
    gate->release();
    ASSERT_TRUE(waitFor([] { return Workers::lateReads() == 0; }));
    waitFor([] { return false; }, 100);
    EXPECT_EQ(told, 0);
    EXPECT_TRUE(Workers::waitAll(20000, false));
}
