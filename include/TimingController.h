#pragma once
#include "Common.h"

// Equivalent of C# TimingController static class.
// Uses a hybrid sleep+spin strategy identical to the C# version.
namespace TimingController {
    // Equivalent of C# TimingController.DelayAsync(int, int, CancellationToken).
    // Blocking (runs on the calling thread); callers must be on a background thread.
    void DelayMs(int milliseconds,
                 std::shared_ptr<std::atomic<bool>> cancelToken = nullptr,
                 int fineTuneMicroseconds = 0);
}
