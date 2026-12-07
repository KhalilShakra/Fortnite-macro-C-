#pragma once
#include "MacroConfig.h"
#include <string>

namespace ConfigManager {
    // Equivalent of C# ConfigManager.GetProfilesDirectory()
    std::string GetProfilesDirectory();

    // Equivalent of C# ConfigManager.GetDefaultProfilePath()
    std::string GetDefaultProfilePath();

    // Equivalent of C# ConfigManager.Save(MacroConfig, string)
    void Save(const MacroConfig& config, const std::string& filePath);

    // Equivalent of C# ConfigManager.Load(string)
    MacroConfig Load(const std::string& filePath);
}
