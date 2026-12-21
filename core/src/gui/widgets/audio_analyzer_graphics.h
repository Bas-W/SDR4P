#pragma once
#include "utils/opengl_helpers.h"
#include "utils/shader_manager.h"

namespace audio_analyzer_gfx {
    struct ComputeShaderParams {
        GLuint texture;
        GLuint textureSize_x;
        GLuint textureSize_y;
        std::shared_ptr<shader_manager::Shader> shader;
    };

    struct WaveformShaderInput {
        float minVal;
        float maxVal;
        float overlap;
    };

    struct FftShaderInput {
        float minVal;
        float maxVal;
        float minFreq;
        float maxFreq;
        bool logScale;
    };

    struct WfShaderInput {
        float minVal;
        float maxVal;
        float minFreq;
        float maxFreq;
        bool logScale;
    };

    GLuint initTexture2D();
    GLuint initGpuBuf();

    void setTexture2DParams(GLuint& texture, uint32_t width, uint32_t height);
    void setGpuBufParams(GLuint buf, uint32_t size);

    void freeTexture2D(GLuint* texture);
    void freeGpuBuf(GLuint* buf);

    void drawWaveForm(const float* data, GLuint dataBuffer, size_t size, const ComputeShaderParams& params, const WaveformShaderInput& shaderInp);
    void drawFft(const float* data, const float* holdData, GLuint dataBuffer, GLuint holdDataBuffer, size_t size, const ComputeShaderParams& params, const FftShaderInput& shaderInp);
    void drawWf(const float* data, const uint32_t* colorMapData, GLuint dataBuffer, GLuint colorMapBuffer, size_t size, size_t rowSize, size_t colorMapSize, const ComputeShaderParams& params, const WfShaderInput& shaderInp);
}
