#include "Utils.h"
#include <stdexcept>
#include <cctype>

namespace Utils {

// Equivalent of C# Utils.GetScreenPixelColor.
// Uses GetDC(NULL)/GetPixel/ReleaseDC instead of GDI+ Bitmap.
// COLORREF is BGR; GetRValue/GetGValue/GetBValue extract R/G/B correctly.
COLORREF GetScreenPixelColor(int x, int y) {
    HDC hdc = GetDC(nullptr);
    COLORREF color = GetPixel(hdc, x, y);
    ReleaseDC(nullptr, hdc);
    return color;
}

// Equivalent of C# ColorTranslator.FromHtml("#RRGGBB").
// Returns false instead of throwing (caller handles like a catch block).
bool ParseHtmlColor(const std::string& html, COLORREF& outColor) {
    if (html.size() != 7 || html[0] != '#')
        return false;

    for (int i = 1; i < 7; i++) {
        if (!std::isxdigit(static_cast<unsigned char>(html[i])))
            return false;
    }

    try {
        int r = std::stoi(html.substr(1, 2), nullptr, 16);
        int g = std::stoi(html.substr(3, 2), nullptr, 16);
        int b = std::stoi(html.substr(5, 2), nullptr, 16);
        outColor = RGB(r, g, b);
        return true;
    } catch (...) {
        return false;
    }
}

// Equivalent of C# MacroEngine.IsWithinTolerance(Color actual, Color expected, int tolerance).
// COLORREF channels extracted with GetRValue/GetGValue/GetBValue (matching C# .R/.G/.B).
bool IsWithinTolerance(COLORREF actual, COLORREF expected, int tolerance) {
    return std::abs(static_cast<int>(GetRValue(actual))  - static_cast<int>(GetRValue(expected)))  < tolerance
        && std::abs(static_cast<int>(GetGValue(actual))  - static_cast<int>(GetGValue(expected)))  < tolerance
        && std::abs(static_cast<int>(GetBValue(actual))  - static_cast<int>(GetBValue(expected)))  < tolerance;
}

} // namespace Utils
