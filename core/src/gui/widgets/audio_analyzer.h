#pragma once
#include "audio_analyzer_graphics.h"
#include "imgui.h"
#include "dsp/chain.h"
#include "dsp/stream.h"
#include "dsp/types.h"
#include "dsp/buffer/frame_buffer.h"
#include "dsp/buffer/reshaper.h"
#include "dsp/correction/dc_blocker.h"
#include "dsp/multirate/power_decimator.h"
#include "dsp/sink/handler_sink.h"
#include "gui/colormaps.h"
#include "utils/event.h"
#include "utils/optionlist.h"
#include <memory>
#include <vector>
#include "utils/ring_buffer.h"

#include <atomic>
#include <mutex>
#include <fftw3.h>

namespace audio_analyzer {
    constexpr char shader_fileName[] = "shader.glsl";
    constexpr char shader_info_fileName[] = "info.json";

    constexpr float analyzer_display_size_min = 100.0f;

    constexpr uint32_t fftFreqBinSize_default = 2048;
    constexpr uint32_t fftFreqRate_default = 25;
    constexpr uint32_t fftWaterfallBinCount_default = 256;

    constexpr uint32_t waveformDisp_display_size_min = 32;
    constexpr uint32_t waveformDisp_display_size_max = 4096;
    constexpr uint32_t waveformDisp_display_width_default = 1024;
    constexpr uint32_t waveformDisp_display_height_default = 512;
    constexpr uint32_t waveformDisp_shader_workgroup_width_default = 64;
    constexpr uint32_t waveformDisp_shader_workgroup_height_default = 1;

    constexpr uint32_t fftDisp_display_size_min = 32;
    constexpr uint32_t fftDisp_display_size_max = 4096;
    constexpr uint32_t fftDisp_display_width_default = 1024;
    constexpr uint32_t fftDisp_display_height_default = 256;
    constexpr uint32_t fftDisp_shader_workgroup_width_default = 64;
    constexpr uint32_t fftDisp_shader_workgroup_height_default = 1;

    constexpr uint32_t wfDisp_display_size_min = 32;
    constexpr uint32_t wfDisp_display_size_max = 4096;
    constexpr uint32_t wfDisp_display_width_default = 1024;
    constexpr uint32_t wfDisp_display_height_default = 256;
    constexpr uint32_t wfDisp_shader_workgroup_width_default = 1;
    constexpr uint32_t wfDisp_shader_workgroup_height_default = 64;

    constexpr float fftDisp_val_min_default = -120.0f;
    constexpr float fftDisp_val_max_default = 0.0f;

    constexpr float fftDisp_hold_decay_rate_default = 0.05f; // [DB / ms]
    constexpr float fftDisp_hold_decay_delay_default = 500.0f; // [ms]
    constexpr uint32_t fftDisp_smoothing_rate_default = 5;

    enum DisplayMode {
        DisplayMode_lin,
        DisplayMode_log10,
        DisplayMode_optCount,
    };

    inline const char* DisplayMode_str {"Linear\0Logarithmic\0"};

    enum RenderMode {
        RenderMode_Shader,
        RenderMode_ImPlot,
    };

    inline const char* RenderMode_str {"Shader\0ImPlot\0"};

    struct Shader {
        std::string name;
        std::string description;
        std::string category;
        opengl_helpers::computeShader shader;
    };

    class Processor {
    public:

        ~Processor();

        void init(dsp::stream<dsp::complex_t>* in, double sampleRate, int decimationRatio, bool dcBlocking, int fftSize, double fftRate, void (*fftHandler)(float* data, int count, void* ctx), void* fftHandlerCtx);

        void start();
        void stop();

        void setSampleRate(double sampleRate);

        void readLatestFft(float* dest, size_t count);

        int getFFTSize() const { return m_fftSize; }
        double getEffectiveSampleRate() const { return m_effectiveSR; }

    private:
        double m_sampleRate = 0.0;
        double m_effectiveSR = 0.0;
        double m_fftRate = 0.0;
        int m_decimRatio = 0;
        int m_fftSize = 0;
        int m_nzFFTSize = 0;

        float* m_fftWindowBuf = nullptr;

        fftwf_complex* m_fftInBuf = nullptr;
        fftwf_complex* m_fftOutBuf = nullptr;
        fftwf_plan m_fftwPlan = nullptr;

        std::mutex m_fftDisplayMtx;
        std::vector<float> m_latestFFT;

        dsp::buffer::SampleFrameBuffer<dsp::complex_t> m_inBuf;

        dsp::multirate::PowerDecimator<dsp::complex_t> m_decim;
        dsp::correction::DCBlocker<dsp::complex_t> m_dcBlock;

        dsp::stream<dsp::complex_t> fftIn;
        dsp::chain<dsp::complex_t> m_preproc;
        dsp::buffer::Reshaper<dsp::complex_t> m_reshape;

        dsp::sink::Handler<dsp::complex_t> m_fftSink;

        void (*m_fftHandler)(float* data, int count, void* ctx) = nullptr;
        void* m_fftHandlerCtx = nullptr;

        bool m_init = false;

        static void handler(dsp::complex_t* data, int count, void* ctx);
        void updateFFTPath();

        static inline void genReshapeParams(double sampleRate, int size, double rate, int& skip, int& nzSampCount) {
            int fftInterval = round(sampleRate / rate);
            nzSampCount = std::min<int>(fftInterval, size);
            skip = fftInterval - nzSampCount;
        }
    };

    class Analyzer {
    public:
        Analyzer();
        ~Analyzer();

        void init();

        void initColorMaps(std::shared_ptr<std::map<std::string, colormaps::Map>> colorMaps);
        void initDisplayBuffers(size_t waveformBufSize, size_t waterfallBinCount = fftWaterfallBinCount_default);
        void freeDisplayBuffers();

        void initShaders(const std::shared_ptr<std::vector<std::shared_ptr<Shader>>>& shaders, const std::shared_ptr<std::shared_mutex>& shaderMutex);
        void setWaveformDispTexParams(uint32_t width, uint32_t height);
        void setFftDispTexParams(uint32_t width, uint32_t height);
        void setWfDispTexParams(uint32_t width, uint32_t height);

        void start();
        void stop();

        void setAudioStream(std::string streamName);
        void unsetAudioStream();

        void setMono(bool mono);
        bool isMono();

        void draw(std::function<void()> onClose = nullptr);
    private:
        std::mutex m_mutex;
        std::shared_mutex m_displayBufMutex;

        std::shared_ptr<std::shared_mutex> m_shaderMutex;
        std::shared_ptr<std::vector<std::shared_ptr<Shader>>> m_shaders;

        std::shared_ptr<std::map<std::string, colormaps::Map>> m_colorMaps;
        std::vector<std::string> m_colorMapNames;
        std::string m_colorMapNames_str;
        std::vector<std::uint32_t> m_colorMapValues;

        bool m_mono = true;
        DisplayMode m_displayMode = DisplayMode_lin;
        RenderMode m_renderMode = RenderMode_Shader;
        int m_wfColorMapId = 0;
        size_t m_waveformDisplayBufSize = 0;
        int m_audioStreamId = 0;
        std::string m_audioStreamName;
        uint64_t m_sampleRate = 0;

        std::atomic<float> m_fftMinVal = fftDisp_val_min_default;
        std::atomic<float> m_fftMaxVal = fftDisp_val_max_default;

        std::atomic<float> m_fftHoldDecayRate = fftDisp_hold_decay_rate_default;
        std::atomic<float> m_fftHoldDecayDelay = fftDisp_hold_decay_delay_default;
        uint32_t m_fftSmoothingRate = fftDisp_smoothing_rate_default;

        uint32_t m_waveformDispWidth = waveformDisp_display_width_default;
        uint32_t m_waveformDispHeight = waveformDisp_display_height_default;
        uint32_t m_fftDispWidth = fftDisp_display_width_default;
        uint32_t m_fftDispHeight = fftDisp_display_height_default;
        uint32_t m_wfDispWidth = wfDisp_display_width_default;
        uint32_t m_wfDispHeight = wfDisp_display_height_default;

        uint32_t m_waveformWorkGroupWidth = waveformDisp_shader_workgroup_width_default;
        uint32_t m_waveformWorkGroupHeight = waveformDisp_shader_workgroup_height_default;
        uint32_t m_fftWorkGroupWidth = fftDisp_shader_workgroup_width_default;
        uint32_t m_fftWorkGroupHeight = fftDisp_shader_workgroup_height_default;
        uint32_t m_wfWorkGroupWidth = wfDisp_shader_workgroup_width_default;
        uint32_t m_wfWorkGroupHeight = wfDisp_shader_workgroup_height_default;

        int m_fftSize = fftFreqBinSize_default;
        size_t m_waterfallBinCount = fftWaterfallBinCount_default;

        OptionList<std::string, std::string> m_audioStreams;
        EventHandler<std::string> m_onStreamRegisteredHandler;
        EventHandler<std::string> m_onStreamUnregisteredHandler;

        dsp::stream<dsp::stereo_t> m_dummyStream;
        dsp::stream<dsp::stereo_t>* m_audioStream;

        dsp::sink::Handler<dsp::stereo_t> m_audioSink;
        dsp::stream<dsp::complex_t> m_outStreamL;
        dsp::stream<dsp::complex_t> m_outStreamR;
        std::unique_ptr<Processor> m_processorL;
        std::unique_ptr<Processor> m_processorR;

        rbuf::SharedRingBuffer<float> m_waveformRingBufL;
        rbuf::SharedRingBuffer<float> m_waveformRingBufR;
        rbuf::SharedRingBuffer<float> m_waterfallRingBufL;
        rbuf::SharedRingBuffer<float> m_waterfallRingBufR;

        mutable std::shared_mutex m_fftBufMtxL;
        mutable std::shared_mutex m_fftBufMtxR;

        std::chrono::steady_clock::time_point m_fftHoldLastUpdateL;
        std::chrono::steady_clock::time_point m_fftHoldLastUpdateR;

        float* m_fftBufL = nullptr;
        float* m_fftHoldBufL = nullptr;
        uint32_t* m_fftHoldDelayBufL = nullptr;

        float* m_fftBufR = nullptr;
        float* m_fftHoldBufR = nullptr;
        uint32_t* m_fftHoldDelayBufR = nullptr;

        float* m_waveformDisplayBuf = nullptr;
        float* m_fftWorkBuf = nullptr;
        float* m_waterfallDisplayBuf = nullptr;

        std::shared_ptr<Shader> m_waveformShader = nullptr;
        GLuint m_waveformGpuBufId = 0;
        GLuint m_waveformTexIdL = 0;
        GLuint m_waveformTexIdR = 0;

        std::shared_ptr<Shader> m_fftShader = nullptr;
        GLuint m_fftGpuBufId = 0;
        GLuint m_fftHoldGpuBufId = 0;
        GLuint m_fftTexIdL = 0;
        GLuint m_fftTexIdR = 0;

        std::shared_ptr<Shader> m_wfShader = nullptr;
        GLuint m_wfGpuBufId = 0;
        GLuint m_wfColorMapGpuBufId = 0;
        GLuint m_wfTexIdL = 0;
        GLuint m_wfTexIdR = 0;

        static void audioHandler(dsp::stereo_t* data, int count, void* ctx);

        static void fftHandler(float* data, int count, uint32_t fftSize, std::chrono::steady_clock::time_point* lastUpdate, float holdDecayRate, float holdDecayDelay, float fftMinVal, float* holdBuf, uint32_t* holdDelayBuf);
        static void fftHandlerL(float* data, int count, void* ctx);
        static void fftHandlerR(float* data, int count, void* ctx);

        static void streamRegisteredHandler(std::string name, void* ctx);
        static void streamUnregisteredHandler(std::string name, void* ctx);

        void smoothFftDispBufs();
        void smoothFftDispBuf(rbuf::SharedRingBuffer<float>& ringBuf, float* fftBuf, float* fftWorkBuf, uint32_t size, std::chrono::steady_clock::time_point lastUpdate);

        void setColorMapValues(int idx);

        bool renderWaveformTexture(const float* data, const audio_analyzer_gfx::WaveformShaderInput& shaderInput, GLuint outputTexture);
        bool renderFftTexture(const float* data, const float* holdData, const audio_analyzer_gfx::FftShaderInput& shaderInput, std::shared_mutex& fftBufMutex, GLuint outputTexture);
        bool renderWaterfallTexture(const float* data, const audio_analyzer_gfx::WfShaderInput& shaderInput, GLuint outputTexture);
    };

    class Manager {
    public:

        void init();

        void end();

        void doPostInit();

        void loadShaders(bool clear = false);

        void addAnalyzer();

        void handleAnalyzerRemoval();

        void draw();
        static void drawSettingsMenu_visual(void* ctx);

    private:
        std::shared_ptr<std::shared_mutex> m_shaderMutex;

        std::vector<std::shared_ptr<Analyzer>> m_analyzers;
        std::shared_ptr<OptionList<std::string, std::string>> m_audioStreams;
        std::shared_ptr<std::vector<std::shared_ptr<Shader>>> m_shaders;
        std::shared_ptr<std::vector<std::string>> m_shaderCategories;
        std::shared_ptr<std::map<std::string, colormaps::Map>> m_colorMaps;

        std::vector<std::shared_ptr<Analyzer>> m_analyzersToRemove;
    };
}
