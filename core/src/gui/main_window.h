#pragma once
#include "widgets/audio_analyzer.h"


#include <fftw3.h>
#include <dsp/types.h>
#include <dsp/stream.h>
#include <signal_path/vfo_manager.h>
#include <string>
#include <utils/event.h>
#include <mutex>
#include <gui/tuner.h>
#include <utils/ring_buffer.h>

#define WINDOW_FLAGS ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoBackground

#ifdef __ANDROID__
const int mainWindow_defaultMenuWidth = 600;
const int mainWindow_defaultDataPanelHeight = 500;
const int mainWindow_minMenuWidth = 500;
const int mainWindow_minDataPanelHeight = 100;
#else
const int mainWindow_defaultMenuWidth = 300;
const int mainWindow_defaultDataPanelHeight = 300;
const int mainWindow_minMenuWidth = 250;
const int mainWindow_minDataPanelHeight = 150;
#endif

class MainWindow {
public:
    void init();
    void draw(ImVec2 size);
    void setViewBandwidthSlider(float bandwidth);
    bool sdrIsRunning();
    void setFirstMenuRender();

    static float* acquireFFTBuffer(void* ctx);
    static void releaseFFTBuffer(void* ctx);

    // TODO: Replace with it's own class
    void setVFO(double freq);

    void setPlayState(bool _playing);
    bool isPlaying();

    int getTuningMode();

    bool lockWaterfallControls = false;
    bool playButtonLocked = false;

    Event<bool> onPlayStateChange;

private:
    static void vfoAddedHandler(VFOManager::VFO* vfo, void* ctx);
    void resetLayout();
    static void drawGeneralsettingsMenu(void* ctx);
    static void drawDisplaysettingsMenu(void* ctx);

    // FFT Variables
    int fftSize = 8192 * 8;
    std::mutex fft_mtx;
    fftwf_complex *fft_in, *fft_out;
    fftwf_plan fftwPlan;

    // GUI Variables
    bool firstMenuRender = true;
    bool startedWithMenuClosed = false;
    float fftMin = -70.0;
    float fftMax = 0.0;
    float bw = 8000000;
    bool playing = false;
    bool showCredits = false;
    std::string audioStreamName = "";
    std::string sourceName = "";
    int menuWidthLeft = mainWindow_defaultMenuWidth;
    int menuWidthRight = mainWindow_defaultMenuWidth;
    int audioAnalyzerHeight = mainWindow_defaultDataPanelHeight;
    bool grabbingMenuLeft = false;
    bool grabbingMenuRight = false;
    bool grabbingWaterfallBottom = false;
    bool hoveringMenuLeft = false;
    bool hoveringMenuRight = false;
    bool hoveringWaterfallBottom = false;
    bool hoveringNearMenuLeft = false;
    bool hoveringNearMenuRight = false;
    bool hoveringNearWaterfallBottom = false;
    bool showMenuLeft = true;
    bool showMenuRight = false;
    bool audioAnalyzerVisible = true;
    bool showGeneralsettingsMenu = false;
    bool showDisplaysettingsMenu = false;
    int newWidthLeft = 300;
    int newWidthRight = 300;
    int newAudioAnalyzerHeight = 300;
    int fftHeight = mainWindow_defaultDataPanelHeight;
    float waterfallWidth = 0;
    int tuningMode = tuner::TUNER_MODE_NORMAL;
    dsp::stream<dsp::complex_t> dummyStream;
    bool showDemoWindow = false;
    int selectedWindow = 0;

    bool initComplete = false;
    bool autostart = false;

    EventHandler<VFOManager::VFO*> vfoCreatedHandler;
};