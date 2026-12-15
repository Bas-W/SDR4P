#include "audio_analyzer.h"

#include "core.h"
#include "imgui.h"
#include "implot.h"
#include "gui/colormaps.h"
#include "signal_path/signal_path.h"
#include <filesystem>
#include <fstream>
#include <json.hpp>
#include <utility>

namespace audio_analyzer {
    Processor::~Processor() {
        if (!m_init) { return; }

        stop();

        if (m_fftWindowBuf) {
            dsp::buffer::free(m_fftWindowBuf);
            m_fftWindowBuf = nullptr;
        }

        if (m_fftwPlan) {
            fftwf_destroy_plan(m_fftwPlan);
            m_fftwPlan = nullptr;
        }

        if (m_fftInBuf) {
            fftwf_free(m_fftInBuf);
            m_fftInBuf = nullptr;
        }

        if (m_fftOutBuf) {
            fftwf_free(m_fftOutBuf);
            m_fftOutBuf = nullptr;
        }

        m_init = false;
    }

    void Processor::init(dsp::stream<dsp::complex_t>* in, double sampleRate, int decimationRatio, bool dcBlocking, int fftSize, double fftRate, void (*fftHandler)(float* data, int count, void* ctx), void* fftHandlerCtx) {
        m_sampleRate = sampleRate;
        m_decimRatio = decimationRatio;
        m_fftSize = fftSize;
        m_fftRate = fftRate;
        m_fftHandler = fftHandler;
        m_fftHandlerCtx = fftHandlerCtx;

        m_effectiveSR = m_sampleRate / m_decimRatio;

        m_inBuf.init(in);
        m_decim.init(nullptr, m_decimRatio);
        m_dcBlock.init(nullptr, 50.0 / m_effectiveSR);

        m_preproc.init(&m_inBuf.out);
        m_preproc.addBlock(&m_decim, m_decimRatio > 1);
        m_preproc.addBlock(&m_dcBlock, dcBlocking);

        int skip;
        genReshapeParams(m_effectiveSR, m_fftSize, m_fftRate, skip, m_nzFFTSize);

        m_reshape.init(m_preproc.out, m_fftSize, skip);
        m_fftSink.init(&m_reshape.out, handler, this);

        m_fftWindowBuf = dsp::buffer::alloc<float>(m_nzFFTSize);
        for (int i = 0; i < m_nzFFTSize; i++) {
            m_fftWindowBuf[i] = dsp::window::nuttall(i, m_nzFFTSize);
        }

        m_fftInBuf = static_cast<fftwf_complex*>(fftwf_malloc(m_fftSize * sizeof(fftwf_complex)));
        m_fftOutBuf = static_cast<fftwf_complex*>(fftwf_malloc(m_fftSize * sizeof(fftwf_complex)));
        m_fftwPlan = fftwf_plan_dft_1d(m_fftSize, m_fftInBuf, m_fftOutBuf, FFTW_FORWARD, FFTW_ESTIMATE);

        dsp::buffer::clear(m_fftInBuf, m_fftSize);

        m_init = true;
    }

    void Processor::start() {
        if (!m_init) { return; }

        m_inBuf.start();
        m_preproc.start();
        m_reshape.start();
        m_fftSink.start();
    }

    void Processor::stop() {
        if (!m_init) { return; }

        m_fftSink.stop();
        m_reshape.stop();
        m_preproc.stop();
        m_inBuf.stop();
    }

    void Processor::setSampleRate(double sampleRate) {
        if (!m_init) {
            m_sampleRate = sampleRate;
            return;
        }

        m_dcBlock.tempStop();
        m_reshape.tempStop();
        m_fftSink.tempStop();

        m_sampleRate = sampleRate;
        m_effectiveSR = m_sampleRate / m_decimRatio;
        m_dcBlock.setRate(50.0 / m_effectiveSR);

        updateFFTPath();

        m_dcBlock.tempStart();
        m_reshape.tempStart();
        m_fftSink.tempStart();
    }

    void Processor::readLatestFft(float* dest, size_t count) {
        if (!dest || count == 0) { return; }

        std::lock_guard<std::mutex> lock(m_fftDisplayMtx);

        size_t copyCount = std::min<size_t>(count, m_latestFFT.size());
        std::copy(m_latestFFT.begin(), m_latestFFT.begin() + copyCount, dest);
    }

    void Processor::handler(dsp::complex_t* data, int count, void* ctx) {
        Processor* _this = static_cast<Processor*>(ctx);
        if (!_this || !_this->m_init) { return; }

        dsp::buffer::clear(_this->m_fftInBuf, _this->m_fftSize);

        int copyCount = std::min<int>(count, _this->m_nzFFTSize);

        for (int i = 0; i < copyCount; i++) {
            _this->m_fftInBuf[i][0] = data[i].re * _this->m_fftWindowBuf[i];
            _this->m_fftInBuf[i][1] = data[i].im * _this->m_fftWindowBuf[i];
        }

        fftwf_execute(_this->m_fftwPlan);

        const int usefulBins = _this->m_fftSize / 2;

        std::lock_guard<std::mutex> lock(_this->m_fftDisplayMtx);

        if (_this->m_latestFFT.size() != usefulBins) {
            _this->m_latestFFT.resize(usefulBins);
        }

        for (int i = 0; i < usefulBins; i++) {
            float re = _this->m_fftOutBuf[i][0];
            float im = _this->m_fftOutBuf[i][1];
            float mag = sqrtf((re * re) + (im * im)) / static_cast<float>(_this->m_fftSize);
            _this->m_latestFFT[i] = 20.0f * log10f(mag + 1e-12f);
        }

        _this->m_fftHandler(_this->m_latestFFT.data(), _this->m_latestFFT.size(), _this->m_fftHandlerCtx);
    }

    void Processor::updateFFTPath() {
        int skip;
        genReshapeParams(m_effectiveSR, m_fftSize, m_fftRate, skip, m_nzFFTSize);

        m_reshape.setKeep(m_nzFFTSize);
        m_reshape.setSkip(skip);

        if (m_fftWindowBuf) {
            dsp::buffer::free(m_fftWindowBuf);
        }

        m_fftWindowBuf = dsp::buffer::alloc<float>(m_nzFFTSize);
        for (int i = 0; i < m_nzFFTSize; i++) {
            m_fftWindowBuf[i] = dsp::window::nuttall(i, m_nzFFTSize);
        }

        if (m_fftwPlan) {
            fftwf_destroy_plan(m_fftwPlan);
        }

        if (m_fftInBuf) {
            fftwf_free(m_fftInBuf);
        }

        if (m_fftOutBuf) {
            fftwf_free(m_fftOutBuf);
        }

        m_fftInBuf = static_cast<fftwf_complex*>(fftwf_malloc(m_fftSize * sizeof(fftwf_complex)));
        m_fftOutBuf = static_cast<fftwf_complex*>(fftwf_malloc(m_fftSize * sizeof(fftwf_complex)));
        m_fftwPlan = fftwf_plan_dft_1d(m_fftSize, m_fftInBuf, m_fftOutBuf, FFTW_FORWARD, FFTW_ESTIMATE);

        dsp::buffer::clear(m_fftInBuf, m_fftSize);

        {
            std::lock_guard<std::mutex> lock(m_fftDisplayMtx);
            m_latestFFT.assign(m_fftSize / 2, -120.0f);
        }
    }

    Analyzer::Analyzer() {
        m_audioSink.init(&m_dummyStream, audioHandler, this);
    }

    Analyzer::~Analyzer() {
        stop();
        sigpath::sinkManager.onStreamRegistered.unbindHandler(&m_onStreamRegisteredHandler);
        sigpath::sinkManager.onStreamUnregister.unbindHandler(&m_onStreamUnregisteredHandler);
        unsetAudioStream();
        freeDisplayBuffers();
    }

    void Analyzer::init() {
        std::lock_guard<std::mutex> lock(m_mutex);

        m_audioStreams.clear();
        auto names = sigpath::sinkManager.getStreamNames();
        for (const auto& name : names) {
            m_audioStreams.define(name, name, name);
        }

        m_onStreamRegisteredHandler.ctx = this;
        m_onStreamRegisteredHandler.handler = streamRegisteredHandler;
        sigpath::sinkManager.onStreamRegistered.bindHandler(&m_onStreamRegisteredHandler);
        m_onStreamUnregisteredHandler.ctx = this;
        m_onStreamUnregisteredHandler.handler = streamUnregisteredHandler;
        sigpath::sinkManager.onStreamUnregister.bindHandler(&m_onStreamUnregisteredHandler);

        if (!names.empty()) setAudioStream(names.at(0));

        m_waveformGpuBufId = audio_analyzer_gfx::initGpuBuf();
        m_waveformTexIdL = audio_analyzer_gfx::initTexture2D();
        m_waveformTexIdR = audio_analyzer_gfx::initTexture2D();

        m_fftGpuBufId = audio_analyzer_gfx::initGpuBuf();
        m_fftHoldGpuBufId = audio_analyzer_gfx::initGpuBuf();
        m_fftTexIdL = audio_analyzer_gfx::initTexture2D();
        m_fftTexIdR = audio_analyzer_gfx::initTexture2D();

        m_wfGpuBufId = audio_analyzer_gfx::initGpuBuf();
        m_wfColorMapGpuBufId = audio_analyzer_gfx::initGpuBuf();
        m_wfTexIdL = audio_analyzer_gfx::initTexture2D();
        m_wfTexIdR = audio_analyzer_gfx::initTexture2D();

        m_fftHoldLastUpdateL = std::chrono::steady_clock::now();
        m_fftHoldLastUpdateR = std::chrono::steady_clock::now();
    }

    void Analyzer::initColorMaps(std::shared_ptr<std::map<std::string, colormaps::Map>> colorMaps) {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::lock_guard<std::mutex> lockDispBuf(m_displayBufMutex);
        m_colorMaps = std::move(colorMaps);
        m_colorMapNames.clear();
        m_colorMapNames_str = "";
        for (const auto& [name, map] : *m_colorMaps) {
            m_colorMapNames.push_back(name);
            m_colorMapNames_str += name + '\0';
        }
        setColorMapValues(m_wfColorMapId);
    }

    void Analyzer::initDisplayBuffers(size_t waveformBufSize, size_t waterfallBinCount) {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::lock_guard<std::mutex> lockDispBuf(m_displayBufMutex);
        std::unique_lock<std::shared_mutex> fftBufLockL(m_fftBufMtxL);
        std::unique_lock<std::shared_mutex> fftBufLockR(m_fftBufMtxR);

        m_waveformDisplayBufSize = waveformBufSize;
        m_waterfallBinCount = waterfallBinCount;

        // waveform

        m_waveformRingBufL.init(m_waveformDisplayBufSize);

        m_waveformRingBufR.init(m_waveformDisplayBufSize);

        m_waterfallRingBufL.init(m_waterfallBinCount * m_fftSize / 2);

        m_waterfallRingBufR.init(m_waterfallBinCount * m_fftSize / 2);

        if (m_waveformDisplayBuf) free(m_waveformDisplayBuf);
        m_waveformDisplayBuf = static_cast<float*>(calloc(m_waveformDisplayBufSize, sizeof(float)));

        // fft

        int usableBins = m_fftSize / 2;

        if (m_fftBufL) free(m_fftBufL);
        m_fftBufL = static_cast<float*>(calloc(usableBins, sizeof(float)));

        if (m_fftBufR) free(m_fftBufR);
        m_fftBufR = static_cast<float*>(calloc(usableBins, sizeof(float)));

        if (m_fftHoldBufL) free(m_fftHoldBufL);
        m_fftHoldBufL = static_cast<float*>(calloc(usableBins, sizeof(float)));

        if (m_fftHoldBufR) free(m_fftHoldBufR);
        m_fftHoldBufR = static_cast<float*>(calloc(usableBins, sizeof(float)));

        if (m_fftHoldDelayBufL) free(m_fftHoldDelayBufL);
        m_fftHoldDelayBufL = static_cast<uint32_t*>(calloc(usableBins, sizeof(uint32_t)));

        if (m_fftHoldDelayBufR) free(m_fftHoldDelayBufR);
        m_fftHoldDelayBufR = static_cast<uint32_t*>(calloc(usableBins, sizeof(uint32_t)));

        if (m_fftWorkBuf) free(m_fftWorkBuf);
        m_fftWorkBuf = static_cast<float*>(calloc(usableBins, sizeof(float)));

        if (m_waterfallDisplayBuf) free(m_waterfallDisplayBuf);
        m_waterfallDisplayBuf = static_cast<float*>(calloc(m_waterfallBinCount * usableBins, sizeof(float)));

        audio_analyzer_gfx::setGpuBufParams(m_waveformGpuBufId, m_waveformDisplayBufSize * sizeof(float));
        audio_analyzer_gfx::setGpuBufParams(m_fftGpuBufId, usableBins * sizeof(float));
        audio_analyzer_gfx::setGpuBufParams(m_fftHoldGpuBufId, usableBins * sizeof(float));
        audio_analyzer_gfx::setGpuBufParams(m_wfGpuBufId, m_waterfallBinCount * usableBins * sizeof(float));

        setWaveformDispTexParams(m_waveformDispWidth, m_waveformDispHeight);
        setFftDispTexParams(m_fftDispWidth, m_fftDispHeight);
        setWfDispTexParams(m_wfDispWidth, m_wfDispHeight);
    }

    void Analyzer::freeDisplayBuffers() {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::lock_guard<std::mutex> lockDispBuf(m_displayBufMutex);
        std::unique_lock<std::shared_mutex> fftBufLockL(m_fftBufMtxL);
        std::unique_lock<std::shared_mutex> fftBufLockR(m_fftBufMtxR);

        m_waveformDisplayBufSize = 0;

        m_waveformRingBufL.freeBuf();
        m_waveformRingBufR.freeBuf();

        m_waterfallRingBufL.freeBuf();
        m_waterfallRingBufR.freeBuf();

        if (m_waveformDisplayBuf) {
            free(m_waveformDisplayBuf);
            m_waveformDisplayBuf = nullptr;
        }

        if (m_fftBufL) {
            free(m_fftBufL);
            m_fftBufL = nullptr;
        }

        if (m_fftBufR) {
            free(m_fftBufR);
            m_fftBufR = nullptr;
        }

        if (m_fftHoldBufL) {
            free(m_fftHoldBufL);
            m_fftHoldBufL = nullptr;
        }

        if (m_fftHoldBufR) {
            free(m_fftHoldBufR);
            m_fftHoldBufR = nullptr;
        }

        if (m_fftHoldDelayBufL) {
            free(m_fftHoldDelayBufL);
            m_fftHoldDelayBufL = nullptr;
        }

        if (m_fftHoldDelayBufR) {
            free(m_fftHoldDelayBufR);
            m_fftHoldDelayBufR = nullptr;
        }

        if (m_fftWorkBuf) {
            free(m_fftWorkBuf);
            m_fftWorkBuf = nullptr;
        }

        if (m_waterfallDisplayBuf) {
            free(m_waterfallDisplayBuf);
            m_waterfallDisplayBuf = nullptr;
        }

        audio_analyzer_gfx::freeGpuBuf(&m_waveformGpuBufId);
        audio_analyzer_gfx::freeTexture2D(&m_waveformTexIdL);
        audio_analyzer_gfx::freeTexture2D(&m_waveformTexIdR);

        audio_analyzer_gfx::freeGpuBuf(&m_fftGpuBufId);
        audio_analyzer_gfx::freeGpuBuf(&m_fftHoldGpuBufId);
        audio_analyzer_gfx::freeTexture2D(&m_fftTexIdL);
        audio_analyzer_gfx::freeTexture2D(&m_fftTexIdR);

        audio_analyzer_gfx::freeGpuBuf(&m_wfGpuBufId);
        audio_analyzer_gfx::freeGpuBuf(&m_wfColorMapGpuBufId);
        audio_analyzer_gfx::freeTexture2D(&m_wfTexIdL);
        audio_analyzer_gfx::freeTexture2D(&m_wfTexIdR);
    }

    // @TODO: temporary hack, implement proper system
    void Analyzer::initShaders(const std::shared_ptr<std::vector<std::shared_ptr<Shader>>>& shaders, const std::shared_ptr<std::shared_mutex>& shaderMutex) {
        m_shaderMutex = shaderMutex;
        std::shared_lock<std::shared_mutex> shaderLock(*m_shaderMutex);

        m_shaders = shaders;
        for (int i = 0; i < m_shaders->size(); i++) {
            if (m_shaders->at(i)->name == "Default") {
                if (m_shaders->at(i)->category == "waveform") {
                    m_waveformShader = m_shaders->at(i);
                }
                if (m_shaders->at(i)->category == "fft_line") {
                    m_fftShader = m_shaders->at(i);
                }
                if (m_shaders->at(i)->category == "waterfall") {
                    m_wfShader = m_shaders->at(i);
                }
            }
        }
    }

    void Analyzer::setWaveformDispTexParams(uint32_t width, uint32_t height) {
        audio_analyzer_gfx::setTexture2DParams(m_waveformTexIdL, width, height);
        audio_analyzer_gfx::setTexture2DParams(m_waveformTexIdR, width, height);
    }

    void Analyzer::setFftDispTexParams(uint32_t width, uint32_t height) {
        audio_analyzer_gfx::setTexture2DParams(m_fftTexIdL, width, height);
        audio_analyzer_gfx::setTexture2DParams(m_fftTexIdR, width, height);
    }

    void Analyzer::setWfDispTexParams(uint32_t width, uint32_t height) {
        audio_analyzer_gfx::setTexture2DParams(m_wfTexIdL, width, height);
        audio_analyzer_gfx::setTexture2DParams(m_wfTexIdR, width, height);
    }

    void Analyzer::start() {
        std::lock_guard<std::mutex> lock(m_mutex);

        m_audioSink.start();
    }

    void Analyzer::stop() {
        std::lock_guard<std::mutex> lock(m_mutex);

        m_audioSink.stop();
    }

    /// Doesn't lock mutex automatically
    void Analyzer::setAudioStream(std::string streamName) {
        //@todo: Add ability to update settings of existing processor
        m_audioSink.tempStop();

        unsetAudioStream();

        if (m_audioStreams.empty()) {
            m_audioStreamName.clear();
            return;
        }

        if (!m_audioStreams.keyExists(streamName)) {
            m_audioStreamName.clear();
            return;
        }

        m_audioStream = sigpath::sinkManager.bindStream(streamName);
        if (!m_audioStream) return;

        m_audioStreamName = streamName;
        m_audioStreamId = m_audioStreams.keyId(streamName);
        m_sampleRate = sigpath::sinkManager.getStreamSampleRate(streamName);

        if (!m_processorL) {
            m_processorL = std::make_unique<Processor>();
            m_processorL->init(&m_outStreamL, m_sampleRate, 1, false, fftFreqBinSize_default, fftFreqRate_default, fftHandlerL, this);
            m_processorL->start();
        }
        else {
            m_processorL->setSampleRate(m_sampleRate);
            m_processorL->start();
        }

        if (!m_processorR) {
            m_processorR = std::make_unique<Processor>();
            m_processorR->init(&m_outStreamR, m_sampleRate, 1, false, fftFreqBinSize_default, fftFreqRate_default, fftHandlerR, this);
            m_processorR->start();
        }
        else {
            m_processorR->setSampleRate(m_sampleRate);
            m_processorR->start();
        }

        m_audioSink.setInput(m_audioStream);
        m_audioSink.tempStart();
    }

    /// Doesn't lock mutex automatically
    void Analyzer::unsetAudioStream() {
        if (m_processorL) m_processorL->stop();
        if (m_processorR) m_processorR->stop();
        if (m_audioStreamName.empty() || !m_audioStream) {
            return;
        }
        sigpath::sinkManager.unbindStream(m_audioStreamName, m_audioStream);
        m_audioStreamName.clear();
        m_audioStream = nullptr;
    }

    void Analyzer::setMono(bool mono) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_mono = mono;
    }

    bool Analyzer::isMono() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_mono;
    }

    void Analyzer::draw(std::function<void()> onClose) {
        ZoneScopedN("draw_analyzer");
        std::unique_lock<std::mutex> lock(m_mutex);
        std::shared_lock<std::shared_mutex> shaderLock(*m_shaderMutex);

        bool isMono = m_mono;
        DisplayMode displayMode = m_displayMode;
        bool dispModeChanged = false;
        int wfColorMapId = m_wfColorMapId;
        bool wfColorMapIdChanged = false;
        size_t displayBufSize = m_waveformDisplayBufSize;
        size_t waterfallFreqBinCount = m_waterfallBinCount;
        int fftSize = m_fftSize;
        uint64_t sampleRate = m_sampleRate;
        RenderMode renderMode = m_renderMode;

        ImGui::SetNextItemWidth(150 * style::uiScale);
        if (ImGui::Combo(("Source##analyzer_stream_" + m_audioStreamName).c_str(), &m_audioStreamId, m_audioStreams.txt)) {
            setAudioStream(m_audioStreams.value(m_audioStreamId));
        }

        ImGui::SameLine();

        ImGui::SetNextItemWidth(150 * style::uiScale);

        bool isStereo = !isMono;

        if (ImGui::Checkbox("Stereo##analyzer_stereoMode", &isStereo)) {
            isMono = !isStereo;
            m_mono = isMono;
            setAudioStream(m_audioStreamName);
        }

        ImGui::SameLine();

        ImGui::SetNextItemWidth(150 * style::uiScale);
        if (ImGui::Combo("Render Mode##analyzer_renderMode", reinterpret_cast<int*>(&renderMode), RenderMode_str)) {
            m_renderMode = renderMode;
        }

        if (renderMode == RenderMode_ImPlot) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(150 * style::uiScale);
            if (ImGui::Combo("Freq. Axis Scaling##analyzer_dispMode", reinterpret_cast<int*>(&displayMode), DisplayMode_str)) {
                m_displayMode = displayMode;
                dispModeChanged = true;
            }
        } else {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(150 * style::uiScale);
            if (ImGui::Combo("Waterfall Color Map##analyzer_wfColorMap", reinterpret_cast<int*>(&wfColorMapId), m_colorMapNames_str.c_str())) {
                m_wfColorMapId = wfColorMapId;
                wfColorMapIdChanged = true;
            }
        }

        if (onClose) {
            ImGui::SameLine();
            if (ImGui::Button("Close")) {
                onClose();
            }
        }

        double fftBinHz = static_cast<double>(sampleRate) / static_cast<double>(fftSize);
        int usefulBins = fftSize / 2;

        lock.unlock();

        if (ImGui::BeginChild("##analyzer_disp")) {
            ZoneScopedN("draw_analyzer_disp");
            if (displayBufSize > 0) {
                std::lock_guard<std::mutex> lockDispBuf(m_displayBufMutex);

                if (ImGui::BeginTable("##analyzer_table", 2)) {

                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();

                    if (renderMode == RenderMode_Shader) {
                        ZoneScopedN("draw_analyzer_disp_waveformPlots_shader");

                        ImVec2 spaceAvail = ImGui::GetContentRegionAvail();
                        ImVec2 waveformDispSize;

                        waveformDispSize.x = floor(spaceAvail.x - ImGui::GetStyle().ItemSpacing.x / 2.0f);
                        if (isMono) {
                            waveformDispSize.y = floor(spaceAvail.y);
                        }
                        else {
                            waveformDispSize.y = floor((spaceAvail.y - ImGui::GetStyle().ItemSpacing.y) / 2.0f);
                        }

                        uint32_t newWaveformDispWidth = floor(waveformDispSize.x);
                        uint32_t newWaveformDispHeight = floor(waveformDispSize.y);

                        if (m_waveformDispWidth != newWaveformDispWidth || m_waveformDispHeight != newWaveformDispHeight) {
                            m_waveformDispWidth = std::clamp(newWaveformDispWidth, waveformDisp_display_size_min, waveformDisp_display_size_max);
                            m_waveformDispHeight = std::clamp(newWaveformDispHeight, waveformDisp_display_size_min, waveformDisp_display_size_max);
                            setWaveformDispTexParams(m_waveformDispWidth, m_waveformDispHeight);
                        }

                        if (m_waveformGpuBufId && m_waveformTexIdL && m_waveformShader) {
                            if (m_waveformShader && m_waveformShader->shader.m_shaderProgram) {
                                m_waveformRingBufL.read(m_waveformDisplayBuf, 0, displayBufSize);

                                audio_analyzer_gfx::ComputeShaderParams params{
                                    m_waveformTexIdL,
                                    m_waveformShader->shader.m_shaderProgram,
                                    waveformDisp_shader_workgroup_width_default,
                                    waveformDisp_shader_workgroup_height_default,
                                    m_waveformDispWidth,
                                    m_waveformDispHeight
                                };

                                audio_analyzer_gfx::WaveformShaderInput input{
                                    -1.0f,
                                    1.0f,
                                    0.5f
                                };

                                audio_analyzer_gfx::drawWaveForm(m_waveformDisplayBuf, m_waveformGpuBufId, m_waveformDisplayBufSize, params, input);
                            }
                            ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(m_waveformTexIdL)), waveformDispSize);
                        }
                        if (!isMono) {
                            if (m_waveformGpuBufId && m_waveformTexIdR && m_waveformShader) {
                                if (m_waveformShader->shader.m_shaderProgram) {
                                    m_waveformRingBufR.read(m_waveformDisplayBuf, 0, displayBufSize);

                                    audio_analyzer_gfx::ComputeShaderParams params{
                                        m_waveformTexIdR,
                                        m_waveformShader->shader.m_shaderProgram,
                                        waveformDisp_shader_workgroup_width_default,
                                        waveformDisp_shader_workgroup_height_default,
                                        m_waveformDispWidth,
                                        m_waveformDispHeight
                                    };

                                    audio_analyzer_gfx::WaveformShaderInput input{
                                        -1.0f,
                                        1.0f,
                                        0.5f
                                    };

                                    audio_analyzer_gfx::drawWaveForm(m_waveformDisplayBuf, m_waveformGpuBufId, m_waveformDisplayBufSize, params, input);
                                }
                                ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(m_waveformTexIdR)), waveformDispSize);
                            }
                        }
                    }
                    else {
                        ImVec2 spaceAvail = ImGui::GetContentRegionAvail();
                        static float ratiosWav[] = { 1, 1 };
                        if (ImPlot::BeginSubplots("Waveform##analyzer_waveform_plots", isMono ? 1 : 2, 1, ImVec2(-1.0f, spaceAvail.y - ImGui::GetStyle().ItemSpacing.y),
                                                  ImPlotSubplotFlags_ColMajor | ImPlotSubplotFlags_LinkAllX | ImPlotSubplotFlags_LinkAllY | ImPlotSubplotFlags_NoLegend, isMono ? 0 : ratiosWav)) {
                            ZoneScopedN("draw_analyzer_disp_waveformPlots");
                            if (ImPlot::BeginPlot(isMono ? "##analyzer_plot_waveform_l" : "Left##analyzer_plot_waveform_l", ImVec2(-1.0f, 0))) {
                                ZoneScopedN("draw_analyzer_disp_waveformPlot_0");

                                ImPlot::SetupAxis(ImAxis_X1, NULL, ImPlotAxisFlags_NoDecorations);
                                ImPlot::SetupAxis(ImAxis_Y1, NULL, ImPlotAxisFlags_NoDecorations);

                                ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, displayBufSize);

                                ImPlot::SetupAxesLimits(0, displayBufSize, -1.5, 1.5, ImPlotCond_Once);

                                m_waveformRingBufL.read(m_waveformDisplayBuf, 0, displayBufSize);
                                ImPlot::PlotLine("##analyzer_plot_waveform_l", m_waveformDisplayBuf, displayBufSize);

                                ImPlot::EndPlot();
                            }

                            if (!isMono) {
                                if (ImPlot::BeginPlot("Right##analyzer_plot_waveform_l", ImVec2(-1.0f, 0))) {
                                    ZoneScopedN("draw_analyzer_disp_waveformPlot_1");

                                    ImPlot::SetupAxis(ImAxis_X1, NULL, ImPlotAxisFlags_NoDecorations);
                                    ImPlot::SetupAxis(ImAxis_Y1, NULL, ImPlotAxisFlags_NoDecorations);

                                    ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, 0, displayBufSize);

                                    ImPlot::SetupAxesLimits(0, displayBufSize, -1.5, 1.5, ImPlotCond_Once);

                                    m_waveformRingBufR.read(m_waveformDisplayBuf, 0, displayBufSize);
                                    ImPlot::PlotLine("##analyzer_plot_waveform_r", m_waveformDisplayBuf, displayBufSize);

                                    ImPlot::EndPlot();
                                }
                            }
                            ImPlot::EndSubplots();
                        }
                    }

                    ImGui::TableNextColumn();

                    if (renderMode == RenderMode_Shader) {
                        ZoneScopedN("draw_analyzer_disp_fftPlots_shader");

                        smoothFftDispBufs();

                        ImVec2 spaceAvail = ImGui::GetContentRegionAvail();
                        ImVec2 fftDispSize;
                        ImVec2 wfDispSize;

                        fftDispSize.y = floor(spaceAvail.y / 3.0f - ImGui::GetStyle().ItemSpacing.y * 1.5f);
                        wfDispSize.y = floor(spaceAvail.y - fftDispSize.y - ImGui::GetStyle().ItemSpacing.y * 1.5f);
                        if (isMono) {
                            fftDispSize.x = floor(spaceAvail.x - ImGui::GetStyle().ItemSpacing.x / 2.0f);
                            wfDispSize.x = floor(spaceAvail.x - ImGui::GetStyle().ItemSpacing.x / 2.0f);
                        }
                        else {
                            fftDispSize.x = floor((spaceAvail.x - ImGui::GetStyle().ItemSpacing.x) / 2.0f);
                            wfDispSize.x = floor((spaceAvail.x - ImGui::GetStyle().ItemSpacing.x) / 2.0f);
                        }

                        uint32_t newFftDispWidth = floor(fftDispSize.x);
                        uint32_t newFftDispHeight = floor(fftDispSize.y);
                        uint32_t newWfDispWidth = floor(wfDispSize.x);
                        uint32_t newWfDispHeight = floor(wfDispSize.y);

                        if (m_fftDispWidth != newFftDispWidth || m_fftDispHeight != newFftDispHeight) {
                            m_fftDispWidth = std::clamp(newFftDispWidth, fftDisp_display_size_min, fftDisp_display_size_max);
                            m_fftDispHeight = std::clamp(newFftDispHeight, fftDisp_display_size_min, fftDisp_display_size_max);
                            setFftDispTexParams(m_fftDispWidth, m_fftDispHeight);
                        }

                        if (m_wfDispWidth != newWfDispWidth || m_wfDispHeight != newWfDispHeight) {
                            m_wfDispWidth = std::clamp(newWfDispWidth, wfDisp_display_size_min, wfDisp_display_size_max);
                            m_wfDispHeight = std::clamp(newWfDispHeight, wfDisp_display_size_min, wfDisp_display_size_max);
                            setWfDispTexParams(m_wfDispWidth, m_wfDispHeight);
                        }

                        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetStyle().ItemSpacing.x / 2.0f);

                        // Draw FFT
                        if (m_fftGpuBufId && m_fftTexIdL && m_fftShader) {
                            std::shared_lock<std::shared_mutex> fftBufLockL(m_fftBufMtxL);
                            if (m_fftShader && m_fftShader->shader.m_shaderProgram) {
                                audio_analyzer_gfx::ComputeShaderParams params{
                                    m_fftTexIdL,
                                    m_fftShader->shader.m_shaderProgram,
                                    fftDisp_shader_workgroup_width_default,
                                    fftDisp_shader_workgroup_height_default,
                                    m_fftDispWidth,
                                    m_fftDispHeight
                                };

                                audio_analyzer_gfx::fftShaderInput input{
                                    -120.0f,
                                    0.0f
                                };

                                audio_analyzer_gfx::drawFft(m_fftBufL, m_fftHoldBufL, m_fftGpuBufId, m_fftHoldGpuBufId, usefulBins, params, input);
                            }
                            ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(m_fftTexIdL)), fftDispSize);
                        }
                        if (!isMono) {
                            if (m_fftGpuBufId && m_fftTexIdR && m_fftShader) {
                                std::shared_lock<std::shared_mutex> fftBufLockR(m_fftBufMtxR);
                                if (m_fftShader && m_fftShader->shader.m_shaderProgram) {
                                    audio_analyzer_gfx::ComputeShaderParams params{
                                        m_fftTexIdR,
                                        m_fftShader->shader.m_shaderProgram,
                                        fftDisp_shader_workgroup_width_default,
                                        fftDisp_shader_workgroup_height_default,
                                        m_fftDispWidth,
                                        m_fftDispHeight
                                    };

                                    audio_analyzer_gfx::fftShaderInput input{
                                        -120.0f,
                                        0.0f
                                    };

                                    audio_analyzer_gfx::drawFft(m_fftBufR, m_fftHoldBufR, m_fftGpuBufId, m_fftHoldGpuBufId, usefulBins, params, input);
                                }
                                ImGui::SameLine();
                                ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(m_fftTexIdR)), fftDispSize);
                            }
                        }

                        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetStyle().ItemSpacing.x / 2.0f);

                        // Draw waterfall
                        if (m_wfGpuBufId && m_wfTexIdL && m_wfShader) {
                            if (m_wfShader && m_wfShader->shader.m_shaderProgram) {
                                m_waterfallRingBufL.read(m_waterfallDisplayBuf, 0, waterfallFreqBinCount * usefulBins);
                                audio_analyzer_gfx::ComputeShaderParams params{
                                    m_wfTexIdL,
                                    m_wfShader->shader.m_shaderProgram,
                                    wfDisp_shader_workgroup_width_default,
                                    wfDisp_shader_workgroup_height_default,
                                    m_wfDispWidth,
                                    m_wfDispHeight
                                };

                                audio_analyzer_gfx::wfShaderInput input{
                                    -120.0f,
                                    0.0f
                                };

                                audio_analyzer_gfx::drawWf(m_waterfallDisplayBuf, m_colorMapValues.data(), m_wfGpuBufId, m_wfColorMapGpuBufId, waterfallFreqBinCount * usefulBins, usefulBins, m_colorMapValues.size(), params, input);
                            }
                            ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(m_wfTexIdL)), wfDispSize);
                        }
                        if (!isMono) {
                            if (m_wfGpuBufId && m_wfTexIdR && m_wfShader) {
                                if (m_wfShader && m_wfShader->shader.m_shaderProgram) {
                                    m_waterfallRingBufR.read(m_waterfallDisplayBuf, 0, waterfallFreqBinCount * usefulBins);
                                    audio_analyzer_gfx::ComputeShaderParams params{
                                        m_wfTexIdR,
                                        m_wfShader->shader.m_shaderProgram,
                                        wfDisp_shader_workgroup_width_default,
                                        wfDisp_shader_workgroup_height_default,
                                        m_wfDispWidth,
                                        m_wfDispHeight
                                    };

                                    audio_analyzer_gfx::wfShaderInput input{
                                        -120.0f,
                                        0.0f
                                    };

                                    audio_analyzer_gfx::drawWf(m_waterfallDisplayBuf, m_colorMapValues.data(), m_wfGpuBufId, m_wfColorMapGpuBufId, waterfallFreqBinCount * usefulBins, usefulBins, m_colorMapValues.size(), params, input);
                                }
                                ImGui::SameLine();
                                ImGui::Image(reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(m_wfTexIdR)), wfDispSize);
                            }
                        }
                    }
                    else {
                        ImVec2 spaceAvail = ImGui::GetContentRegionAvail();
                        static float ratiosSpec[] = { 1, 3 };
                        if (ImPlot::BeginSubplots("Spectrum##analyzer_spectrum_plots", 2, isMono ? 1 : 2, ImVec2(-1.0f, spaceAvail.y - ImGui::GetStyle().ItemSpacing.y),
                                                  ImPlotSubplotFlags_ColMajor | ImPlotSubplotFlags_LinkAllX | ImPlotSubplotFlags_NoLegend, ratiosSpec)) {
                            ZoneScopedN("draw_analyzer_disp_fftPlots");

                            if (m_fftBufL && m_processorL) {
                                if (ImPlot::BeginPlot("##analyzer_plot_fft_l", ImVec2(-1.0f, -1.0f))) {
                                    ZoneScopedN("draw_analyzer_disp_fftPlot_0");
                                    m_processorL->readLatestFft(m_fftBufL, usefulBins);

                                    ImPlot::SetupAxis(ImAxis_X1, "Hz", ImPlotAxisFlags_NoLabel | ImPlotAxisFlags_NoTickLabels | ImPlotAxisFlags_NoTickMarks);
                                    ImPlot::SetupAxis(ImAxis_Y1, "dB");

                                    ImPlot::SetupAxisScale(ImAxis_X1, displayMode == DisplayMode_log10 ? ImPlotScale_Log10 : ImPlotScale_Linear);

                                    ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, fftBinHz, sampleRate / 2.0);

                                    ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Once);
                                    ImPlot::SetupAxisLimits(ImAxis_Y1, -120.0, 0.0, ImPlotCond_Once);

                                    if (dispModeChanged) {
                                        ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Always);
                                    }

                                    ImPlot::PlotLine("##analyzer_plot_fft_l", m_fftBufL + 1, usefulBins - 1, fftBinHz);
                                    ImPlot::PlotStems("##analyzer_plot_fft_l",
                                                      m_fftBufL + 1, usefulBins - 1, -120, fftBinHz, 0, ImPlotStemsFlags_None);

                                    ImPlot::EndPlot();
                                }
                            }

                            if (m_waterfallDisplayBuf && m_processorL) {
                                if (ImPlot::BeginPlot("##analyzer_plot_waterfall_l", ImVec2(-1.0f, -1.0f), ImPlotFlags_NoLegend)) {
                                    ZoneScopedN("draw_analyzer_disp_waterfallPlot_0");

                                    m_waterfallRingBufL.read(m_waterfallDisplayBuf, 0, waterfallFreqBinCount * usefulBins);

                                    ImPlot::SetupAxis(ImAxis_Y1, "", ImPlotAxisFlags_NoDecorations);
                                    ImPlot::SetupAxis(ImAxis_X1, "Hz", ImPlotAxisFlags_Foreground);

                                    ImPlot::SetupAxisScale(ImAxis_X1, displayMode == DisplayMode_log10 ? ImPlotScale_Log10 : ImPlotScale_Linear);

                                    ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, fftBinHz, sampleRate / 2.0);
                                    ImPlot::SetupAxisLimitsConstraints(ImAxis_Y1, -1, 0);

                                    ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Once);
                                    ImPlot::SetupAxisLimits(ImAxis_Y1, -1, 0, ImPlotCond_Once);

                                    if (dispModeChanged) {
                                        ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Always);
                                    }

                                    ImPlot::PushColormap(ImPlotColormap_Viridis);

                                    ImPlot::PlotHeatmap("##analyzer_plot_waterfall_l",
                                                        m_waterfallDisplayBuf,
                                                        waterfallFreqBinCount,
                                                        usefulBins,
                                                        -100,
                                                        -10,
                                                        nullptr,
                                                        ImPlotPoint(fftBinHz, 0),
                                                        ImPlotPoint(sampleRate / 2.0, -1),
                                                        ImPlotHeatmapFlags_None);

                                    ImPlot::PopColormap();

                                    ImPlot::EndPlot();
                                }
                            }

                            if (!isMono) {
                                if (m_fftBufR && m_processorR) {
                                    if (ImPlot::BeginPlot("##analyzer_plot_fft_r", ImVec2(-1.0f, -1.0f))) {
                                        ZoneScopedN("draw_analyzer_disp_fftPlot_1");
                                        m_processorR->readLatestFft(m_fftBufR, usefulBins);

                                        ImPlot::SetupAxis(ImAxis_X1, "Hz", ImPlotAxisFlags_NoLabel | ImPlotAxisFlags_NoTickLabels | ImPlotAxisFlags_NoTickMarks);
                                        ImPlot::SetupAxis(ImAxis_Y1, "dB");

                                        ImPlot::SetupAxisScale(ImAxis_X1, displayMode == DisplayMode_log10 ? ImPlotScale_Log10 : ImPlotScale_Linear);

                                        ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, fftBinHz, sampleRate / 2.0);

                                        ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Once);
                                        ImPlot::SetupAxisLimits(ImAxis_Y1, -120.0, 0.0, ImPlotCond_Once);

                                        if (dispModeChanged) {
                                            ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Always);
                                        }

                                        ImPlot::PlotLine("##analyzer_plot_fft_r", m_fftBufR + 1, usefulBins - 1, fftBinHz);
                                        ImPlot::PlotStems("##analyzer_plot_fft_r",
                                                          m_fftBufR + 1, usefulBins - 1, -120, fftBinHz, 0, ImPlotStemsFlags_None);

                                        ImPlot::EndPlot();
                                    }
                                }

                                if (m_waterfallDisplayBuf && m_processorR) {
                                    if (ImPlot::BeginPlot("##analyzer_plot_waterfall_r", ImVec2(-1.0f, -1.0f), ImPlotFlags_NoLegend)) {
                                        ZoneScopedN("draw_analyzer_disp_waterfallPlot_1");

                                        m_waterfallRingBufR.read(m_waterfallDisplayBuf, 0, waterfallFreqBinCount * usefulBins);

                                        ImPlot::SetupAxis(ImAxis_Y1, "", ImPlotAxisFlags_NoDecorations);
                                        ImPlot::SetupAxis(ImAxis_X1, "Hz", ImPlotAxisFlags_Foreground);

                                        ImPlot::SetupAxisScale(ImAxis_X1, displayMode == DisplayMode_log10 ? ImPlotScale_Log10 : ImPlotScale_Linear);

                                        ImPlot::SetupAxisLimitsConstraints(ImAxis_X1, fftBinHz, sampleRate / 2.0);
                                        ImPlot::SetupAxisLimitsConstraints(ImAxis_Y1, -1, 0);

                                        ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Once);
                                        ImPlot::SetupAxisLimits(ImAxis_Y1, -1, 0, ImPlotCond_Once);

                                        if (dispModeChanged) {
                                            ImPlot::SetupAxisLimits(ImAxis_X1, fftBinHz, sampleRate / 2.0, ImPlotCond_Always);
                                        }

                                        ImPlot::PushColormap(ImPlotColormap_Viridis);

                                        ImPlot::PlotHeatmap("##analyzer_plot_waterfall_r",
                                                            m_waterfallDisplayBuf,
                                                            waterfallFreqBinCount,
                                                            usefulBins,
                                                            -100,
                                                            -10,
                                                            nullptr,
                                                            ImPlotPoint(fftBinHz, 0),
                                                            ImPlotPoint(sampleRate / 2.0, -1),
                                                            ImPlotHeatmapFlags_None);

                                        ImPlot::PopColormap();

                                        ImPlot::EndPlot();
                                    }
                                }
                            }
                            ImPlot::EndSubplots();
                        }
                    }
                    ImGui::EndTable();
                }
            }
            else {
                ImGui::Text("no data");
            }
        }
        ImGui::EndChild();

        if (wfColorMapIdChanged) {
            setColorMapValues(wfColorMapId);
        }
    }

    void Analyzer::audioHandler(dsp::stereo_t* data, int count, void* ctx) {
        ZoneScoped;
        Analyzer* _this = static_cast<Analyzer*>(ctx);

        std::lock_guard<std::mutex> lock(_this->m_mutex);

        size_t tempBufSize = std::min(_this->m_waveformDisplayBufSize, static_cast<size_t>(count));

        dsp::complex_t* outL = _this->m_outStreamL.writeBuf;
        dsp::complex_t* outR = _this->m_outStreamR.writeBuf;
        float* tempL = static_cast<float*>(calloc(tempBufSize, sizeof(float)));
        float* tempR = static_cast<float*>(calloc(tempBufSize, sizeof(float)));

        for (int i = 0; i < count; i++) {
            outL[i] = dsp::complex_t{ data[i].l, 0.0f };
            outR[i] = dsp::complex_t{ data[i].r, 0.0f };
            if (i < tempBufSize) {
                tempL[i] = data[i].l;
                tempR[i] = data[i].r;
            }
        }

        _this->m_waveformRingBufL.push(tempL, tempBufSize);
        _this->m_waveformRingBufR.push(tempR, tempBufSize);

        free(tempL);
        free(tempR);

        if (!_this->m_outStreamL.swap(count)) flog::error("audio_analyzer failed to write data to outStreamL");
        if (!_this->m_outStreamR.swap(count)) flog::error("audio_analyzer failed to write data to outStreamL");
    }

    void Analyzer::fftHandler(float* data, int count, uint32_t fftSize, std::chrono::steady_clock::time_point* lastUpdate, float holdDecayRate, float holdDecayDelay, float fftMinVal, float* holdBuf, uint32_t* holdDelayBuf) {
        ZoneScoped;
        uint32_t usefulBins = fftSize / 2;
        if (count != usefulBins) return;
        if (!(data && lastUpdate && holdBuf && holdDelayBuf)) return;

        std::chrono::steady_clock::time_point currentTime = std::chrono::steady_clock::now();
        int32_t timeDiff = abs(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::duration<float>(currentTime - *lastUpdate)).count());

        for (uint32_t i = 0; i < count; i++) {
            holdDelayBuf[i] += timeDiff;
            if (data[i] >= holdBuf[i]) {
                holdBuf[i] = data[i];
                holdDelayBuf[i] = 0;
            } else if (holdDelayBuf[i] > holdDecayDelay && holdDecayDelay > 0.0f) {
                holdBuf[i] = std::max(holdBuf[i] - (float)timeDiff * holdDecayRate, fftMinVal);
            }
        }

        *lastUpdate = std::chrono::steady_clock::now();
    }

    void Analyzer::fftHandlerL(float* data, int count, void* ctx) {
        ZoneScoped;
        Analyzer* _this = static_cast<Analyzer*>(ctx);
        _this->m_waterfallRingBufL.push(data, count);

        std::unique_lock<std::shared_mutex> lck(_this->m_fftBufMtxL);
        fftHandler(data, count, _this->m_fftSize, &_this->m_fftHoldLastUpdateL, _this->m_fftHoldDecayRate.load(), _this->m_fftHoldDecayDelay.load(),
            _this->m_fftMinVal.load() - 1.0f, _this->m_fftHoldBufL, _this->m_fftHoldDelayBufL);
    }

    void Analyzer::fftHandlerR(float* data, int count, void* ctx) {
        ZoneScoped;
        Analyzer* _this = static_cast<Analyzer*>(ctx);
        _this->m_waterfallRingBufR.push(data, count);

        std::unique_lock<std::shared_mutex> lck(_this->m_fftBufMtxR);
        fftHandler(data, count, _this->m_fftSize, &_this->m_fftHoldLastUpdateR, _this->m_fftHoldDecayRate.load(), _this->m_fftHoldDecayDelay.load(),
            _this->m_fftMinVal.load() - 1.0f, _this->m_fftHoldBufR, _this->m_fftHoldDelayBufR);
    }

    void Analyzer::streamRegisteredHandler(std::string name, void* ctx) {
        Analyzer* _this = static_cast<Analyzer*>(ctx);

        // Add new stream to the list
        _this->m_audioStreams.define(name, name, name);

        // If no stream is selected, select new stream. If not, update the menu ID.
        if (_this->m_audioStreamName.empty()) {
            _this->setAudioStream(name);
        }
        else {
            _this->m_audioStreamId = _this->m_audioStreams.keyId(_this->m_audioStreamName);
        }
    }

    void Analyzer::streamUnregisteredHandler(std::string name, void* ctx) {
        Analyzer* _this = static_cast<Analyzer*>(ctx);

        _this->m_audioStreams.undefineKey(name);

        // If the stream is in use, deselect it and reselect default. Otherwise, update ID.
        if (_this->m_audioStreamName == name) {
            _this->setAudioStream("");
        }
        else {
            _this->m_audioStreamId = _this->m_audioStreams.keyId(_this->m_audioStreamName);
        }
    }

    void Analyzer::smoothFftDispBufs() {
        ZoneScoped;

        std::unique_lock<std::shared_mutex> fftBufLockL(m_fftBufMtxL);
        std::unique_lock<std::shared_mutex> fftBufLockR(m_fftBufMtxR);

        uint32_t usableBins = m_fftSize / 2;
        if (m_fftBufL && m_fftHoldBufL && m_fftWorkBuf && usableBins > 0) {
            smoothFftDispBuf(m_waterfallRingBufL, m_fftBufL, m_fftWorkBuf, usableBins, m_fftHoldLastUpdateL);
        }
        if ((!m_mono) && m_fftBufR && m_fftHoldBufR && m_fftWorkBuf && usableBins > 0) {
            smoothFftDispBuf(m_waterfallRingBufR, m_fftBufR, m_fftWorkBuf, usableBins, m_fftHoldLastUpdateL);
        }
    }

    // @TODO: SIMD?
    void Analyzer::smoothFftDispBuf(rbuf::SharedRingBuffer<float>& ringBuf, float* fftBuf, float* fftWorkBuf, uint32_t size, std::chrono::steady_clock::time_point lastUpdate) {
        ZoneScoped;

        if (!(fftBuf && fftWorkBuf && size)) return;

        uint32_t offset = (ringBuf.hasWrapped() ? 0 : ringBuf.getWriteIdx()) - 1;

        ringBuf.read(fftBuf, (int)offset - (int)size, size);
        if (m_fftSmoothingRate) {
            for (uint32_t i = 1; i < m_fftSmoothingRate; i++) {
                ringBuf.read(fftWorkBuf, (int)offset - (int)(size * i), size);
                for (uint32_t j = 0; j < size; j++) {
                    fftBuf[j] = fftBuf[j] + fftWorkBuf[j];
                }
            }
            for (uint32_t i = 0; i < size; i++) {
                fftBuf[i] = fftBuf[i] / m_fftSmoothingRate;
            }
        }
    }

    void Analyzer::setColorMapValues(int idx) {
        if (m_colorMaps->empty() || idx >= m_colorMaps->size()) {
            flog::error("setColorMapValues: invalid idx or empty \"colorMaps\" map");
            return;
        }

        const auto it_map = std::next(m_colorMaps->begin(), idx);

        int entryCount = it_map->second.entryCount;

        m_colorMapValues.clear();
        m_colorMapValues.reserve(entryCount);

        for (int i = 0; i < entryCount; i++) {
            uint32_t color;
            const uint32_t r = static_cast<uint8_t>(it_map->second.map[i * 3]);
            const uint32_t g = static_cast<uint8_t>(it_map->second.map[(i * 3) + 1]);
            const uint32_t b = static_cast<uint8_t>(it_map->second.map[(i * 3) + 2]);

            color = (r << 24) | (g << 16) | (b << 8) | 0xffu;
            m_colorMapValues.push_back(color);
        }

        audio_analyzer_gfx::setGpuBufParams(m_wfColorMapGpuBufId, entryCount * sizeof(uint32_t));
    }

    void Manager::init() {
        flog::info("Initializing Audio Analyzer...");

        m_shaderMutex = std::make_shared<std::shared_mutex>();

        m_colorMaps = std::make_shared<std::map<std::string, colormaps::Map>>(colormaps::maps);
        m_shaders = std::make_shared<std::vector<std::shared_ptr<Shader>>>();
        m_shaderCategories = std::make_shared<std::vector<std::string>>();

        loadShaders(true);
    }

    void Manager::end() {
        m_analyzersToRemove.clear();
        m_analyzers.clear();
    }

    void Manager::doPostInit() {
        return;
    }

    void Manager::loadShaders(bool clear) {
        core::configManager.acquire();
        std::string resDir = core::configManager.conf["resourcesDirectory"];
        core::configManager.release();

        std::string shaderDir = resDir + "/shaders/audio";

        flog::info("Audio Analyzer: loading shaders at \"{}\"", shaderDir);

        if (!std::filesystem::is_directory(shaderDir)) {
            flog::error("Failed to load shaders: shader directory at \"{}\" does not exist or is not a directory", shaderDir);
            return;
        }

        std::unique_lock<std::shared_mutex> shaderLock(*m_shaderMutex);

        if (clear) {
            m_shaders->clear();
            m_shaderCategories->clear();
        }

        for (const auto& dir : std::filesystem::directory_iterator(shaderDir)) {
            std::string category = dir.path().filename().generic_string();
            if (std::find(m_shaderCategories->begin(), m_shaderCategories->end(), category) == m_shaderCategories->end()) {
                m_shaderCategories->push_back(category);
            }

            for (const auto& subDir : std::filesystem::directory_iterator(dir)) {
                std::string shaderDirPath = subDir.path().generic_string();
                std::string shaderFilePath = shaderDirPath + "/" + shader_fileName;
                std::string shaderInfoFilePath = shaderDirPath + "/" + shader_info_fileName;

                flog::info("Loading shader in directory \"{}\"", shaderDirPath);

                if (!std::filesystem::is_regular_file(shaderFilePath)) {
                    flog::error("Failed to load shader in directory \"{}\": no shader file", shaderDirPath);
                    continue;
                }

                if (!std::filesystem::is_regular_file(shaderInfoFilePath)) {
                    flog::error("Failed to load shader in directory \"{}\": no info file", shaderDirPath);
                    continue;
                }

                std::ifstream infoFile(shaderInfoFilePath);
                json data;
                infoFile >> data;
                infoFile.close();

                if (!data.contains("name")) {
                    flog::error("Failed to load shader: info file missing \"name\" key");
                    continue;
                }

                if (!data["name"].is_string()) {
                    flog::error("Failed to load shader: info file \"name\" key is not a string");
                    continue;
                }

                if (!data.contains("description")) {
                    flog::error("Failed to load shader: info file missing \"description\" key");
                    continue;
                }

                if (!data["description"].is_string()) {
                    flog::error("Failed to load shader: info file \"description\" key is not a string");
                    continue;
                }

                std::FILE* shaderFile = fopen(shaderFilePath.c_str(), "r");
                if (!shaderFile) {
                    flog::error("Failed to load shader: shader file could not be loaded");
                    continue;
                }

                std::shared_ptr<Shader> shader = std::make_shared<Shader>();

                // Find existing shader
                for (auto& entry : *m_shaders) {
                    if (entry->name == data["name"] && entry->category == category) {
                        entry->description = data["description"];
                        if (!entry->shader.load(shaderFile)) {
                            flog::error("Failed to load shader: shader program could not be loaded");
                        }
                        goto shaderLoaded;
                    }
                }

                shader->name = data["name"];
                shader->description = data["description"];
                shader->category = category;
                if (!shader->shader.load(shaderFile)) {
                    flog::error("Failed to load shader: shader program could not be loaded");
                } else {
                    m_shaders->push_back(shader);
                }

                shaderLoaded:

                fclose(shaderFile);
            }
        }
    }

    void Manager::addAnalyzer() {
        std::shared_ptr<Analyzer> analyzer = std::make_shared<Analyzer>();
        analyzer->init();
        analyzer->initColorMaps(m_colorMaps);
        analyzer->initShaders(m_shaders, m_shaderMutex);
        analyzer->initDisplayBuffers(240000);
        analyzer->start();
        m_analyzers.push_back(analyzer);
    }

    void Manager::handleAnalyzerRemoval() {
        for (int i = 0; i < m_analyzersToRemove.size(); i++) {
            auto it = std::find(m_analyzers.begin(), m_analyzers.end(), m_analyzersToRemove.at(i));
            if (it != m_analyzers.end()) {
                m_analyzers.erase(it);
                m_analyzersToRemove.erase(m_analyzersToRemove.begin() + i);
                flog::info("Removed analyzer");
            }
        }
    }

    void Manager::draw() {
        handleAnalyzerRemoval();
        ZoneScopedN("draw_analyzer_menu");
        if (ImGui::BeginChild("Audio Analyzer")) {

            if (ImGui::Button("Add Analyzer")) {
                addAnalyzer();
            }

            if (ImGui::BeginChild("Analyzers")) {
                const int count = m_analyzers.size();
                const float heightAvail = ImGui::GetContentRegionAvail().y;
                const float analyzerHeight = std::max(heightAvail / count - ImGui::GetStyle().ItemSpacing.y, analyzer_display_size_min);
                for (int i = 0; i < count; i++) {
                    std::shared_ptr<Analyzer> analyzer = m_analyzers.at(i);
                    if (ImGui::BeginChild(("##analyzer" + std::to_string(i)).c_str(), ImVec2(0, analyzerHeight))) {
                        analyzer->draw([this, analyzer]{this->m_analyzersToRemove.push_back(analyzer);});
                    }
                    ImGui::EndChild();
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();
    }

    void Manager::drawSettingsMenu_visual(void* ctx) {
        Manager* _this = (Manager*)ctx;

        if (ImGui::Button("Reload Shaders")) {
            _this->loadShaders(false);
        }
    }
}