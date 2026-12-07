#pragma once
#include "Common.h"

// Matches C# SelectInputMode enum
enum class SelectInputMode : int {
    Keyboard = 0,
    Mouse    = 1
};

// Matches C# MouseButtonBind enum
enum class MouseButtonBind : int {
    Left   = 0,
    Right  = 1,
    Middle = 2,
    X1     = 3,
    X2     = 4
};

// Matches C# SelectBinding class (sealed, init-only properties)
struct SelectBinding {
    SelectInputMode Mode        = SelectInputMode::Keyboard;
    DWORD           KeyboardKey = 0x50;  // VK_P == Keys.P
    MouseButtonBind MouseButton = MouseButtonBind::Left;

    SelectBinding Clone() const { return *this; }
};
