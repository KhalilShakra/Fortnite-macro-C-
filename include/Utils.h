#pragma once
#include "Common.h"
#include <string>

namespace Utils {
    // Equivalent of C# Utils.GetScreenPixelColor(int x, int y).
    // Returns COLORREF (BGR). Use GetRValue/GetGValue/GetBValue to extract channels.
    COLORREF GetScreenPixelColor(int x, int y);

    // Parses an HTML hex color string ("#RRGGBB") into a COLORREF.
    // Returns false on parse failure (equivalent of ColorTranslator.FromHtml throwing).
    bool ParseHtmlColor(const std::string& html, COLORREF& outColor);

    // Equivalent of C# MacroEngine.IsWithinTolerance(Color, Color, int).
    bool IsWithinTolerance(COLORREF actual, COLORREF expected, int tolerance);
}
