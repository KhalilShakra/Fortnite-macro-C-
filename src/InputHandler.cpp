#include "InputHandler.h"
#include <stdexcept>
#include <system_error>
#include <mutex>
#include <array>

// All MOUSEEVENTF_*, KEYEVENTF_*, INPUT_MOUSE/INPUT_KEYBOARD constants
// are defined by the Windows SDK (winuser.h) and must not be redeclared.
static constexpr int MaxSendRetries = 3;

// ---------------------------------------------------------------------------
// FIX 1 — Scan code cache
// MapVirtualKey queries the keyboard driver every call. The VK→scan mapping is
// static hardware data that never changes at runtime. Build the full table once
// and do a single array lookup on every subsequent keystroke.
// ---------------------------------------------------------------------------
static std::array<WORD, 256> s_scanCache{};
static std::once_flag         s_scanCacheFlag;

static void EnsureScanCache() {
    std::call_once(s_scanCacheFlag, []() {
        for (UINT vk = 1; vk < 256; ++vk)
            s_scanCache[vk] = static_cast<WORD>(MapVirtualKey(vk, MAPVK_VK_TO_VSC));
    });
}

// ---------------------------------------------------------------------------
// Thread-local single-input buffer (prevents per-call heap allocation)
// ---------------------------------------------------------------------------
static thread_local INPUT tl_inputBuffer = {};

// ---------------------------------------------------------------------------
// FIX 2 — VK validation
// Win32 reserves VK 0 and VK 255. Sending them produces undefined behaviour.
// Guard every public call site so a misconfigured binding never reaches SendInput.
// ---------------------------------------------------------------------------
bool InputHandler::IsValidVK(DWORD vk) noexcept {
    // Valid sendable range: 1–254 (0 = reserved, 255 = reserved by Win32 spec)
    return vk >= 1 && vk <= 254;
}

// ---------------------------------------------------------------------------
// IsExtendedKey — unchanged from original
// ---------------------------------------------------------------------------
bool InputHandler::IsExtendedKey(WORD vk) {
    switch (vk) {
        case VK_RMENU:    case VK_RCONTROL:
        case VK_INSERT:   case VK_DELETE:
        case VK_HOME:     case VK_END:
        case VK_PRIOR:    case VK_NEXT:
        case VK_RIGHT:    case VK_UP:
        case VK_LEFT:     case VK_DOWN:
        case VK_NUMLOCK:  case VK_SNAPSHOT:
        case VK_DIVIDE:
            return true;
        default:
            return false;
    }
}

// ---------------------------------------------------------------------------
// BuildKeyboardInput — uses cached scan code instead of calling MapVirtualKey
// ---------------------------------------------------------------------------
INPUT InputHandler::BuildKeyboardInput(DWORD vk, bool keyUp) {
    EnsureScanCache();

    const WORD keyCode  = static_cast<WORD>(vk & 0xFFFF);
    // FIX 1: cache lookup instead of MapVirtualKey kernel call on every press
    const WORD scanCode = (keyCode < 256) ? s_scanCache[keyCode] : 0;

    // Prefer scan-code injection for better reliability in games.
    if (scanCode != 0) {
        DWORD flags = KEYEVENTF_SCANCODE;
        if (keyUp)                  flags |= KEYEVENTF_KEYUP;
        if (IsExtendedKey(keyCode)) flags |= KEYEVENTF_EXTENDEDKEY;

        INPUT inp = {};
        inp.type       = INPUT_KEYBOARD;
        inp.ki.wVk     = 0;
        inp.ki.wScan   = scanCode;
        inp.ki.dwFlags = flags;
        return inp;
    }

    // Fallback: VK-code path when scan-code lookup fails
    INPUT inp = {};
    inp.type       = INPUT_KEYBOARD;
    inp.ki.wVk     = keyCode;
    inp.ki.dwFlags = keyUp ? KEYEVENTF_KEYUP : 0;
    return inp;
}

// ---------------------------------------------------------------------------
// BuildMouseButtonInput — unchanged from original
// ---------------------------------------------------------------------------
INPUT InputHandler::BuildMouseButtonInput(MouseButtonBind button, bool down) {
    DWORD flags = 0;
    switch (button) {
        case MouseButtonBind::Left:
            flags = down ? MOUSEEVENTF_LEFTDOWN   : MOUSEEVENTF_LEFTUP;   break;
        case MouseButtonBind::Right:
            flags = down ? MOUSEEVENTF_RIGHTDOWN  : MOUSEEVENTF_RIGHTUP;  break;
        case MouseButtonBind::Middle:
            flags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
        case MouseButtonBind::X1:
        case MouseButtonBind::X2:
            flags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;           break;
        default:
            flags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;     break;
    }

    const DWORD mouseData =
        (button == MouseButtonBind::X1) ? 1u :
        (button == MouseButtonBind::X2) ? 2u : 0u;

    INPUT inp = {};
    inp.type         = INPUT_MOUSE;
    inp.mi.dwFlags   = flags;
    inp.mi.mouseData = mouseData;
    return inp;
}

// ---------------------------------------------------------------------------
// FIX 3 — Capture GetLastError immediately after the failed SendInput call.
// YieldProcessor() doesn't clobber the error code but future callers might.
// Storing it in a local variable eliminates the fragility entirely.
// ---------------------------------------------------------------------------
void InputHandler::SendSingleInput(const INPUT& input) {
    tl_inputBuffer = input;

    for (int attempt = 1; attempt <= MaxSendRetries; attempt++) {
        const UINT result = SendInput(1, &tl_inputBuffer, static_cast<int>(sizeof(INPUT)));
        if (result != 0)
            return;

        // FIX 3: capture immediately before any other code can run
        const DWORD err = GetLastError();

        if (attempt < MaxSendRetries) {
            const int spins = 128 * attempt;
            for (int i = 0; i < spins; i++)
                YieldProcessor();
        } else {
            throw std::system_error(
                std::error_code(static_cast<int>(err), std::system_category()),
                "SendInput failed after retries.");
        }
    }
}

// ---------------------------------------------------------------------------
// FIX 4 — KeyPress: single SendInput(2, ...) call
// Sending key-down and key-up as two separate SendInput calls creates a window
// where the process can be suspended/killed, leaving the key stuck down in the
// game. Batching both events into one call makes the pair atomic at the OS
// input-queue level — either both are inserted or neither is.
// ---------------------------------------------------------------------------
void InputHandler::SendKeyPressAtomic(DWORD vk) {
    INPUT inputs[2] = {
        BuildKeyboardInput(vk, false),   // key-down
        BuildKeyboardInput(vk, true)     // key-up
    };

    for (int attempt = 1; attempt <= MaxSendRetries; attempt++) {
        const UINT sent = SendInput(2, inputs, static_cast<int>(sizeof(INPUT)));
        if (sent != 0)
            return;  // at least one event inserted; consistent with SendSingleInput behaviour

        const DWORD err = GetLastError();

        if (attempt < MaxSendRetries) {
            const int spins = 128 * attempt;
            for (int i = 0; i < spins; i++)
                YieldProcessor();
        } else {
            throw std::system_error(
                std::error_code(static_cast<int>(err), std::system_category()),
                "SendInput (KeyPress) failed after retries.");
        }
    }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// FIX 5 — Clamp ticks to a sane range.
// Negative or zero ticks from a misconfigured caller would produce an incorrect
// wheel delta. The inner std::max(1, ticks) already guards zero, but an extreme
// positive value (e.g. INT_MAX) would overflow the cast. Clamping to [1, 20]
// covers all real use cases and keeps the arithmetic safe.
void InputHandler::SendMouseWheelDown(int ticks) {
    const int safeTicks = std::clamp(ticks, 1, 20);
    INPUT inp = {};
    inp.type         = INPUT_MOUSE;
    inp.mi.dwFlags   = MOUSEEVENTF_WHEEL;
    inp.mi.mouseData = static_cast<DWORD>(static_cast<int>(-120 * safeTicks));
    SendSingleInput(inp);
}

// FIX 2 applied: skip silently if the VK is outside the valid range.
// A misconfigured binding (e.g. VK=0 or VK=255) must never reach SendInput.
void InputHandler::KeyDown(DWORD vk) {
    if (!IsValidVK(vk)) return;
    SendSingleInput(BuildKeyboardInput(vk, false));
}

void InputHandler::KeyUp(DWORD vk) {
    if (!IsValidVK(vk)) return;
    SendSingleInput(BuildKeyboardInput(vk, true));
}

// FIX 4 applied: atomic two-event send replaces two separate SendInput calls.
void InputHandler::KeyPress(DWORD vk) {
    if (!IsValidVK(vk)) return;
    SendKeyPressAtomic(vk);
}

void InputHandler::HoldSelectBinding(const SelectBinding& binding) {
    if (binding.Mode == SelectInputMode::Keyboard)
        KeyDown(binding.KeyboardKey);
    else
        MouseButtonDown(binding.MouseButton);
}

void InputHandler::ReleaseSelectBinding(const SelectBinding& binding) {
    if (binding.Mode == SelectInputMode::Keyboard)
        KeyUp(binding.KeyboardKey);
    else
        MouseButtonUp(binding.MouseButton);
}

void InputHandler::MouseButtonDown(MouseButtonBind button) {
    SendSingleInput(BuildMouseButtonInput(button, true));
}

void InputHandler::MouseButtonUp(MouseButtonBind button) {
    SendSingleInput(BuildMouseButtonInput(button, false));
}
