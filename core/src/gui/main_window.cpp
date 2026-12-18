#include <gui/main_window.h>
#include <gui/gui.h>
#include "imgui.h"
#include <stdio.h>
#include <thread>
#include <complex>
#include <gui/widgets/waterfall.h>
#include <gui/widgets/frequency_select.h>
#include <signal_path/iq_frontend.h>
#include <gui/icons.h>
#include <gui/widgets/bandplan.h>
#include <gui/style.h>
#include <config.h>
#include <signal_path/signal_path.h>
#include <core.h>
#include <gui/menus/source.h>
#include <gui/menus/display.h>
#include <gui/menus/bandplan.h>
#include <gui/menus/sink.h>
#include <gui/menus/vfo_color.h>
#include <gui/menus/module_manager.h>
#include <gui/menus/theme.h>
#include <gui/dialogs/credits.h>
#include <filesystem>
#include <signal_path/source.h>
#include <gui/dialogs/loading_screen.h>
#include <gui/colormaps.h>
#include <gui/widgets/snr_meter.h>
#include <gui/tuner.h>
#include "Tracy.hpp"

const int edgeDragMargin = 6.0f * style::uiScale;
const int edgeHoverNearMargin = 10.0f * style::uiScale;

void MainWindow::init() {
    ZoneScoped;
    LoadingScreen::show("Initializing UI");
    gui::waterfall.init();
    gui::waterfall.setRawFFTSize(fftSize);

    credits::init();

    core::configManager.acquire();
    json menuElements = core::configManager.conf["menuElements"];
    std::string modulesDir = core::configManager.conf["modulesDirectory"];
    std::string resourcesDir = core::configManager.conf["resourcesDirectory"];
    core::configManager.release();

    // Assert that directories are absolute
    modulesDir = std::filesystem::absolute(modulesDir).string();
    resourcesDir = std::filesystem::absolute(resourcesDir).string();

    // Load menu elements
    gui::menu.order.clear();
    for (auto& elem : menuElements) {
        if (!elem.contains("name")) {
            flog::error("Menu element is missing 'name' key");
            continue;
        }
        if (!elem["name"].is_string()) {
            flog::error("Menu element 'name' key isn't a string");
            continue;
        }
        if (!elem.contains("open")) {
            flog::error("Menu element is missing 'open' key");
            continue;
        }
        if (!elem["open"].is_boolean()) {
            flog::error("Menu element 'open' key isn't a string");
            continue;
        }

        if (!elem.contains("location")) {
            flog::error("Menu element is missing 'location' key. Setting to default (left column)");
            elem["location"] = Menu::MenuOption_Location::left;
            goto endLocationKeyChecks;
        }
        if (!elem["location"].is_number_integer()) {
            flog::error("Menu element 'location' key isn't an integer. Setting to default (left column)");
            elem["location"] = Menu::MenuOption_Location::left;
            goto endLocationKeyChecks;
        }
        endLocationKeyChecks:

        Menu::MenuOption_t opt;
        opt.name = elem["name"];
        opt.open = elem["open"];
        opt.location = elem["location"];
        gui::menu.order.push_back(opt);
    }

    gui::menu.registerEntry("Source", sourcemenu::draw, NULL);
    gui::menu.registerEntry("Sinks", sinkmenu::draw, NULL);
    //gui::menu.registerEntry("Band Plan", bandplanmenu::draw, NULL);
    //gui::menu.registerEntry("Display", displaymenu::draw, NULL);
    //gui::menu.registerEntry("Theme", thememenu::draw, NULL);
    //gui::menu.registerEntry("VFO Color", vfo_color_menu::draw, NULL);
    gui::menu.registerEntry("Module Manager", module_manager_menu::draw, NULL);

    // Register general settings
    gui::settingsMenu.registerEntry("Debug", settings_menu::settingsMenuType_regular, false, drawDebugMenu, this);

    // Register display settings
    gui::settingsMenu.registerEntry("Layout", settings_menu::settingsMenuType_visual, true, drawDisplaysettingsMenu, this);
    gui::settingsMenu.registerEntry("General", settings_menu::settingsMenuType_visual, false, displaymenu::drawGeneralMenu, this);
    gui::settingsMenu.registerEntry("Theme", settings_menu::settingsMenuType_visual, false, thememenu::draw, nullptr);
    gui::settingsMenu.registerEntry("VFO Color", settings_menu::settingsMenuType_visual, false, vfo_color_menu::draw, nullptr);
    gui::settingsMenu.registerEntry("Band Plan", settings_menu::settingsMenuType_visual, false, bandplanmenu::draw, nullptr);
    gui::settingsMenu.registerEntry("SNR Display", settings_menu::settingsMenuType_visual, false, displaymenu::drawSnrMenu, this);
    gui::settingsMenu.registerEntry("FFT Display", settings_menu::settingsMenuType_visual, false, displaymenu::drawFftMenu, this);
    gui::settingsMenu.registerEntry("Audio Analyzer", settings_menu::settingsMenuType_visual, false, audio_analyzer::Manager::drawSettingsMenu_visual, &gui::audioAnalyzer);

    gui::freqSelect.init();

    // Set default values for waterfall in case no source init's it
    gui::waterfall.setBandwidth(8000000);
    gui::waterfall.setViewBandwidth(8000000);

    fft_in = (fftwf_complex*)fftwf_malloc(sizeof(fftwf_complex) * fftSize);
    fft_out = (fftwf_complex*)fftwf_malloc(sizeof(fftwf_complex) * fftSize);
    fftwPlan = fftwf_plan_dft_1d(fftSize, fft_in, fft_out, FFTW_FORWARD, FFTW_ESTIMATE);

    sigpath::iqFrontEnd.init(&dummyStream, 8000000, true, 1, false, 1024, 20.0, IQFrontEnd::FFTWindow::NUTTALL, acquireFFTBuffer, releaseFFTBuffer, this);
    sigpath::iqFrontEnd.start();

    vfoCreatedHandler.handler = vfoAddedHandler;
    vfoCreatedHandler.ctx = this;
    sigpath::vfoManager.onVfoCreated.bindHandler(&vfoCreatedHandler);

    flog::info("Loading modules");

    // Load modules from /module directory
    if (std::filesystem::is_directory(modulesDir)) {
        for (const auto& file : std::filesystem::directory_iterator(modulesDir)) {
            std::string path = file.path().generic_string();
            if (file.path().extension().generic_string() != SDRPP_MOD_EXTENTSION) {
                continue;
            }
            if (!file.is_regular_file()) { continue; }
            flog::info("Loading {0}", path);
            LoadingScreen::show("Loading " + file.path().filename().string());
            core::moduleManager.loadModule(path);
        }
    }
    else {
        flog::warn("Module directory {0} does not exist, not loading modules from directory", modulesDir);
    }

    // Read module config
    core::configManager.acquire();
    std::vector<std::string> modules = core::configManager.conf["modules"];
    auto modList = core::configManager.conf["moduleInstances"].items();
    core::configManager.release();

    // Load additional modules specified through config
    for (auto const& path : modules) {
#ifndef __ANDROID__
        std::string apath = std::filesystem::absolute(path).string();
        flog::info("Loading {0}", apath);
        LoadingScreen::show("Loading " + std::filesystem::path(path).filename().string());
        core::moduleManager.loadModule(apath);
#else
        core::moduleManager.loadModule(path);
#endif
    }

    // Create module instances
    for (auto const& [name, _module] : modList) {
        std::string mod = _module["module"];
        bool enabled = _module["enabled"];
        flog::info("Initializing {0} ({1})", name, mod);
        LoadingScreen::show("Initializing " + name + " (" + mod + ")");
        core::moduleManager.createInstance(name, mod);
        if (!enabled) { core::moduleManager.disableInstance(name); }
    }

    // Load color maps
    LoadingScreen::show("Loading color maps");
    flog::info("Loading color maps");
    if (std::filesystem::is_directory(resourcesDir + "/colormaps")) {
        for (const auto& file : std::filesystem::directory_iterator(resourcesDir + "/colormaps")) {
            std::string path = file.path().generic_string();
            LoadingScreen::show("Loading " + file.path().filename().string());
            flog::info("Loading {0}", path);
            if (file.path().extension().generic_string() != ".json") {
                continue;
            }
            if (!file.is_regular_file()) { continue; }
            colormaps::loadMap(path);
        }
    }
    else {
        flog::warn("Color map directory {0} does not exist, not loading modules from directory", modulesDir);
    }

    gui::waterfall.updatePalletteFromArray(colormaps::maps["Turbo"].map, colormaps::maps["Turbo"].entryCount);

    sourcemenu::init();
    sinkmenu::init();
    bandplanmenu::init();
    displaymenu::init();
    vfo_color_menu::init();
    module_manager_menu::init();
    gui::audioAnalyzer.init();

    // TODO for 0.2.5
    // Fix gain not updated on startup, soapysdr

    // Update UI settings
    LoadingScreen::show("Loading configuration");
    core::configManager.acquire();
    fftMin = core::configManager.conf["min"];
    fftMax = core::configManager.conf["max"];
    gui::waterfall.setFFTMin(fftMin);
    gui::waterfall.setWaterfallMin(fftMin);
    gui::waterfall.setFFTMax(fftMax);
    gui::waterfall.setWaterfallMax(fftMax);

    double frequency = core::configManager.conf["frequency"];

    showMenuLeft = core::configManager.conf["showMenu"];
    showMenuRight = core::configManager.conf["showRightMenu"];

    startedWithMenuClosed = !showMenuLeft;

    gui::freqSelect.setFrequency(frequency);
    gui::freqSelect.frequencyChanged = false;
    sigpath::sourceManager.tune(frequency);
    gui::waterfall.setCenterFrequency(frequency);
    bw = 1.0;
    gui::waterfall.vfoFreqChanged = false;
    gui::waterfall.centerFreqMoved = false;
    gui::waterfall.selectFirstVFO();

    menuWidthLeft = core::configManager.conf["menuWidth"].is_number() ? static_cast<int>(core::configManager.conf["menuWidth"]) : menuWidthLeft;
    newWidthLeft = menuWidthLeft;
    menuWidthRight = core::configManager.conf["menuWidthRight"].is_number() ? static_cast<int>(core::configManager.conf["menuWidthRight"]) : menuWidthRight;
    newWidthRight = menuWidthRight;

    fftHeight = core::configManager.conf["fftHeight"];
    gui::waterfall.setFFTHeight(fftHeight);

    audioAnalyzerHeight = core::configManager.conf["audioAnalyzerHeight"].is_number() ? static_cast<int>(core::configManager.conf["audioAnalyzerHeight"]) : audioAnalyzerHeight;

    tuningMode = core::configManager.conf["centerTuning"] ? tuner::TUNER_MODE_CENTER : tuner::TUNER_MODE_NORMAL;
    gui::waterfall.VFOMoveSingleClick = (tuningMode == tuner::TUNER_MODE_CENTER);

    core::configManager.release();

    // Correct the offset of all VFOs so that they fit on the screen
    float finalBwHalf = gui::waterfall.getBandwidth() / 2.0;
    for (auto& [_name, _vfo] : gui::waterfall.vfos) {
        if (_vfo->lowerOffset < -finalBwHalf) {
            sigpath::vfoManager.setCenterOffset(_name, (_vfo->bandwidth / 2) - finalBwHalf);
            continue;
        }
        if (_vfo->upperOffset > finalBwHalf) {
            sigpath::vfoManager.setCenterOffset(_name, finalBwHalf - (_vfo->bandwidth / 2));
            continue;
        }
    }

    autostart = core::args["autostart"].b();
    initComplete = true;

    core::moduleManager.doPostInitAll();
    gui::audioAnalyzer.doPostInit();
}

float* MainWindow::acquireFFTBuffer(void* ctx) {
    ZoneScoped;
    return gui::waterfall.getFFTBuffer();
}

void MainWindow::releaseFFTBuffer(void* ctx) {
    ZoneScoped;
    gui::waterfall.pushFFT();
}

void MainWindow::vfoAddedHandler(VFOManager::VFO* vfo, void* ctx) {
    ZoneScoped;
    MainWindow* _this = (MainWindow*)ctx;
    std::string name = vfo->getName();
    core::configManager.acquire();
    if (!core::configManager.conf["vfoOffsets"].contains(name)) {
        core::configManager.release();
        return;
    }
    double offset = core::configManager.conf["vfoOffsets"][name];
    core::configManager.release();

    double viewBW = gui::waterfall.getViewBandwidth();
    double viewOffset = gui::waterfall.getViewOffset();

    double viewLower = viewOffset - (viewBW / 2.0);
    double viewUpper = viewOffset + (viewBW / 2.0);

    double newOffset = std::clamp<double>(offset, viewLower, viewUpper);

    sigpath::vfoManager.setCenterOffset(name, _this->initComplete ? newOffset : offset);
}

void MainWindow::resetLayout() {
    ZoneScoped;
    menuWidthLeft = mainWindow_defaultMenuWidth;
    menuWidthRight = mainWindow_defaultMenuWidth;
    newWidthLeft = menuWidthLeft;
    newWidthRight = menuWidthRight;
    fftHeight = mainWindow_defaultDataPanelHeight;
    audioAnalyzerHeight = mainWindow_defaultDataPanelHeight;

    gui::waterfall.setFFTHeight(fftHeight);

    core::configManager.acquire();
    core::configManager.conf["menuWidth"] = menuWidthLeft;
    core::configManager.conf["menuWidthRight"] = menuWidthRight;
    core::configManager.conf["fftHeight"] = fftHeight;
    core::configManager.conf["audioAnalyzerHeight"] = audioAnalyzerHeight;
    core::configManager.release(true);
}

void MainWindow::drawDebugMenu(void* ctx) {
    ZoneScoped;
    MainWindow* _this = (MainWindow*)ctx;

        ImGui::Text("Frame time: %.3f ms/frame", ImGui::GetIO().DeltaTime * 1000.0f);
        ImGui::Text("Framerate: %.1f FPS", ImGui::GetIO().Framerate);
        ImGui::Text("Center Frequency: %.0f Hz", gui::waterfall.getCenterFrequency());
    ImGui::Text("Source name: %s", _this->sourceName.c_str());
    ImGui::Text("ImGui version: %s", ImGui::GetVersion());
    ImGui::Text("OpenGL info: GL_VENDOR = \"%s\"\nGL_RENDERER = \"%s\"\nGL_VERSION = \"%s\"",
                (const char *) glGetString(GL_VENDOR),
                (const char *) glGetString(GL_RENDERER),
                (const char *) glGetString(GL_VERSION));

    ImGui::Checkbox("Show demo window", &_this->showDemoWindow);

        // ImGui::Checkbox("Bypass buffering", &sigpath::iqFrontEnd.inputBuffer.bypass);

        // ImGui::Text("Buffering: %d", (sigpath::iqFrontEnd.inputBuffer.writeCur - sigpath::iqFrontEnd.inputBuffer.readCur + 32) % 32);

        if (ImGui::Button("Test Bug")) {
            flog::error("Will this make the software crash?");
        }

        if (ImGui::Button("Testing something")) {
            gui::menu.order[0].open = true;
            _this->firstMenuRender = true;
        }

        ImGui::Checkbox("WF Single Click", &gui::waterfall.VFOMoveSingleClick);
        ImGui::Checkbox("Lock Menu Order", &gui::menu.locked);
}

void MainWindow::drawDisplaysettingsMenu(void* ctx) {
    ZoneScoped;
    MainWindow* _this = (MainWindow*)ctx;
    if (ImGui::Button("Reset Layout")) {
        _this->resetLayout();
    }
    bool waterfallShown = gui::waterfall.isWaterfallShown();
    if (ImGui::Checkbox("Waterfall", &waterfallShown)) {
        waterfallShown != waterfallShown;
        waterfallShown ? gui::waterfall.showWaterfall() : gui::waterfall.hideWaterfall();
    }

    if (ImGui::Checkbox("Audio Analyzer", &_this->audioAnalyzerVisible)) {
        _this->audioAnalyzerVisible != _this->audioAnalyzerVisible;
    }
}

void MainWindow::draw(ImVec2 size) {
    ZoneScoped;
    ImVec4 textCol = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    float narrowPanelWidth = style::buttonWidth_large + ImGui::GetStyle().ItemSpacing.x * 2 + ImGui::GetStyle().WindowPadding.x * 2;

    ImGui::WaterfallVFO* vfo = NULL;
    if (gui::waterfall.selectedVFO != "") {
        vfo = gui::waterfall.vfos[gui::waterfall.selectedVFO];
    }

    // Handle VFO movement
    if (vfo != NULL) {
        if (vfo->centerOffsetChanged) {
            ZoneScopedN("draw_vfoMoved");
            if (tuningMode == tuner::TUNER_MODE_CENTER) {
                tuner::tune(tuner::TUNER_MODE_CENTER, gui::waterfall.selectedVFO, gui::waterfall.getCenterFrequency() + vfo->generalOffset);
            }
            gui::freqSelect.setFrequency(gui::waterfall.getCenterFrequency() + vfo->generalOffset);
            gui::freqSelect.frequencyChanged = false;
            core::configManager.acquire();
            core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
            core::configManager.release(true);
        }
    }

    sigpath::vfoManager.updateFromWaterfall(&gui::waterfall);

    // Handle selection of another VFO
    if (gui::waterfall.selectedVFOChanged) {
        ZoneScopedN("draw_vfoChanged");
        gui::freqSelect.setFrequency((vfo != NULL) ? (vfo->generalOffset + gui::waterfall.getCenterFrequency()) : gui::waterfall.getCenterFrequency());
        gui::waterfall.selectedVFOChanged = false;
        gui::freqSelect.frequencyChanged = false;
    }

    // Handle change in selected frequency
    if (gui::freqSelect.frequencyChanged) {
        ZoneScopedN("draw_freqChanged");
        gui::freqSelect.frequencyChanged = false;
        tuner::tune(tuningMode, gui::waterfall.selectedVFO, gui::freqSelect.frequency);
        if (vfo != NULL) {
            vfo->centerOffsetChanged = false;
            vfo->lowerOffsetChanged = false;
            vfo->upperOffsetChanged = false;
        }
        core::configManager.acquire();
        core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
        if (vfo != NULL) {
            core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
        }
        core::configManager.release(true);
    }

    // Handle dragging the frequency scale
    if (gui::waterfall.centerFreqMoved) {
        ZoneScopedN("draw_centerFreqChanged");
        gui::waterfall.centerFreqMoved = false;
        sigpath::sourceManager.tune(gui::waterfall.getCenterFrequency());
        if (vfo != NULL) {
            gui::freqSelect.setFrequency(gui::waterfall.getCenterFrequency() + vfo->generalOffset);
        }
        else {
            gui::freqSelect.setFrequency(gui::waterfall.getCenterFrequency());
        }
        core::configManager.acquire();
        core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
        core::configManager.release(true);
    }

    int _fftHeight = gui::waterfall.getFFTHeight();
    if (fftHeight != _fftHeight) {
        fftHeight = _fftHeight;
        core::configManager.acquire();
        core::configManager.conf["fftHeight"] = fftHeight;
        core::configManager.release(true);
    }

    // Top bar
    ImVec2 framePadding = ImGui::GetStyle().WindowPadding;
    framePadding.y = (style::buttonWidth_large - ImGui::CalcTextSize("0").y) / 2.0f + framePadding.y;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, framePadding);
    ImGui::BeginMainMenuBar();
    ImGui::PopStyleVar();

    ImGuiWindow* window = ImGui::GetCurrentWindow();
    float mainMenuBarHeight = window->Size.y + window->WindowBorderSize * 2.0;

    float barContentY = ImGui::GetCursorPosY() + ImGui::GetStyle().WindowPadding.y;

    ImVec2 btnSize(style::buttonWidth_large - style::buttonPadding_large * 2, style::buttonWidth_large - style::buttonPadding_large * 2);

    // General settings
    ImGui::PushID(ImGui::GetID("sdrpp_generalsettingsMenu_btn"));
    ImGui::SetCursorPosY(barContentY);
    if (ImGui::ImageButton(icons::SETTINGS, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol)) {
        showGeneralsettingsMenu = true;
    }
    ImGui::PopID();

    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("General Settings");
    }

    // Display settings
    ImGui::PushID(ImGui::GetID("sdrpp_displaysettingsMenu_btn"));
    ImGui::SetCursorPosY(barContentY);
    if (ImGui::ImageButton(icons::VIEW, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol)) {
        showDisplaysettingsMenu = true;
    }
    ImGui::PopID();

    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Display Settings");
    }

    ImGui::SetCursorPosY(0);
    ImGui::Separator();

    bool tmpPlaySate = playing;
    if (playButtonLocked && !tmpPlaySate) { style::beginDisabled(); }
    ImGui::SetCursorPosY(barContentY);
    if (playing) {
        ImGui::PushID(ImGui::GetID("sdrpp_stop_btn"));
        if (ImGui::ImageButton(icons::STOP, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol) || ImGui::IsKeyPressed(ImGuiKey_End, false)) {
            setPlayState(false);
        }
        ImGui::PopID();
    }
    else { // TODO: Might need to check if there even is a device
        ImGui::PushID(ImGui::GetID("sdrpp_play_btn"));
        if (ImGui::ImageButton(icons::PLAY, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol) || ImGui::IsKeyPressed(ImGuiKey_End, false)) {
            setPlayState(true);
        }
        ImGui::PopID();
    }
    if (playButtonLocked && !tmpPlaySate) { style::endDisabled(); }

    // Handle auto-start
    if (autostart) {
        autostart = false;
        setPlayState(true);
    }

    ImGui::SetCursorPosY(0);
    ImGui::Separator();

    ImGui::SetCursorPosY(barContentY);
    sigpath::sinkManager.showVolumeSlider(gui::waterfall.selectedVFO, "##_sdrpp_main_volume_", 200 * style::uiScale, style::buttonWidth_large - style::buttonPadding_large * 2, style::buttonPadding_large, true);

    ImGui::SetCursorPosY(barContentY);
    if (tuningMode == tuner::TUNER_MODE_CENTER) {
        ImGui::PushID(ImGui::GetID("sdrpp_ena_st_btn"));
        if (ImGui::ImageButton(icons::CENTER_TUNING, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol)) {
            tuningMode = tuner::TUNER_MODE_NORMAL;
            gui::waterfall.VFOMoveSingleClick = false;
            core::configManager.acquire();
            core::configManager.conf["centerTuning"] = false;
            core::configManager.release(true);
        }
        ImGui::PopID();
    }
    else { // TODO: Might need to check if there even is a device
        ImGui::PushID(ImGui::GetID("sdrpp_dis_st_btn"));
        if (ImGui::ImageButton(icons::NORMAL_TUNING, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol)) {
            tuningMode = tuner::TUNER_MODE_CENTER;
            gui::waterfall.VFOMoveSingleClick = true;
            tuner::tune(tuner::TUNER_MODE_CENTER, gui::waterfall.selectedVFO, gui::freqSelect.frequency);
            core::configManager.acquire();
            core::configManager.conf["centerTuning"] = true;
            core::configManager.release(true);
        }
        ImGui::PopID();
    }

    ImGui::SetCursorPosY(barContentY);
    gui::freqSelect.draw();

    int snrOffset = 87.0f * style::uiScale;
    int snrWidth = std::clamp<int>(ImGui::GetWindowSize().x - ImGui::GetCursorPosX() - snrOffset, 100.0f * style::uiScale, 300.0f * style::uiScale);
    int snrPos = std::max<int>(ImGui::GetWindowSize().x - (snrWidth + snrOffset), ImGui::GetCursorPosX());

    ImGui::SetCursorPosX(snrPos);
    ImGui::SetCursorPosY(barContentY + (5.0f * style::uiScale));
    ImGui::SetNextItemWidth(snrWidth);
    ImGui::SNRMeter((vfo != NULL) ? gui::waterfall.selectedVFOSNR : 0);

    // Logo button
    ImGui::SetCursorPosX(ImGui::GetWindowSize().x - style::buttonWidth_large - ImGui::GetStyle().WindowPadding.x);
    ImGui::SetCursorPosY(barContentY);
    if (ImGui::ImageButton(icons::LOGO, ImVec2(style::buttonWidth_large, style::buttonWidth_large), ImVec2(0, 0), ImVec2(1, 1), 0)) {
        showCredits = true;
    }
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        showCredits = false;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        showCredits = false;
    }

    ImGui::EndMainMenuBar();

    // Main window
    ImGui::SetNextWindowPos(ImVec2(0, mainMenuBarHeight));
    ImGui::SetNextWindowSize(ImVec2(size.x, size.y - (mainMenuBarHeight)));
    ImGui::Begin("Main", NULL, WINDOW_FLAGS);

    // Handle waterfall lock (may still be locked later)
    if (showCredits || showGeneralsettingsMenu || showDisplaysettingsMenu || showDemoWindow) {
        goto waterfallLocked;
    }
    if ((bandplanmenu::isExplorerOpen() || bandplanmenu::wasExplorerOpen()) && (bandplanmenu::isExplorerHovered() || bandplanmenu::wasExplorerHovered())) {
        goto waterfallLocked;
    }
    if (hoveringMenuLeft | hoveringMenuRight | hoveringWaterfallBottom) {
        goto waterfallLocked;
    }
    if (grabbingMenuLeft | grabbingMenuRight | grabbingWaterfallBottom) {
        goto waterfallLocked;
    }
    lockWaterfallControls = false;
    goto waterfallUnlocked;
waterfallLocked:
    lockWaterfallControls = true;
waterfallUnlocked:

    // Handle menu resize
    ImVec2 mousePos = ImGui::GetMousePos();
    bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);

    ImVec2 windowPos = ImGui::GetWindowPos();

    ImVec2 dividerVLeftP0(windowPos.x + newWidthLeft, windowPos.y + ImGui::GetWindowContentRegionMin().y);
    ImVec2 dividerVLeftP1(windowPos.x + newWidthLeft, windowPos.y + ImGui::GetWindowContentRegionMax().y);
    ImVec2 dividerVRightP0(windowPos.x + ImGui::GetWindowContentRegionMax().x - newWidthRight, windowPos.y + ImGui::GetWindowContentRegionMin().y);
    ImVec2 dividerVRightP1(windowPos.x + ImGui::GetWindowContentRegionMax().x - newWidthRight, windowPos.y + ImGui::GetWindowContentRegionMax().y);
    ImVec2 dividerHBottomP0(windowPos.x + (showMenuLeft ? menuWidthLeft : narrowPanelWidth) + ImGui::GetStyle().ItemSpacing.x + ImGui::GetStyle().ChildBorderSize, windowPos.y + ImGui::GetWindowContentRegionMax().y - newAudioAnalyzerHeight - ImGui::GetStyle().ChildBorderSize);
    ImVec2 dividerHBottomP1(windowPos.x + (showMenuLeft ? menuWidthLeft : narrowPanelWidth) + ImGui::GetStyle().ItemSpacing.x - ImGui::GetStyle().ChildBorderSize * 2 + waterfallWidth, windowPos.y + ImGui::GetWindowContentRegionMax().y - newAudioAnalyzerHeight - ImGui::GetStyle().ChildBorderSize);

    if (showMenuLeft) {
        if (grabbingMenuLeft) {
            newWidthLeft = mousePos.x;
            newWidthLeft = std::clamp<float>(newWidthLeft, mainWindow_minMenuWidth, ImGui::GetWindowContentRegionMax().x - mainWindow_minMenuWidth);
        }
        hoveringNearMenuLeft = mousePos.x >= dividerVLeftP0.x - edgeHoverNearMargin && mousePos.x <= dividerVLeftP0.x + edgeHoverNearMargin && mousePos.y > dividerVLeftP0.y && mousePos.y < dividerVLeftP1.y;
        if (mousePos.x >= dividerVLeftP0.x - edgeDragMargin && mousePos.x <= dividerVLeftP0.x + edgeDragMargin && mousePos.y > dividerVLeftP0.y && mousePos.y < dividerVLeftP1.y) {
            hoveringMenuLeft = true;
            if (click) {
                grabbingMenuLeft = true;
            }
        }
        else {
            hoveringMenuLeft = false;
        }
        if (!down && grabbingMenuLeft) {
            grabbingMenuLeft = false;
            menuWidthLeft = newWidthLeft;
            core::configManager.acquire();
            core::configManager.conf["menuWidth"] = menuWidthLeft;
            core::configManager.release(true);
        }
    }
    if (showMenuRight) {
        if (grabbingMenuRight) {
            newWidthRight = ImGui::GetWindowContentRegionMax().x - mousePos.x;
            newWidthRight = std::clamp<float>(newWidthRight, mainWindow_minMenuWidth, ImGui::GetWindowContentRegionMax().x - mainWindow_minMenuWidth);
        }
        hoveringNearMenuRight = mousePos.x >= dividerVRightP0.x - edgeHoverNearMargin && mousePos.x <= dividerVRightP0.x + edgeHoverNearMargin && mousePos.y > dividerVRightP0.y && mousePos.y < dividerVRightP1.y;
        if (mousePos.x >= dividerVRightP0.x - edgeDragMargin && mousePos.x <= dividerVRightP0.x + edgeDragMargin && mousePos.y > dividerVRightP0.y && mousePos.y < dividerVRightP1.y) {
            hoveringMenuRight = true;
            if (click) {
                grabbingMenuRight = true;
            }
        }
        else {
            hoveringMenuRight = false;
        }
        if (!down && grabbingMenuRight) {
            grabbingMenuRight = false;
            menuWidthRight = newWidthRight;
            core::configManager.acquire();
            core::configManager.conf["menuWidthRight"] = menuWidthRight;
            core::configManager.release(true);
        }
    }
    if (audioAnalyzerVisible) {
        if (grabbingWaterfallBottom) {
            newAudioAnalyzerHeight = ImGui::GetWindowPos().y + ImGui::GetWindowContentRegionMax().y - mousePos.y;
            newAudioAnalyzerHeight = std::clamp<float>(newAudioAnalyzerHeight, mainWindow_minDataPanelHeight, ImGui::GetWindowContentRegionMax().x - mainWindow_minDataPanelHeight);
        }
        hoveringNearWaterfallBottom = mousePos.y >= dividerHBottomP0.y - edgeHoverNearMargin && mousePos.y <= dividerHBottomP0.y + edgeHoverNearMargin && mousePos.x > dividerHBottomP0.x && mousePos.x < dividerHBottomP1.x;
        if (mousePos.y >= dividerHBottomP0.y - edgeDragMargin && mousePos.y <= dividerHBottomP0.y + edgeDragMargin && mousePos.x > dividerHBottomP0.x && mousePos.x < dividerHBottomP1.x) {
            hoveringWaterfallBottom = true;
            if (click) {
                grabbingWaterfallBottom = true;
            }
        }
        else {
            hoveringWaterfallBottom = false;
        }
        if (!down && grabbingWaterfallBottom) {
            grabbingWaterfallBottom = false;
            audioAnalyzerHeight = newAudioAnalyzerHeight;
            core::configManager.acquire();
            core::configManager.conf["audioAnalyzerHeight"] = audioAnalyzerHeight;
            core::configManager.release(true);
        }
    }

    // Separators
    if (hoveringNearMenuLeft || grabbingMenuLeft) {
        ImGui::GetForegroundDrawList()->AddLine(
            dividerVLeftP0,
            dividerVLeftP1,
            ImGui::GetColorU32(grabbingMenuLeft || hoveringMenuLeft ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator));
    }
    if (hoveringNearMenuRight || grabbingMenuRight) {
        ImGui::GetForegroundDrawList()->AddLine(
            dividerVRightP0,
            dividerVRightP1,
            ImGui::GetColorU32(grabbingMenuRight || hoveringMenuRight ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator));
    }
    if (hoveringNearWaterfallBottom || grabbingWaterfallBottom) {
        ImGui::GetForegroundDrawList()->AddLine(
            dividerHBottomP0,
            dividerHBottomP1,
            ImGui::GetColorU32(grabbingWaterfallBottom || hoveringWaterfallBottom ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator));
    }

    // Cursor
    if (hoveringMenuLeft || hoveringMenuRight) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    } else if (hoveringWaterfallBottom) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    }
    else {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
    }

    // Process menu keybinds
    displaymenu::checkKeybinds();

    // Columns scaling
    float leftPanelWidth = showMenuLeft ? menuWidthLeft : narrowPanelWidth;
    float rightPanelWidth = showMenuRight ? menuWidthRight : narrowPanelWidth;
    float centerPanelWidth = std::max<int>(ImGui::GetWindowContentRegionMax().x - leftPanelWidth - rightPanelWidth, 100.0f * style::uiScale);

    ImGui::Columns(3, "WindowColumns", false);
    ImGui::SetColumnWidth(0, leftPanelWidth);
    ImGui::SetColumnWidth(1, centerPanelWidth);
    ImGui::SetColumnWidth(2, rightPanelWidth);

    // Left menu Column
    if (ImGui::BeginChild("Left Column", ImVec2(0, 0), true, ImGuiWindowFlags_None)) {
        ImVec2 windowSize = ImGui::GetWindowSize();

        ImGui::PushID(ImGui::GetID("sdrpp_leftMenuToggle_btn"));
        int buttonPadding = buttonPadding;
        float buttonImgWidth = style::buttonWidth_large - buttonPadding * 2;
        if (showMenuLeft) {
            ImGui::SetCursorPosX(windowSize.x - style::buttonWidth_large - ImGui::GetStyle().WindowPadding.x);
        }
        else {
            ImGui::SetCursorPosX(windowSize.x / 2.0f - style::buttonWidth_large / 2.0f);
        }
        if (ImGui::ImageButton(showMenuLeft ? icons::LEFT_PANEL_CLOSE : icons::LEFT_PANEL_OPEN, ImVec2(buttonImgWidth, buttonImgWidth), ImVec2(0, 0), ImVec2(1, 1), buttonPadding, ImVec4(0, 0, 0, 0), textCol)) {
            showMenuLeft = !showMenuLeft;
            core::configManager.acquire();
            core::configManager.conf["showMenu"] = showMenuLeft;
            core::configManager.release(true);
        }
        ImGui::PopID();

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s Side Panel", showMenuLeft ? "Close" : "Open");
        }

        if (showMenuLeft) {
            ImGui::Separator();
            ImGui::BeginChild("##column_l_modules");
            if (gui::menu.draw(firstMenuRender, Menu::MenuOption_Location::left)) {
                core::configManager.acquire();
                json arr = json::array();
                for (int i = 0; i < gui::menu.order.size(); i++) {
                    arr[i]["name"] = gui::menu.order[i].name;
                    arr[i]["open"] = gui::menu.order[i].open;
                    arr[i]["location"] = gui::menu.order[i].location;
                }
                core::configManager.conf["menuElements"] = arr;

                // Update enabled and disabled modules
                for (auto [_name, inst] : core::moduleManager.instances) {
                    if (!core::configManager.conf["moduleInstances"].contains(_name)) { continue; }
                    core::configManager.conf["moduleInstances"][_name]["enabled"] = inst.instance->isEnabled();
                }

                core::configManager.release(true);
            }
            ImGui::EndChild();
        }
    }

    ImGui::EndChild();

    // Center Column
    ImGui::NextColumn();

    float windowPadding = ImGui::GetStyle().WindowPadding.x;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("Center Panel", ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    waterfallWidth = ImGui::GetWindowSize().x - narrowPanelWidth + windowPadding * 2 + ImGui::GetStyle().ChildBorderSize * 2;

    ImGui::Columns(2, "CenterPanelColumns", false);
    ImGui::SetColumnWidth(0, waterfallWidth);

    float waterfallHeight = audioAnalyzerVisible ? ImGui::GetWindowContentRegionMax().y - audioAnalyzerHeight : 0;
    ImGui::SetCursorPosX(-ImGui::GetStyle().ChildBorderSize);
    ImGui::BeginChild("Waterfall", ImVec2(waterfallWidth, waterfallHeight));

    gui::waterfall.draw();

    ImGui::EndChild();

    ImGui::PopStyleVar(); // windowpadding

    ImGui::SetCursorPosX(-ImGui::GetStyle().ChildBorderSize);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y - ImGui::GetStyle().ChildBorderSize);
    ImGui::BeginChild("Audio Analyzer", ImVec2(waterfallWidth, 0), true);

    gui::audioAnalyzer.draw();

    ImGui::EndChild();

    ImGui::NextColumn();

    // ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(50, 50, 250, 255));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() - ImGui::GetStyle().ChildBorderSize * 3); // Don't know if this offset is correct, but it works
    ImGui::SetCursorPosY(ImGui::GetStyle().WindowPadding.y);
    if (ImGui::BeginChild("WaterfallControls", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImVec2 windowSize = ImGui::GetWindowSize();
        ImVec2 btnSize(style::buttonWidth_large - style::buttonPadding_large * 2, style::buttonWidth_large - style::buttonPadding_large * 2);

        ImGui::PushID(ImGui::GetID("sdrpp_bandplanExpl_btn"));
        ImGui::SetCursorPosX((windowSize.x - style::buttonWidth_large) / 2.0f);
        if (ImGui::ImageButton(icons::EXPLORE, btnSize, ImVec2(0, 0), ImVec2(1, 1), style::buttonPadding_large, ImVec4(0, 0, 0, 0), textCol)) {
            bandplanmenu::openExplorer();
        }
        ImGui::PopID();

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Bandplan Explorer");
        }

        ImGui::NewLine();

        ImGuiStyle& style = ImGui::GetStyle();

        // Shrink sliders to fit
        float sliderHeight = std::clamp((ImGui::GetContentRegionAvail().y - style.WindowPadding.y - ImGui::GetTextLineHeight() * 6 - style.ItemSpacing.y * 2) / 3, 20.0f * style::uiScale, 150.0f * style::uiScale);
        ImVec2 wfSliderSize(20.0 * style::uiScale, sliderHeight);

        ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - (ImGui::CalcTextSize("Zoom").x / 2.0));
        ImGui::TextUnformatted("Zoom");
        ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - 10 * style::uiScale);

        if (ImGui::VSliderFloat("##_7_", wfSliderSize, &bw, 1.0, 0.0, "")) {
            double factor = (double)bw * (double)bw;

            // Map 0.0 -> 1.0 to 1000.0 -> bandwidth
            double wfBw = gui::waterfall.getBandwidth();
            double delta = wfBw - 1000.0;
            double finalBw = std::min<double>(1000.0 + (factor * delta), wfBw);

            gui::waterfall.setViewBandwidth(finalBw);
            if (vfo != NULL) {
                gui::waterfall.setViewOffset(vfo->centerOffset); // center vfo on screen
            }
        }

        ImGui::NewLine();

        ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - (ImGui::CalcTextSize("Max").x / 2.0));
        ImGui::TextUnformatted("Max");
        ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - 10 * style::uiScale);
        if (ImGui::VSliderFloat("##_8_", wfSliderSize, &fftMax, 0.0, -160.0f, "")) {
            fftMax = std::max<float>(fftMax, fftMin + 10);
            core::configManager.acquire();
            core::configManager.conf["max"] = fftMax;
            core::configManager.release(true);
        }

        ImGui::NewLine();

        ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - (ImGui::CalcTextSize("Min").x / 2.0));
        ImGui::TextUnformatted("Min");
        ImGui::SetCursorPosX((ImGui::GetWindowSize().x / 2.0) - 10 * style::uiScale);
        ImGui::SetItemUsingMouseWheel();
        if (ImGui::VSliderFloat("##_9_", wfSliderSize, &fftMin, 0.0, -160.0f, "")) {
            fftMin = std::min<float>(fftMax - 10, fftMin);
            core::configManager.acquire();
            core::configManager.conf["min"] = fftMin;
            core::configManager.release(true);
        }
    }
    ImGui::EndChild();
    // ImGui::PopStyleColor();

    ImGui::EndColumns();
    ImGui::PopStyleVar(); // cellpadding

    ImGui::EndChild();

    if (!lockWaterfallControls) {
        // Handle arrow keys
        if (vfo != NULL && (gui::waterfall.mouseInFFT || gui::waterfall.mouseInWaterfall)) {
            bool freqChanged = false;
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && !gui::freqSelect.digitHovered) {
                double nfreq = gui::waterfall.getCenterFrequency() + vfo->generalOffset - vfo->snapInterval;
                nfreq = roundl(nfreq / vfo->snapInterval) * vfo->snapInterval;
                tuner::tune(tuningMode, gui::waterfall.selectedVFO, nfreq);
                freqChanged = true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && !gui::freqSelect.digitHovered) {
                double nfreq = gui::waterfall.getCenterFrequency() + vfo->generalOffset + vfo->snapInterval;
                nfreq = roundl(nfreq / vfo->snapInterval) * vfo->snapInterval;
                tuner::tune(tuningMode, gui::waterfall.selectedVFO, nfreq);
                freqChanged = true;
            }
            if (freqChanged) {
                core::configManager.acquire();
                core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
                if (vfo != NULL) {
                    core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
                }
                core::configManager.release(true);
            }
        }

        // Handle scrollwheel
        int wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0 && (gui::waterfall.mouseInFFT || gui::waterfall.mouseInWaterfall)) {
            if (ImGui::IsKeyDown(ImGuiKey_LeftCtrl)) {
                bw = std::clamp<double>(bw - wheel / 10.0, 0.0, 1.0);
                double factor = bw * bw;

                // Map 0.0 -> 1.0 to 1000.0 -> bandwidth
                double wfBw = gui::waterfall.getBandwidth();
                double delta = wfBw - 1000.0;
                double finalBw = std::min<double>(1000.0 + (factor * delta), wfBw);

                gui::waterfall.setViewBandwidth(finalBw);
                if (vfo != NULL) {
                    gui::waterfall.setViewOffset(vfo->centerOffset); // center vfo on screen
                }
            }
            else {
                double nfreq;
                if (vfo != NULL) {
                    // Select factor depending on modifier keys
                    double interval;
                    if (ImGui::IsKeyDown(ImGuiKey_LeftShift)) {
                        interval = vfo->snapInterval * 10.0;
                    }
                    else if (ImGui::IsKeyDown(ImGuiKey_LeftAlt)) {
                        interval = vfo->snapInterval * 0.1;
                    }
                    else {
                        interval = vfo->snapInterval;
                    }

                    nfreq = gui::waterfall.getCenterFrequency() + vfo->generalOffset + (interval * wheel);
                    nfreq = roundl(nfreq / interval) * interval;
                }
                else {
                    nfreq = gui::waterfall.getCenterFrequency() - (gui::waterfall.getViewBandwidth() * wheel / 20.0);
                }
                tuner::tune(tuningMode, gui::waterfall.selectedVFO, nfreq);
                gui::freqSelect.setFrequency(nfreq);
                core::configManager.acquire();
                core::configManager.conf["frequency"] = gui::waterfall.getCenterFrequency();
                if (vfo != NULL) {
                    core::configManager.conf["vfoOffsets"][gui::waterfall.selectedVFO] = vfo->generalOffset;
                }
                core::configManager.release(true);
            }
        }
    }

    // Right menu column
    ImGui::NextColumn();
    if (ImGui::BeginChild("RightMenu", ImVec2(ImGui::GetContentRegionAvail().x + ImGui::GetStyle().CellPadding.x, 0), true, ImGuiWindowFlags_None)) {
        ImVec2 windowSize = ImGui::GetWindowSize();

        ImGui::PushID(ImGui::GetID("sdrpp_rightMenuToggle_btn"));
        int buttonPadding = buttonPadding;
        float buttonImgWidth = style::buttonWidth_large - buttonPadding * 2;
        if (!showMenuRight) {
            ImGui::SetCursorPosX(windowSize.x / 2.0f - style::buttonWidth_large / 2.0f);
        }
        if (ImGui::ImageButton(showMenuRight ? icons::RIGHT_PANEL_CLOSE : icons::RIGHT_PANEL_OPEN, ImVec2(buttonImgWidth, buttonImgWidth), ImVec2(0, 0), ImVec2(1, 1), buttonPadding, ImVec4(0, 0, 0, 0), textCol)) {
            showMenuRight = !showMenuRight;
            core::configManager.acquire();
            core::configManager.conf["showRightMenu"] = showMenuRight;
            core::configManager.release(true);
        }
        ImGui::PopID();

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s Side Panel", showMenuRight ? "Close" : "Open");
        }
        if (showMenuRight) {
            ImGui::Separator();
            ImGui::BeginChild("##column_l_modules");
            if (gui::menu.draw(firstMenuRender, Menu::MenuOption_Location::right)) {
                core::configManager.acquire();
                json arr = json::array();
                for (int i = 0; i < gui::menu.order.size(); i++) {
                    arr[i]["name"] = gui::menu.order[i].name;
                    arr[i]["open"] = gui::menu.order[i].open;
                    arr[i]["location"] = gui::menu.order[i].location;
                }
                core::configManager.conf["menuElements"] = arr;

                // Update enabled and disabled modules
                for (auto [_name, inst] : core::moduleManager.instances) {
                    if (!core::configManager.conf["moduleInstances"].contains(_name)) { continue; }
                    core::configManager.conf["moduleInstances"][_name]["enabled"] = inst.instance->isEnabled();
                }

                core::configManager.release(true);
            }
            ImGui::EndChild();
        }
    }
    ImGui::EndChild();

    if (startedWithMenuClosed) {
        startedWithMenuClosed = false;
    }
    else {
        firstMenuRender = false;
    }

    gui::waterfall.setFFTMin(fftMin);
    gui::waterfall.setFFTMax(fftMax);
    gui::waterfall.setWaterfallMin(fftMin);
    gui::waterfall.setWaterfallMax(fftMax);

    ImGui::End();

    // Popups
    bandplanmenu::drawExplorer();

    if (showGeneralsettingsMenu) {
        gui::settingsMenu.draw(settings_menu::settingsMenuType_regular, &showGeneralsettingsMenu);
    }

    if (showDisplaysettingsMenu) {
        gui::settingsMenu.draw(settings_menu::settingsMenuType_visual, &showDisplaysettingsMenu);
    }

    if (showCredits) {
        credits::show();
    }

    if (showDemoWindow) {
        ImGui::ShowDemoWindow();
    }
}

void MainWindow::setPlayState(bool _playing) {
    ZoneScoped;
    if (_playing == playing) { return; }
    if (_playing) {
        sigpath::iqFrontEnd.flushInputBuffer();
        sigpath::sourceManager.start();
        sigpath::sourceManager.tune(gui::waterfall.getCenterFrequency());
        playing = true;
        onPlayStateChange.emit(true);
    }
    else {
        playing = false;
        onPlayStateChange.emit(false);
        sigpath::sourceManager.stop();
        sigpath::iqFrontEnd.flushInputBuffer();
    }
}

void MainWindow::setViewBandwidthSlider(float bandwidth) {
    ZoneScoped;
    bw = bandwidth;
}

bool MainWindow::sdrIsRunning() {
    ZoneScoped;
    return playing;
}

bool MainWindow::isPlaying() {
    ZoneScoped;
    return playing;
}
int MainWindow::getTuningMode() {
    ZoneScoped;
    return tuningMode;
}

void MainWindow::setFirstMenuRender() {
    ZoneScoped;
    firstMenuRender = true;
}