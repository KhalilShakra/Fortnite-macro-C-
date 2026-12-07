#include "HookManager.h"
#include <stdexcept>
#include <system_error>

// ---------------------------------------------------------------------------
// Static instance pointer — C# uses a managed delegate; C++ requires a
// static trampoline with a global/static context pointer.
// Only one HookManager exists in this application (same as C#).
// ---------------------------------------------------------------------------
HookManager* HookManager::s_instance = nullptr;

HookManager::HookManager() {
    // No-op: hook is installed in Start(), matching C# behaviour.
}

HookManager::~HookManager() {
    Dispose();
}

// Equivalent of C# HookManager.Start()
void HookManager::Start() {
    if (_hookHandle != nullptr)
        return;

    // C#: Process.GetCurrentProcess().MainModule → GetModuleHandle(moduleName)
    // For WH_KEYBOARD_LL, GetModuleHandle(NULL) returns the current executable
    // module handle, which is equivalent.
    HMODULE hMod = GetModuleHandle(nullptr);
    if (!hMod)
        throw std::system_error(
            std::error_code(static_cast<int>(GetLastError()), std::system_category()),
            "GetModuleHandle failed.");

    s_instance  = this;
    _hookHandle = SetWindowsHookEx(WH_KEYBOARD_LL, &StaticHookProc, hMod, 0);

    if (!_hookHandle) {
        s_instance = nullptr;
        throw std::system_error(
            std::error_code(static_cast<int>(GetLastError()), std::system_category()),
            "SetWindowsHookEx failed.");
    }
}

// Equivalent of C# HookManager.Stop()
void HookManager::Stop() {
    if (!_hookHandle)
        return;

    if (!UnhookWindowsHookEx(_hookHandle))
        throw std::system_error(
            std::error_code(static_cast<int>(GetLastError()), std::system_category()),
            "UnhookWindowsHookEx failed.");

    _hookHandle = nullptr;
    s_instance  = nullptr;
}

// Equivalent of C# HookManager.Dispose()
void HookManager::Dispose() {
    if (_isDisposed)
        return;
    _isDisposed = true;

    if (_hookHandle) {
        UnhookWindowsHookEx(_hookHandle);
        _hookHandle = nullptr;
        s_instance  = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Static trampoline — routes to the instance method.
// Equivalent of C# private delegate field _proc = HookCallback.
// ---------------------------------------------------------------------------
LRESULT CALLBACK HookManager::StaticHookProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (s_instance)
        return s_instance->HookCallback(nCode, wParam, lParam);
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Equivalent of C# private nint HookCallback(int nCode, nint wParam, nint lParam)
// ---------------------------------------------------------------------------
LRESULT HookManager::HookCallback(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode >= 0) {
        const UINT msg = static_cast<UINT>(wParam);
        if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN ||
            msg == WM_KEYUP   || msg == WM_SYSKEYUP) {

            const KBDLLHOOKSTRUCT_EX* info =
                reinterpret_cast<const KBDLLHOOKSTRUCT_EX*>(lParam);

            // FIX 6: reject both standard-injected (0x10) and lower-IL-injected (0x02) inputs.
            // Only hardware-originated events (both flag bits clear) should be processed.
            const bool isInjected = (info->flags & (LLKHF_INJECTED | LLKHF_LOWER_IL_INJECTED)) != 0;

            if (!isInjected) {
                // FIX 7: validate VK is in the sendable range before dispatching.
                // VK 0 is reserved/invalid; VK 255 is reserved by Win32.
                // Events with out-of-range VKs are silently forwarded but never dispatched.
                const DWORD key = info->vkCode;
                if (key >= 1 && key <= 254) {
                    const bool isDown = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);

                    if (KeyChanged)
                        KeyChanged(key, isDown);

                    if (ShouldSuppressKeyEvent && ShouldSuppressKeyEvent(key, isDown))
                        return 1;  // suppress
                }
            }
        }
    }

    return CallNextHookEx(_hookHandle, nCode, wParam, lParam);
}
