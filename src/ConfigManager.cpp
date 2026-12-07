#include "ConfigManager.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <stdexcept>

// ---------------------------------------------------------------------------
// JSON serialisation helpers
// Matches C# System.Text.Json field names (property names, not aliases).
// C# serialises Keys/enum as their underlying integer value.
// ---------------------------------------------------------------------------

using json = nlohmann::json;

static void to_json(json& j, const SelectBinding& sb) {
    j = json{
        { "Mode",        static_cast<int>(sb.Mode)        },
        { "KeyboardKey", sb.KeyboardKey                   },
        { "MouseButton", static_cast<int>(sb.MouseButton) }
    };
}

static void from_json(const json& j, SelectBinding& sb) {
    sb.Mode        = static_cast<SelectInputMode>(j.value("Mode",        0));
    sb.KeyboardKey = j.value("KeyboardKey", static_cast<DWORD>(0x50));
    sb.MouseButton = static_cast<MouseButtonBind>(j.value("MouseButton", 0));
}

static void to_json(json& j, const MacroConfig& c) {
    j = json{
        { "MacroEnabled",           c.MacroEnabled           },
        { "DebugMode",              c.DebugMode              },
        { "AntiSpamEnabled",        c.AntiSpamEnabled        },
        { "EnableTapHoldMode",      c.EnableTapHoldMode      },
        { "DragDelayMs",            c.DragDelayMs            },
        { "LoopDelayMs",            c.LoopDelayMs            },
        { "ReleaseDelayMs",         c.ReleaseDelayMs         },
        { "MicroDelayMs",           c.MicroDelayMs           },
        { "MinIntervalMs",          c.MinIntervalMs          },
        { "TapThresholdMs",         c.TapThresholdMs         },
        { "FastPressDebounceMs",    c.FastPressDebounceMs    },
        { "KeyUpDebounceMs",        c.KeyUpDebounceMs        },
        { "ConfirmHoldMs",          c.ConfirmHoldMs          },
        { "PostEditSwitchEnabled",  c.PostEditSwitchEnabled  },
        { "PostEditSwitchDelayMs",  c.PostEditSwitchDelayMs  },
        { "EditPressCount",         c.EditPressCount         },
        { "EditPressGapMs",         c.EditPressGapMs         },
        { "EditKey",                c.EditKey                },
        { "ToggleMacroKey",         c.ToggleMacroKey         },
        { "PostEditSwitchKey",      c.PostEditSwitchKey      },
        { "SelectBinding",          c.Binding                },   // JSON key matches C# property name
        { "AutoTuneDelays",         c.AutoTuneDelays         },
        { "EnableEditVerification", c.EnableEditVerification },
        { "VerificationPixelX",     c.VerificationPixelX     },
        { "VerificationPixelY",     c.VerificationPixelY     },
        { "ExpectedEditColor",      c.ExpectedEditColor      },
        { "VerificationRetryLimit", c.VerificationRetryLimit }
    };
}

static void from_json(const json& j, MacroConfig& c) {
    c.MacroEnabled           = j.value("MacroEnabled",           true);
    c.DebugMode              = j.value("DebugMode",              false);
    c.AntiSpamEnabled        = j.value("AntiSpamEnabled",        true);
    c.EnableTapHoldMode      = j.value("EnableTapHoldMode",      true);
    c.DragDelayMs            = j.value("DragDelayMs",            16);
    c.LoopDelayMs            = j.value("LoopDelayMs",            2);
    c.ReleaseDelayMs         = j.value("ReleaseDelayMs",         6);
    c.MicroDelayMs           = j.value("MicroDelayMs",           1);
    c.MinIntervalMs          = j.value("MinIntervalMs",          70);
    c.TapThresholdMs         = j.value("TapThresholdMs",         120);
    c.FastPressDebounceMs    = j.value("FastPressDebounceMs",    12);
    c.KeyUpDebounceMs        = j.value("KeyUpDebounceMs",        8);
    c.ConfirmHoldMs          = j.value("ConfirmHoldMs",          20);
    c.PostEditSwitchEnabled  = j.value("PostEditSwitchEnabled",  false);
    c.PostEditSwitchDelayMs  = j.value("PostEditSwitchDelayMs",  10);
    c.EditPressCount         = j.value("EditPressCount",         1);
    c.EditPressGapMs         = j.value("EditPressGapMs",         20);
    c.EditKey                = j.value("EditKey",                static_cast<DWORD>(0x45));
    c.ToggleMacroKey         = j.value("ToggleMacroKey",         static_cast<DWORD>(0x77));
    c.PostEditSwitchKey      = j.value("PostEditSwitchKey",      static_cast<DWORD>(0x31));
    if (j.contains("SelectBinding"))
        from_json(j["SelectBinding"], c.Binding);
    c.AutoTuneDelays         = j.value("AutoTuneDelays",         false);
    c.EnableEditVerification = j.value("EnableEditVerification", false);
    c.VerificationPixelX     = j.value("VerificationPixelX",     960);
    c.VerificationPixelY     = j.value("VerificationPixelY",     540);
    c.ExpectedEditColor      = j.value("ExpectedEditColor",      std::string("#FFFFFF"));
    c.VerificationRetryLimit = j.value("VerificationRetryLimit", 2);
}

// ---------------------------------------------------------------------------

namespace ConfigManager {

std::string GetProfilesDirectory() {
    char appData[MAX_PATH] = {};
    SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData);
    std::string dir = std::string(appData) + "\\MacroPro\\Profiles";
    // Equivalent of C# Directory.CreateDirectory(dir) — creates all missing parents
    SHCreateDirectoryExA(nullptr, dir.c_str(), nullptr);
    return dir;
}

std::string GetDefaultProfilePath() {
    return GetProfilesDirectory() + "\\default-profile.json";
}

void Save(const MacroConfig& config, const std::string& filePath) {
    json j;
    to_json(j, config);
    std::ofstream ofs(filePath);
    if (!ofs)
        throw std::runtime_error("Cannot open file for writing: " + filePath);
    // WriteIndented = true → dump with indent of 2 spaces
    ofs << j.dump(2);
}

MacroConfig Load(const std::string& filePath) {
    std::ifstream ifs(filePath);
    if (!ifs)
        throw std::runtime_error("Cannot open file for reading: " + filePath);
    json j = json::parse(ifs);
    MacroConfig config;
    from_json(j, config);
    return config;
}

} // namespace ConfigManager
