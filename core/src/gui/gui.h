#pragma once
#include <utils/shader_manager.h>
#include <gui/widgets/audio_analyzer.h>
#include <gui/widgets/waterfall.h>
#include <gui/widgets/frequency_select.h>
#include <gui/widgets/menu.h>
#include <gui/widgets/settings_menu.h>
#include <gui/dialogs/loading_screen.h>
#include <module.h>
#include <gui/main_window.h>
#include <gui/theme_manager.h>

namespace gui {
    SDRPP_EXPORT shader_manager::ShaderManager shaderManager;
    SDRPP_EXPORT ImGui::WaterFall waterfall;
    SDRPP_EXPORT FrequencySelect freqSelect;
    SDRPP_EXPORT Menu menu;
    SDRPP_EXPORT ThemeManager themeManager;
    SDRPP_EXPORT MainWindow mainWindow;
    SDRPP_EXPORT audio_analyzer::Manager audioAnalyzer;
    SDRPP_EXPORT settings_menu::SettingsMenu settingsMenu;

    void selectSource(std::string name);
};