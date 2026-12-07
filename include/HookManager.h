#pragma once
#include "Common.h"
#include <functional>

// Equivalent of C# HookManager : IDisposable (sealed).
// Low-level keyboard hook (WH_KEYBOARD_LL).
class HookManager {
public:
    // Equivalent of C# event Action<Keys, bool> KeyChanged
    std::function<void(DWORD key, bool isDown)> KeyChanged;

    // Equivalent of C# Func<Keys, bool, bool>? ShouldSuppressKeyEvent
    std::function<bool(DWORD key, bool isDown)> ShouldSuppressKeyEvent;

    HookManager();
    ~HookManager();

    HookManager(const HookManager&) = delete;
    HookManager& operator=(const HookManager&) = delete;

    // Equivalent of C# HookManager.Start()
    void Start();

    // Equivalent of C# HookManager.Stop()
    void Stop();

    // Equivalent of C# HookManager.Dispose()
    void Dispose();

private:
    HHOOK _hookHandle = nullptr;
    bool  _isDisposed = false;

    // C# uses a managed delegate; C++ requires a static trampoline + global pointer.
    static LRESULT CALLBACK StaticHookProc(int nCode, WPARAM wParam, LPARAM lParam);
    static HookManager* s_instance;

    LRESULT HookCallback(int nCode, WPARAM wParam, LPARAM lParam);

    // Mirrors C# KBDLLHOOKSTRUCT
    struct KBDLLHOOKSTRUCT_EX {
        DWORD  vkCode;
        DWORD  scanCode;
        DWORD  flags;
        DWORD  time;
        ULONG_PTR dwExtraInfo;
    };

    // FIX 6: also reject lower-integrity-level injected inputs.
    // LLKHF_INJECTED, WH_KEYBOARD_LL, WM_KEYDOWN/UP/SYSKEY* are all defined
    // by the Windows SDK; we only guard LLKHF_LOWER_IL_INJECTED in case an
    // older SDK omits it.
#ifndef LLKHF_LOWER_IL_INJECTED
    static constexpr DWORD LLKHF_LOWER_IL_INJECTED = 0x02;
#endif
};
