#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <stdexcept>
#include <string>
#include <memory>
#include <atomic>
#include <mutex>
#include <thread>
#include <future>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cassert>

// Equivalent of C# OperationCanceledException
struct OperationCanceledException : std::exception {
    const char* what() const noexcept override { return "Operation was cancelled."; }
};

// Equivalent of C# CancellationTokenSource
struct CancellationSource {
    std::shared_ptr<std::atomic<bool>> token;
    CancellationSource() : token(std::make_shared<std::atomic<bool>>(false)) {}
    void Cancel() { token->store(true, std::memory_order_relaxed); }
    bool IsCancelled() const { return token->load(std::memory_order_relaxed); }
};

// Equivalent of C# Stopwatch.GetTimestamp()
inline long long GetTimestamp() {
    LARGE_INTEGER li;
    QueryPerformanceCounter(&li);
    return li.QuadPart;
}

// Equivalent of C# Stopwatch.Frequency
inline long long GetPerfFrequency() {
    static const long long freq = []() {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f.QuadPart;
    }();
    return freq;
}
