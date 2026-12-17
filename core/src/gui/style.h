#pragma once
#include <imgui.h>
#include <string>
#include <module.h>

namespace style {
    SDRPP_EXPORT float uiScale;

    SDRPP_EXPORT int buttonWidth_large;
    SDRPP_EXPORT int buttonPadding_large;
    SDRPP_EXPORT int buttonWidth_regular;
    SDRPP_EXPORT int buttonPadding_regular;

    SDRPP_EXPORT ImFont* baseFont;
    SDRPP_EXPORT ImFont* bigFont;
    SDRPP_EXPORT ImFont* hugeFont;

    bool setDefaultStyle(std::string resDir);
    bool loadFonts(std::string resDir);
    void beginDisabled();
    void endDisabled();
    void testtt();
}

namespace ImGui {
    void LeftLabel(const char* text);
    void FillWidth();
}