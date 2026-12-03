#pragma once
#include "utils/opengl_helpers.h"

namespace audio_analyzer_gfx {
    struct Shader {
        std::string name;
        opengl_helpers::computeShader shader;
    };

    struct ComputeShaderParams {
        GLuint texture;
        GLuint shader;
        GLuint workGroupSize_x;
        GLuint workGroupSize_y;
        GLuint textureSize_x;
        GLuint textureSize_y;
    };

    struct WaveformShaderInput {
        float minVal;
        float maxVal;
        float overlap;
    };

    struct fftShaderInput {
        float minVal;
        float maxVal;
    };

    struct wfShaderInput {
        float minVal;
        float maxVal;
    };

    GLuint initTexture2D();
    GLuint initGpuBuf();

    void setTexture2DParams(GLuint texture, uint width, uint height);
    void setGpuBufParams(GLuint buf, uint size);

    void freeTexture2D(GLuint* texture);
    void freeGpuBuf(GLuint* buf);

    void drawWaveForm(const float* data, GLuint dataBuffer, size_t size, const ComputeShaderParams& params, const WaveformShaderInput& shaderInp);
    void drawFft(const float* data, const float* holdData, GLuint dataBuffer, GLuint holdDataBuffer, size_t size, const ComputeShaderParams& params, const fftShaderInput& shaderInp);
    void drawWf(const float* data, GLuint dataBuffer, size_t size, size_t rowSize, const ComputeShaderParams& params, const wfShaderInput& shaderInp);
}