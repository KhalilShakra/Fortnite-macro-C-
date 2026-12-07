#pragma once
#include "Common.h"
#include "MacroConfig.h"
#include "InputHandler.h"
#include <chrono>
#include <condition_variable>

// Equivalent of C# MacroState enum
enum class MacroState {
    Idle,
    Triggered,
    Holding,
    Releasing
};

// Equivalent of C# TaskCompletionSource<bool> with shared_future semantics.
// Non-copyable; always managed via shared_ptr.
struct ReleaseSignal {
    std::promise<bool>       _prom;
    std::shared_future<bool> _fut;
    std::atomic<bool>        _set{ false };

    ReleaseSignal();
    ReleaseSignal(const ReleaseSignal&) = delete;
    ReleaseSignal& operator=(const ReleaseSignal&) = delete;

    // Equivalent of C# TaskCompletionSource<bool>.TrySetResult(bool)
    bool TrySetResult(bool value);

    // Equivalent of C# await Task.WhenAny(this.Task, Task.Delay(timeout))
    // Returns true if the signal fired within the timeout (equivalent: winner == releaseSignal.Task).
    bool WaitFor(std::chrono::milliseconds timeout) const;

    void Wait() const;
};

// Equivalent of C# MacroEngine (sealed).
class MacroEngine {
public:
    MacroEngine(InputHandler&                          input,
                std::function<MacroConfig()>           getConfig,
                std::function<void(const std::string&)> log,
                std::function<void(MacroState)>        stateChanged = nullptr);

    ~MacroEngine();

    MacroEngine(const MacroEngine&) = delete;
    MacroEngine& operator=(const MacroEngine&) = delete;

    // Equivalent of C# OnActivationKeyDown()
    void OnActivationKeyDown();

    // Equivalent of C# OnActivationKeyUp()
    void OnActivationKeyUp();

    // Equivalent of C# GetState()
    MacroState GetState();

private:
    static constexpr int MaxPendingActivations   = 1;
    static constexpr int VerificationFrameWaitMs = 8;
    static constexpr int VerificationTolerance   = 8;

    InputHandler&                           _input;
    std::function<MacroConfig()>            _getConfig;
    std::function<void(const std::string&)> _log;
    std::function<void(MacroState)>         _stateChanged;

    std::mutex                          _sync;
    std::shared_ptr<ReleaseSignal>      _releaseSignal;
    std::shared_ptr<CancellationSource> _deferredStartCts;
    std::shared_ptr<CancellationSource> _releaseDebounceCts;

    bool      _isExecuting           = false;
    bool      _isPhysicalDown        = false;
    bool      _isActivationPressed   = false;
    int       _pendingActivationCount = 0;
    long long _pressStartTicks       = 0;
    long long _lastPhysicalDownTicks = 0;
    long long _lastActivationTicks   = 0;
    MacroState _state                = MacroState::Idle;

    // Persistent worker thread — replaces per-press std::thread() spawn.
    // RunSequence executions are dispatched onto this thread via _workCv.
    // _shutdown / _hasWork / _pendingConfig / _pendingReleaseSignal are all
    // guarded by _sync; the cv predicate reads them while holding the lock.
    std::thread                    _worker;
    std::condition_variable        _workCv;
    bool                           _shutdown = false;
    bool                           _hasWork  = false;
    MacroConfig                    _pendingConfig;
    std::shared_ptr<ReleaseSignal> _pendingReleaseSignal;

    void WorkerLoop();

    // Equivalent of C# ScheduleDeferredStart(int)
    void ScheduleDeferredStart(int delayMs);

    // Equivalent of C# TryStartExecutionUnsafe — must be called under _sync lock
    bool TryStartExecutionUnsafe(long long nowTicks, std::shared_ptr<ReleaseSignal>& releaseSignal);

    // Equivalent of C# RunSequenceAsync — runs on a detached background thread
    void RunSequence(MacroConfig config, std::shared_ptr<ReleaseSignal> rs);

    // Equivalent of C# ExecuteTapMacroAsync
    void ExecuteTapMacro(const MacroConfig& config);

    // Equivalent of C# ExecuteReleaseAndConfirmAsync
    void ExecuteReleaseAndConfirm(const MacroConfig& config, bool heldKeyDown);

    // Equivalent of C# SendPostEditSwitchAsync
    void SendPostEditSwitch(const MacroConfig& config);

    // Sends EditPressCount edit-key presses separated by EditPressGapMs.
    // The outer verify-retry loop reruns the whole sequence on verification
    // failure (when EnableEditVerification is set). Returns the final
    // verification result and the number of retries consumed.
    struct EditConfirmResult { bool verified; int retries; };
    EditConfirmResult SendEditConfirmSequence(const MacroConfig& config);

    // Equivalent of C# IsActivationPressed()
    bool IsActivationPressed();

    // Equivalent of C# SetState / SetStateUnsafe
    void SetState(MacroState newState);
    void SetStateUnsafe(MacroState newState);

    // Equivalent of C# GetPressDurationMilliseconds()
    int GetPressDurationMilliseconds();

    // Equivalent of C# TryParseExpectedColor
    bool TryParseExpectedColor(const MacroConfig& config, COLORREF& outColor);
};
