#pragma once
#include "InputBindingModels.h"
#include <string>

// Matches C# MacroConfig class (all properties with init accessors).
// C# Keys enum values equal Windows VK codes for the relevant keys.
// C# property "SelectBinding" renamed to "Binding" to avoid C++ type/name clash.
struct MacroConfig {
    bool MacroEnabled        = true;
    bool DebugMode           = false;
    bool AntiSpamEnabled     = true;
    bool EnableTapHoldMode   = false; // pure drag mode by default — no tap-detect delay

    int DragDelayMs          = 8;    // ms after scroll before hold starts
    int LoopDelayMs          = 1;    // idle loop sleep while holding (now actually 1ms)
    int ReleaseDelayMs       = 6;    // ms after releasing hold before confirm
    int MicroDelayMs         = 1;    // fine-grain step delay
    int MinIntervalMs        = 25;   // minimum ms between activations (anti-spam)
    int TapThresholdMs       = 30;   // only used when EnableTapHoldMode = true
    int FastPressDebounceMs  = 6;    // drop re-presses faster than this (ms)
    int KeyUpDebounceMs      = 2;    // debounce key-up signal (filter chatter)
    int ConfirmHoldMs        = 22;   // ms to hold edit key when confirming

    bool PostEditSwitchEnabled  = false;
    int  PostEditSwitchDelayMs  = 10;

    // "Single-press double-edit" / reset-edit support.
    // EditPressCount = 1 → single edit (default, original behaviour).
    // EditPressCount = 2 → reset-edit pattern (confirm, then re-open & reset).
    // EditPressGapMs is the gap inserted between consecutive presses; required
    // for Fortnite to register each press as a distinct edit action.
    int EditPressCount = 1;
    int EditPressGapMs = 20;

    DWORD EditKey           = 0x45;  // VK_E  == Keys.E
    DWORD ToggleMacroKey    = 0x77;  // VK_F8 == Keys.F8
    DWORD PostEditSwitchKey = 0x31;  // VK_1  == Keys.D1
    SelectBinding Binding;           // C# property name: "SelectBinding"

    // Next-level features
    bool AutoTuneDelays         = false;
    bool EnableEditVerification = false;
    int  VerificationPixelX     = 960;
    int  VerificationPixelY     = 540;
    std::string ExpectedEditColor = "#FFFFFF";
    int  VerificationRetryLimit = 2;

    MacroConfig Clone() const { return *this; }

    static MacroConfig CreateDefault() { return {}; }

    MacroConfig WithAutoTune(bool enabled) const {
        MacroConfig c = *this;
        c.AutoTuneDelays = enabled;
        return c;
    }

    MacroConfig WithEditVerification(bool enabled) const {
        MacroConfig c = *this;
        c.EnableEditVerification = enabled;
        return c;
    }
};
