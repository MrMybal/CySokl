// CySokl - ThreadRegression.cpp
// Mutex, ConditionVariable, Thread, thisThread and the two clocks.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "TestHarness.h"

#include "cysokl/containers/Vector.h"
#include "cysokl/thread/Mutex.h"
#include "cysokl/thread/Thread.h"
#include "cysokl/time/Clock.h"

#include <atomic>

using namespace cysokl;

namespace {

/// A mutex used before main: it must already work (constant initialisation).
Mutex gEarlyMutex;
const bool gEarlyLockWorked = [] {
    gEarlyMutex.lock();
    gEarlyMutex.unlock();
    return true;
}();

} // namespace

CYSOKL_TEST(Mutex_ExcludesThreads) {
    CHECK(gEarlyLockWorked);
    Mutex mutex;
    // A counter that is deliberately not atomic: only the mutex keeps it right.
    u64 counter = 0;
    constexpr u32 kThreads = 8;
    constexpr u32 kIterations = 50000;
    Thread threads[kThreads];
    for (Thread& thread : threads) {
        CHECK(thread.start([&] {
            for (u32 i = 0; i < kIterations; ++i) {
                const LockGuard<Mutex> lock(mutex);
                ++counter;
            }
        }).ok());
    }
    for (Thread& thread : threads) {
        thread.join();
    }
    CHECK_EQ(counter, u64(kThreads) * kIterations);
}

CYSOKL_TEST(Mutex_TryLock) {
    Mutex mutex;
    CHECK(mutex.tryLock());
    // Held here: another thread cannot take it, and does not block trying.
    bool takenElsewhere = true;
    Thread other;
    CHECK(other.start([&] {
        takenElsewhere = mutex.tryLock();
        if (takenElsewhere) {
            mutex.unlock();
        }
    }).ok());
    other.join();
    CHECK(!takenElsewhere);
    mutex.unlock();
    CHECK(mutex.try_lock()); // free again
    mutex.unlock();
}

CYSOKL_TEST(ConditionVariable_HandsWorkOver) {
    Mutex mutex;
    ConditionVariable changed;
    int turn = 0; // 0: producer's turn, 1: consumer's turn
    int produced = 0;
    int consumed = 0;
    constexpr int kRounds = 2000;

    Thread consumer;
    CHECK(consumer.start([&] {
        for (int i = 0; i < kRounds; ++i) {
            const LockGuard<Mutex> lock(mutex);
            while (turn != 1) {
                changed.wait(mutex);
            }
            consumed += produced;
            turn = 0;
            changed.notifyAll();
        }
    }).ok());
    for (int i = 1; i <= kRounds; ++i) {
        const LockGuard<Mutex> lock(mutex);
        while (turn != 0) {
            changed.wait(mutex);
        }
        produced = i;
        turn = 1;
        changed.notifyAll();
    }
    consumer.join();
    CHECK_EQ(consumed, kRounds * (kRounds + 1) / 2); // every value was seen exactly once
}

CYSOKL_TEST(ConditionVariable_WaitForTimesOut) {
    Mutex mutex;
    ConditionVariable never;
    const u64 start = monotonicNanoseconds();
    bool notified = true;
    {
        const LockGuard<Mutex> lock(mutex);
        // Nobody notifies: only the time limit can end the wait (or a spurious wake-up, retried).
        const u64 deadline = start + 30 * kNanosecondsPerMillisecond;
        for (u64 now = start; now < deadline; now = monotonicNanoseconds()) {
            notified = never.waitFor(mutex, deadline - now);
            if (!notified) {
                break;
            }
        }
    }
    const u64 elapsed = monotonicNanoseconds() - start;
    CHECK(!notified);
    CHECK(elapsed >= 29 * kNanosecondsPerMillisecond);
    CHECK(elapsed < 5 * kNanosecondsPerSecond);

    // A notification that arrives in time is reported as one.
    bool ready = false;
    bool woken = false;
    Thread notifier;
    CHECK(notifier.start([&] {
        thisThread::sleepFor(5 * kNanosecondsPerMillisecond);
        const LockGuard<Mutex> lock(mutex);
        ready = true;
        never.notifyOne();
    }).ok());
    {
        const LockGuard<Mutex> lock(mutex);
        while (!ready) {
            woken = never.waitFor(mutex, 10 * kNanosecondsPerSecond) || woken;
        }
    }
    notifier.join();
    CHECK(ready);
    CHECK(woken);
}

CYSOKL_TEST(Thread_StartJoinAndIdentity) {
    Thread thread;
    CHECK(!thread.joinable());
    CHECK_EQ(thread.id(), u64(0));
    thread.join(); // nothing started: harmless

    std::atomic<u64> seenInside{0};
    std::atomic<bool> ran{false};
    CHECK(thread.start([&] {
        seenInside.store(thisThread::id());
        ran.store(true);
    }, {.name = "CySokl test thread with a name longer than sixty-three bytes, cut as documented"}).ok());
    CHECK(thread.joinable());
    const u64 identifier = thread.id();
    CHECK(identifier != 0);
    CHECK(thread.start([] {}).code() == ErrorCode::InvalidState); // one thread per object
    thread.join();
    CHECK(ran.load());
    CHECK_EQ(seenInside.load(), identifier);
    CHECK(seenInside.load() != thisThread::id());
    CHECK(!thread.joinable());
    thread.join(); // twice: harmless

    // The same object can run another thread after the first one ended.
    std::atomic<int> second{0};
    CHECK(thread.start([&] { second.store(7); }).ok());
    thread.join();
    CHECK_EQ(second.load(), 7);

    CHECK(thread.start(Thread::Entry()).code() == ErrorCode::InvalidArgument); // nothing to run
    CHECK(!thread.joinable());
}

CYSOKL_TEST(Thread_MoveAndDestructorJoin) {
    std::atomic<int> finished{0};
    {
        Thread first;
        CHECK(first.start([&] {
            thisThread::sleepFor(2 * kNanosecondsPerMillisecond);
            finished.fetch_add(1);
        }).ok());
        Thread second(std::move(first));
        CHECK(!first.joinable());
        CHECK(second.joinable());
        Thread third;
        third = std::move(second);
        CHECK(third.joinable() && !second.joinable());
        // `third` goes out of scope still running: its destructor waits for it.
    }
    CHECK_EQ(finished.load(), 1);

    Vector<Thread> pool;
    for (int i = 0; i < 16; ++i) {
        pool.emplace_back();
        CHECK(pool.back().start([&] { finished.fetch_add(1); }).ok());
    }
    pool.clear(); // joins all sixteen
    CHECK_EQ(finished.load(), 17);
}

CYSOKL_TEST(ThisThread_YieldSleepName) {
    thisThread::yield();
    thisThread::setName("CySokl main test");
    thisThread::setName(nullptr); // tolerated
    const u64 before = monotonicNanoseconds();
    thisThread::sleepFor(20 * kNanosecondsPerMillisecond);
    const u64 slept = monotonicNanoseconds() - before;
    CHECK(slept >= 19 * kNanosecondsPerMillisecond); // never shorter than asked
    CHECK(slept < 5 * kNanosecondsPerSecond);
    thisThread::sleepFor(0);
}

CYSOKL_TEST(Clock_MonotonicNeverGoesBack) {
    u64 previous = monotonicNanoseconds();
    u64 distinct = 0;
    for (int i = 0; i < 200000; ++i) {
        const u64 now = monotonicNanoseconds();
        CHECK(now >= previous);
        distinct += now != previous ? 1u : 0u;
        previous = now;
    }
    CHECK(distinct > 100); // finer than a millisecond: the loop takes a few of those at most
}

CYSOKL_TEST(Clock_SystemIsACalendarClock) {
    const i64 now = systemNanoseconds();
    const i64 year2024 = 1704067200LL * static_cast<i64>(kNanosecondsPerSecond);
    const i64 year2100 = 4102444800LL * static_cast<i64>(kNanosecondsPerSecond);
    CHECK(now > year2024);
    CHECK(now < year2100);
    // Both clocks advance at the same pace over a short sleep.
    const u64 monotonicBefore = monotonicNanoseconds();
    thisThread::sleepFor(30 * kNanosecondsPerMillisecond);
    const i64 systemElapsed = systemNanoseconds() - now;
    const i64 monotonicElapsed = static_cast<i64>(monotonicNanoseconds() - monotonicBefore);
    CHECK(systemElapsed >= 25 * static_cast<i64>(kNanosecondsPerMillisecond));
    const i64 difference = systemElapsed > monotonicElapsed ? systemElapsed - monotonicElapsed : monotonicElapsed - systemElapsed;
    CHECK(difference < 20 * static_cast<i64>(kNanosecondsPerMillisecond));
}

int main(int argc, char** argv) { return cysokl::test::runAll("thread", argc, argv); }
