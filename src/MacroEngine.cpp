#include "MacroEngine.h"
#include "TimingController.h"
#include "Utils.h"
#include <chrono>
#include <algorithm>

// ---------------------------------------------------------------------------
// ReleaseSignal — equivalent of C# TaskCompletionSource<bool>
// ---------------------------------------------------------------------------

ReleaseSignal::ReleaseSignal()
    : _fut(_prom.get_future().share())
{}

bool ReleaseSignal::TrySetResult(bool value) {
    bool expected = false;
    if (_set.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        _prom.set_value(value);
        return true;
    }
    return false;
}

bool ReleaseSignal::WaitFor(std::chrono::milliseconds timeout) const {
    return _fut.wait_for(timeout) == std::future_status::ready;
}

void ReleaseSignal::Wait() const {
    _fut.wait();
}

// ---------------------------------------------------------------------------
// MacroEngine
// ---------------------------------------------------------------------------

MacroEngine::MacroEngine(InputHandler&                           input,
                         std::function<MacroConfig()>            getConfig,
                         std::function<void(const std::string&)> log,
                         std::function<void(MacroState)>         stateChanged)
    : _input(input)
    , _getConfig(std::move(getConfig))
    , _log(std::move(log))
    , _stateChanged(std::move(stateChanged))
{
    // Start the persistent worker. From this point until ~MacroEngine, every
    // activation dispatches onto this thread via _workCv.notify_one() —
    // no per-press std::thread allocation, ~100µs saved per press, and
    // predictable scheduling under system load.
    _worker = std::thread([this]() { WorkerLoop(); });
}

// ---------------------------------------------------------------------------
// Destructor — clean shutdown of the worker.
//
// Order matters:
//   1. Set _shutdown under _sync so the worker observes it consistently.
//   2. Force-release any in-flight RunSequence's hold loop by signalling
//      _releaseSignal and clearing _isActivationPressed. Without this, the
//      worker could be parked in WaitFor(SanityWakeMs) for up to 2 seconds.
//   3. notify_all wakes the worker whether it is waiting for work or
//      finishing a run.
//   4. join blocks until the worker exits its loop.
// ---------------------------------------------------------------------------
MacroEngine::~MacroEngine() {
    {
        std::lock_guard<std::mutex> lk(_sync);
        _shutdown            = true;
        _isActivationPressed = false;
        if (_releaseSignal)
            _releaseSignal->TrySetResult(true);
    }
    _workCv.notify_all();
    if (_worker.joinable())
        _worker.join();
}

// ---------------------------------------------------------------------------
// WorkerLoop — runs for the lifetime of the engine.
//
// Each iteration: park on _workCv until a press posts work or shutdown is
// requested, then run the macro sequence outside the lock. RunSequence
// itself takes _sync internally as needed.
// ---------------------------------------------------------------------------
void MacroEngine::WorkerLoop() {
    while (true) {
        MacroConfig                    cfg;
        std::shared_ptr<ReleaseSignal> rs;
        {
            std::unique_lock<std::mutex> lk(_sync);
            _workCv.wait(lk, [this]{ return _hasWork || _shutdown; });
            if (_shutdown && !_hasWork)
                return;
            cfg = std::move(_pendingConfig);
            rs  = std::move(_pendingReleaseSignal);
            _hasWork = false;
        }
        RunSequence(std::move(cfg), std::move(rs));
    }
}

// ---------------------------------------------------------------------------
// Equivalent of C# OnActivationKeyDown()
// ---------------------------------------------------------------------------
void MacroEngine::OnActivationKeyDown() {
    MacroConfig config;
    std::shared_ptr<ReleaseSignal> releaseSignal;
    bool shouldStartNow  = false;

    {
        std::lock_guard<std::mutex> lk(_sync);

        if (_isPhysicalDown)
            return;

        _isPhysicalDown = true;

        if (_releaseDebounceCts) {
            _releaseDebounceCts->Cancel();
            _releaseDebounceCts = nullptr;
        }

        const long long nowTicks = GetTimestamp();
        config = _getConfig();

        if (!config.MacroEnabled)
            return;

        // Fast-press debounce — drop events that arrive impossibly fast
        const int debounceMs = std::max(0, config.FastPressDebounceMs);
        const long long fastDebounceTicks =
            static_cast<long long>(debounceMs * GetPerfFrequency() / 1000.0);
        if (fastDebounceTicks > 0 && _lastPhysicalDownTicks != 0
            && nowTicks - _lastPhysicalDownTicks < fastDebounceTicks)
            return;

        _lastPhysicalDownTicks = nowTicks;
        _pressStartTicks       = nowTicks;

        if (_isExecuting) {
            // Drop, don't queue. A queued activation would fire AFTER the current
            // run + cooldown — felt by the user as a random delayed "ghost" edit.
            // The user has long since moved on; honouring a stale press is wrong.
            if (config.DebugMode)
                _log("Dropped: macro already executing.");
            return;
        }

        if (config.AntiSpamEnabled && config.MinIntervalMs > 0) {
            const long long minIntervalTicks =
                static_cast<long long>(config.MinIntervalMs * GetPerfFrequency() / 1000.0);
            const long long elapsedTicks = nowTicks - _lastActivationTicks;
            if (elapsedTicks < minIntervalTicks) {
                if (config.DebugMode)
                    _log("Dropped: within MinInterval ("
                         + std::to_string(config.MinIntervalMs) + "ms).");
                return;
            }
        }

        shouldStartNow = TryStartExecutionUnsafe(nowTicks, releaseSignal);

        // Post the work to the persistent worker while still holding _sync —
        // this keeps the (start-execution, post-work) pair atomic with the
        // _isExecuting check above, so a second press cannot race past
        // TryStartExecutionUnsafe and clobber _pendingConfig.
        if (shouldStartNow) {
            _pendingConfig        = std::move(config);
            _pendingReleaseSignal = releaseSignal;
            _hasWork              = true;
        }
    }

    // notify_one is cheap (a few µs) and the worker is always parked on
    // _workCv when idle — no thread creation, no kernel allocation.
    if (shouldStartNow)
        _workCv.notify_one();
}

// ---------------------------------------------------------------------------
// Equivalent of C# OnActivationKeyUp()
// ---------------------------------------------------------------------------
void MacroEngine::OnActivationKeyUp() {
    std::shared_ptr<ReleaseSignal> releaseSignal;
    std::shared_ptr<std::atomic<bool>> debounceToken;
    int  keyUpDebounceMs          = 0;
    bool scheduleDebouncedRelease = false;

    {
        std::lock_guard<std::mutex> lk(_sync);

        _isPhysicalDown         = false;
        _pendingActivationCount = 0;

        if (!_isExecuting) {
            _isActivationPressed = false;
            releaseSignal        = _releaseSignal;
        } else {
            keyUpDebounceMs = std::max(0, _getConfig().KeyUpDebounceMs);
            if (keyUpDebounceMs == 0) {
                _isActivationPressed = false;
                releaseSignal        = _releaseSignal;
            } else {
                if (_releaseDebounceCts)
                    _releaseDebounceCts->Cancel();
                _releaseDebounceCts = std::make_shared<CancellationSource>();
                debounceToken       = _releaseDebounceCts->token;
                scheduleDebouncedRelease = true;
            }
        }
    }

    if (releaseSignal)
        releaseSignal->TrySetResult(true);

    if (!scheduleDebouncedRelease)
        return;

    // Equivalent of C# Task.Run(async () => { ... }, token)
    std::thread([this, keyUpDebounceMs, debounceToken]() {
        try {
            TimingController::DelayMs(keyUpDebounceMs, debounceToken);

            std::shared_ptr<ReleaseSignal>      pendingSignal;
            std::shared_ptr<CancellationSource> toDispose;
            {
                std::lock_guard<std::mutex> lk(_sync);
                if (debounceToken->load(std::memory_order_relaxed) || _isPhysicalDown)
                    return;

                _isActivationPressed = false;
                pendingSignal        = _releaseSignal;
                toDispose            = _releaseDebounceCts;
                _releaseDebounceCts  = nullptr;
            }

            toDispose.reset();  // dispose equivalent
            if (pendingSignal)
                pendingSignal->TrySetResult(true);

        } catch (const OperationCanceledException&) {
            // Key returned to pressed state before debounce elapsed.
        }
    }).detach();
}

// ---------------------------------------------------------------------------
// Equivalent of C# ScheduleDeferredStart(int)
// ---------------------------------------------------------------------------
void MacroEngine::ScheduleDeferredStart(int delayMs) {
    std::shared_ptr<std::atomic<bool>> cancelToken;
    {
        std::lock_guard<std::mutex> lk(_sync);
        if (_deferredStartCts)
            _deferredStartCts->Cancel();
        _deferredStartCts = std::make_shared<CancellationSource>();
        cancelToken       = _deferredStartCts->token;
    }

    std::thread([this, delayMs, cancelToken]() {
        try {
            TimingController::DelayMs(delayMs, cancelToken);

            std::shared_ptr<ReleaseSignal>      releaseSignal;
            std::shared_ptr<CancellationSource> toDispose;
            MacroConfig config;
            bool shouldStart = false;

            {
                std::lock_guard<std::mutex> lk(_sync);
                if (cancelToken->load(std::memory_order_relaxed))
                    return;

                config = _getConfig();
                if (!config.MacroEnabled || _isExecuting)
                    return;

                const long long nowTicks = GetTimestamp();
                if (config.AntiSpamEnabled) {
                    const long long minIntervalTicks =
                        static_cast<long long>(config.MinIntervalMs * GetPerfFrequency() / 1000.0);
                    if (nowTicks - _lastActivationTicks < minIntervalTicks)
                        return;
                }

                shouldStart  = TryStartExecutionUnsafe(nowTicks, releaseSignal);
                toDispose    = _deferredStartCts;
                _deferredStartCts = nullptr;

                // Key was released while waiting — signal immediate release so
                // RunSequence treats this as a tap (matches C# comment).
                if (shouldStart && !_isPhysicalDown) {
                    _isActivationPressed = false;
                    if (releaseSignal)
                        releaseSignal->TrySetResult(true);
                }
            }

            toDispose.reset();

            if (shouldStart && releaseSignal) {
                std::thread([this, cfg = std::move(config), rs = std::move(releaseSignal)]() mutable {
                    RunSequence(std::move(cfg), std::move(rs));
                }).detach();
            }

        } catch (const OperationCanceledException&) {
            // Cancelled because key was released before deferred trigger.
        }
    }).detach();
}

// ---------------------------------------------------------------------------
// Equivalent of C# TryStartExecutionUnsafe — must be called under _sync lock
// ---------------------------------------------------------------------------
bool MacroEngine::TryStartExecutionUnsafe(long long /*nowTicks*/,
                                          std::shared_ptr<ReleaseSignal>& releaseSignal) {
    releaseSignal = nullptr;
    if (_isExecuting)
        return false;

    _isActivationPressed    = true;
    _isExecuting            = true;
    _pendingActivationCount = 0;   // discard any stale queue; fresh start
    _releaseSignal          = std::make_shared<ReleaseSignal>();
    releaseSignal           = _releaseSignal;
    SetStateUnsafe(MacroState::Triggered);
    return true;
}

// ---------------------------------------------------------------------------
// ScopeExit helper — used to implement C# try/finally semantics
// ---------------------------------------------------------------------------
struct ScopeExit {
    std::function<void()> fn;
    explicit ScopeExit(std::function<void()> f) : fn(std::move(f)) {}
    ~ScopeExit() { if (fn) fn(); }
};

// ---------------------------------------------------------------------------
// Equivalent of C# RunSequenceAsync (runs synchronously on a detached thread)
// ---------------------------------------------------------------------------
void MacroEngine::RunSequence(MacroConfig config,
                               std::shared_ptr<ReleaseSignal> rs) {
    bool selectBindingHeld = false;

    {
        ScopeExit finally([&]() noexcept {
            if (selectBindingHeld) {
                try { _input.ReleaseSelectBinding(config.Binding); }
                catch (...) { /* Ignore fallback release failures during teardown. */ }
            }

            std::lock_guard<std::mutex> lk(_sync);
            _releaseSignal = nullptr;
            if (_releaseDebounceCts) {
                _releaseDebounceCts->Cancel();
                _releaseDebounceCts = nullptr;
            }
            _isExecuting            = false;
            _isActivationPressed    = false;
            _pendingActivationCount = 0;
            _lastActivationTicks    = GetTimestamp();
            SetStateUnsafe(MacroState::Idle);
        });

        try {
            // Tap/Hold decision — equivalent of Task.WhenAny(releaseSignal.Task, thresholdTask)
            // wait_for returns ready if the release signal fired within the threshold timeout.
            if (config.EnableTapHoldMode) {
                const bool releasedFirst =
                    rs->WaitFor(std::chrono::milliseconds(config.TapThresholdMs));
                if (releasedFirst) {
                    ExecuteTapMacro(config);
                    return;  // ScopeExit destructor (finally) runs
                }
            }

            _input.SendMouseWheelDown();
            // FIX 8: guard every delay site against negative config values.
            // std::max(0, ...) ensures DelayMs never receives a negative argument
            // from a misconfigured profile, keeping timing behaviour predictable.
            TimingController::DelayMs(std::max(0, config.DragDelayMs));

            if (!IsActivationPressed()) {
                ExecuteReleaseAndConfirm(config, /*heldKeyDown=*/false);
                return;
            }

            // Mark the binding as held BEFORE the SendInput call. If
            // HoldSelectBinding throws (SendInput failure after retries) the
            // ScopeExit finally must still attempt a release — a partial send
            // can leave the key down in the game. A spurious release for an
            // un-sent key is a harmless no-op at the OS level.
            selectBindingHeld = true;
            _input.HoldSelectBinding(config.Binding);
            SetState(MacroState::Holding);

            // Block on the release signal directly. Re-sending HoldSelectBinding
            // periodically does NOT help: the OS retains held-input state until
            // we explicitly send the up event. Re-injecting a key/button-down
            // produces phantom autorepeats (keyboard) or extra clicks (mouse)
            // that the game can register as additional actions.
            // The long-period wake is only a safety net for the unlikely case
            // where the key-up event is dropped (e.g. focus change races).
            constexpr int SanityWakeMs = 2000;
            while (!rs->WaitFor(std::chrono::milliseconds(SanityWakeMs))) {
                if (!IsActivationPressed())
                    break;  // physical release detected without signal
            }

            ExecuteReleaseAndConfirm(config, /*heldKeyDown=*/true);
            selectBindingHeld = false;

            if (config.DebugMode)
                _log("Hold path complete (" + std::to_string(GetPressDurationMilliseconds()) + "ms).");

        } catch (const std::exception& ex) {
            _log(std::string("Macro error: ") + ex.what());
        }

    } // ScopeExit destructor (finally) fires here
}

// ---------------------------------------------------------------------------
// Equivalent of C# ExecuteTapMacroAsync
// ---------------------------------------------------------------------------
void MacroEngine::ExecuteTapMacro(const MacroConfig& config) {
    _input.SendMouseWheelDown();
    TimingController::DelayMs(std::max(0, config.MicroDelayMs));

    const auto result = SendEditConfirmSequence(config);

    SendPostEditSwitch(config);

    if (config.DebugMode)
        _log("Tap path complete (" + std::to_string(GetPressDurationMilliseconds())
             + "ms), verify=" + (result.verified ? "true" : "false")
             + ", presses=" + std::to_string(std::max(1, config.EditPressCount))
             + ", retries=" + std::to_string(result.retries));
}

// ---------------------------------------------------------------------------
// Equivalent of C# ExecuteReleaseAndConfirmAsync
// ---------------------------------------------------------------------------
void MacroEngine::ExecuteReleaseAndConfirm(const MacroConfig& config, bool heldKeyDown) {
    SetState(MacroState::Releasing);

    TimingController::DelayMs(std::max(0, config.MicroDelayMs));

    if (heldKeyDown)
        _input.ReleaseSelectBinding(config.Binding);

    TimingController::DelayMs(std::max(0, config.ReleaseDelayMs));

    SendEditConfirmSequence(config);

    SendPostEditSwitch(config);

    // Small cooldown to reduce accidental immediate re-entry jitter.
    TimingController::DelayMs(std::max(0, config.LoopDelayMs));
}

// ---------------------------------------------------------------------------
// SendEditConfirmSequence — fires EditPressCount edit-key presses separated
// by EditPressGapMs. The outer do/while is the verify-retry loop: on
// verification failure the WHOLE press sequence is repeated, matching the
// original semantics where a failed confirm retries the press cycle.
// ---------------------------------------------------------------------------
MacroEngine::EditConfirmResult
MacroEngine::SendEditConfirmSequence(const MacroConfig& config) {
    COLORREF expectedColor = 0;
    const bool canVerify   = TryParseExpectedColor(config, expectedColor);
    bool verified          = !config.EnableEditVerification || !canVerify;
    int  retries           = 0;

    const int pressCount = std::max(1, config.EditPressCount);
    const int gapMs      = std::max(0, config.EditPressGapMs);

    do {
        for (int i = 0; i < pressCount; ++i) {
            _input.KeyDown(config.EditKey);
            if (config.ConfirmHoldMs > 0)
                TimingController::DelayMs(std::max(0, config.ConfirmHoldMs));
            _input.KeyUp(config.EditKey);

            // Gap only BETWEEN presses, not after the last one. Required for
            // Fortnite to register each press as a distinct edit action
            // (reset-edit pattern: confirm → re-open & reset).
            if (i + 1 < pressCount && gapMs > 0)
                TimingController::DelayMs(gapMs);
        }

        if (config.EnableEditVerification && canVerify) {
            Sleep(VerificationFrameWaitMs);
            const COLORREF color = Utils::GetScreenPixelColor(
                config.VerificationPixelX, config.VerificationPixelY);
            verified = Utils::IsWithinTolerance(color, expectedColor, VerificationTolerance);
            if (!verified && config.DebugMode) {
                char buf[128];
                snprintf(buf, sizeof(buf), "Edit verify failed (got #%06X, want #%06X)",
                         static_cast<unsigned>(
                             (GetRValue(color)  << 16) |
                             (GetGValue(color)  <<  8) |
                              GetBValue(color)),
                         static_cast<unsigned>(
                             (GetRValue(expectedColor) << 16) |
                             (GetGValue(expectedColor) <<  8) |
                              GetBValue(expectedColor)));
                _log(buf);
            }
        }
    } while (!verified && ++retries <= config.VerificationRetryLimit);

    return { verified, retries };
}

// ---------------------------------------------------------------------------
// Equivalent of C# SendPostEditSwitchAsync
// ---------------------------------------------------------------------------
void MacroEngine::SendPostEditSwitch(const MacroConfig& config) {
    if (!config.PostEditSwitchEnabled)
        return;

    TimingController::DelayMs(std::max(0, config.PostEditSwitchDelayMs));
    _input.KeyPress(config.PostEditSwitchKey);

    if (config.DebugMode)
        _log("Post-edit switch sent: VK=" + std::to_string(config.PostEditSwitchKey));
}

// ---------------------------------------------------------------------------
// Equivalent of C# IsActivationPressed()
// ---------------------------------------------------------------------------
bool MacroEngine::IsActivationPressed() {
    std::lock_guard<std::mutex> lk(_sync);
    return _isActivationPressed;
}

// ---------------------------------------------------------------------------
// Equivalent of C# SetState / SetStateUnsafe
// ---------------------------------------------------------------------------
void MacroEngine::SetState(MacroState newState) {
    std::lock_guard<std::mutex> lk(_sync);
    SetStateUnsafe(newState);
}

void MacroEngine::SetStateUnsafe(MacroState newState) {
    if (_state == newState)
        return;
    _state = newState;
    if (_stateChanged)
        _stateChanged(_state);
}

// ---------------------------------------------------------------------------
// Equivalent of C# GetState()
// ---------------------------------------------------------------------------
MacroState MacroEngine::GetState() {
    std::lock_guard<std::mutex> lk(_sync);
    return _state;
}

// ---------------------------------------------------------------------------
// Equivalent of C# GetPressDurationMilliseconds()
// ---------------------------------------------------------------------------
int MacroEngine::GetPressDurationMilliseconds() {
    std::lock_guard<std::mutex> lk(_sync);
    if (_pressStartTicks == 0)
        return 0;
    const long long elapsed = GetTimestamp() - _pressStartTicks;
    return static_cast<int>(elapsed * 1000.0 / GetPerfFrequency());
}

// ---------------------------------------------------------------------------
// Equivalent of C# TryParseExpectedColor
// ---------------------------------------------------------------------------
bool MacroEngine::TryParseExpectedColor(const MacroConfig& config, COLORREF& outColor) {
    if (!config.EnableEditVerification)
        return false;

    if (Utils::ParseHtmlColor(config.ExpectedEditColor, outColor))
        return true;

    if (config.DebugMode)
        _log("Invalid expected color '" + config.ExpectedEditColor
             + "'. Verification skipped.");
    return false;
}
