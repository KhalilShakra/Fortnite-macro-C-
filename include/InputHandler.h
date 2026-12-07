#pragma once
#include "Common.h"
#include "InputBindingModels.h"

// Equivalent of C# InputHandler class.
// All Win32 API types (INPUT, MOUSEINPUT, KEYBDINPUT) are defined in <winuser.h>.
class InputHandler {
public:
    // Equivalent of C# SendMouseWheelDown(int ticks = 1)
    void SendMouseWheelDown(int ticks = 1);

    // Equivalent of C# KeyDown/KeyUp/KeyPress
    void KeyDown(DWORD vk);
    void KeyUp(DWORD vk);
    void KeyPress(DWORD vk);

    // Equivalent of C# HoldSelectBinding / ReleaseSelectBinding
    void HoldSelectBinding(const SelectBinding& binding);
    void ReleaseSelectBinding(const SelectBinding& binding);

private:
    // Returns true if vk is a valid, sendable virtual-key code (1–254).
    // VK 0 is reserved/invalid; VK 255 is reserved by Win32.
    static bool IsValidVK(DWORD vk) noexcept;

    // [ThreadStatic] private static INPUT[]? _singleInputBuffer
    // → thread_local INPUT buffer inside SendSingleInput
    static void SendSingleInput(const INPUT& input);

    // Sends exactly two INPUT events atomically (down + up) in one SendInput call.
    // Prevents a stuck-key if the process is suspended between the two events.
    static void SendKeyPressAtomic(DWORD vk);

    // Equivalent of C# BuildKeyboardInput(Keys, bool)
    static INPUT BuildKeyboardInput(DWORD vk, bool keyUp);

    // Equivalent of C# BuildMouseButtonInput(MouseButtonBind, bool)
    static INPUT BuildMouseButtonInput(MouseButtonBind button, bool down);

    // Equivalent of C# IsExtendedKey(Keys)
    static bool IsExtendedKey(WORD vk);

    static void MouseButtonDown(MouseButtonBind button);
    static void MouseButtonUp(MouseButtonBind button);
};
