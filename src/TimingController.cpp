#include "TimingController.h"
#include <chrono>

// ---------------------------------------------------------------------------
// Equivalent of C# TimingController.DelayAsync.
//
// Strategy (mirrors C# exactly):
//   1. If ms > 2, sleep for (ms-1) milliseconds to cover most of the budget.
//      The C# version uses Task.Delay(ms-1, ct) which is interruptible;
//      here we sleep in 1 ms chunks and check the cancel token each iteration.
//   2. Spin-wait the remaining fraction with Thread.SpinWait(24) per iteration,
//      checking the cancel token on every cycle.
// ---------------------------------------------------------------------------

namespace TimingController {

void DelayMs(int milliseconds,
             std::shared_ptr<std::atomic<bool>> cancelToken,
             int fineTuneMicroseconds) {

    if (milliseconds <= 0 && fineTuneMicroseconds <= 0)
        return;

    // Build target duration in microseconds (matches C# TimeSpan arithmetic)
    long long targetUs = static_cast<long long>(std::max(0, milliseconds)) * 1000LL;
    if (fineTuneMicroseconds > 0)
        targetUs += static_cast<long long>(fineTuneMicroseconds);

    using Clock = std::chrono::high_resolution_clock;
    const auto start = Clock::now();

    // Phase 1: sleep most of the budget in 1 ms slices (cancellable)
    if (milliseconds > 2) {
        const auto sleepEnd = start + std::chrono::milliseconds(milliseconds - 1);
        while (Clock::now() < sleepEnd) {
            if (cancelToken && cancelToken->load(std::memory_order_relaxed))
                throw OperationCanceledException{};
            Sleep(1);
        }
    }

    // Phase 2: spin-wait for precision — equivalent of Thread.SpinWait(24) per loop
    while (true) {
        if (cancelToken && cancelToken->load(std::memory_order_relaxed))
            throw OperationCanceledException{};

        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                                 Clock::now() - start).count();
        if (elapsed >= targetUs)
            break;

        // Thread.SpinWait(24) — 24 pause/yield instructions
        for (int i = 0; i < 24; i++)
            YieldProcessor();
    }
}

} // namespace TimingController
