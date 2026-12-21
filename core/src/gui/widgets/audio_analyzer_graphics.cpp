#include "audio_analyzer_graphics.h"
#include "Tracy.hpp"

namespace audio_analyzer_gfx {
    GLuint initTexture2D() {
        ZoneScoped;

        GLuint texture = 0;

        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);

        return texture;
    }

    GLuint initGpuBuf() {
        ZoneScoped;

        GLuint buf = 0;

        glGenBuffers(1, &buf);
        glBindBuffer(GL_ARRAY_BUFFER, buf);
        glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        return buf;
    }

    void setTexture2DParams(GLuint& texture, const uint32_t width, const uint32_t height) {
        ZoneScoped;

        if (!texture) return;

#ifdef __ANDROID__
        // OpenGL ES 3.1+ doesn't allow mutable textures.
        // Thus, textures need to be re-created when their attributes are changed.
        GLuint newTexture = initTexture2D();
        glBindTexture(GL_TEXTURE_2D, newTexture);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glBindTexture(GL_TEXTURE_2D, 0);

        glDeleteTextures(1, &texture);
        texture = newTexture;
#else
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RGBA8,
            static_cast<int>(width),
            static_cast<int>(height),
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            nullptr
        );
        glBindTexture(GL_TEXTURE_2D, 0);
#endif
    }

    /** Set GPU buffer parameters
     *
     * @param buf Buffer ID
     * @param size Size in bytes
     */
    void setGpuBufParams(GLuint buf, uint32_t size) {
        ZoneScoped;

        if (!buf) return;
        glBindBuffer(GL_ARRAY_BUFFER, buf);
        glBufferData(GL_ARRAY_BUFFER, size, nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void freeTexture2D(GLuint *texture) {
        ZoneScoped;

        if (!texture) return;

        if (*texture != 0) {
            glDeleteTextures(1, texture);
            *texture = 0;
        }
    }

    void freeGpuBuf(GLuint *buf) {
        ZoneScoped;

        if (!buf) return;

        if (*buf != 0) {
            glDeleteBuffers(1, buf);
            *buf = 0;
        }
    }

    /** Renders audio waveform
     *
     * Renders an audio waveform based on the provided sample data, using a shader.
     *
     * @param data Pointer to the sample data
     * @param dataBuffer ID of the Opengl buffer for the sample data
     * @param size Size of sample data buffer (# of samples)
     * @param params Parameters for shader handling
     * @param shaderInp Input (settings) to pass to the shader
     */
    void drawWaveForm(const float *data, GLuint dataBuffer, const size_t size, const ComputeShaderParams &params, const WaveformShaderInput &shaderInp) {
        ZoneScoped;

        if (!data || !size || !dataBuffer || !params.texture || !params.shader) {
            return;
        }

        GLuint shader = params.shader->shader.getShaderProgram();

        GLint wgSize[3] = {
            params.shader->shader.getWorkgroupSizeX(),
            params.shader->shader.getWorkgroupSizeY(),
            params.shader->shader.getWorkgroupSizeZ()
        };

        if (!shader) { return; }

        if (wgSize[0] <= 0 || wgSize[1] <= 0 || wgSize[2] <= 0) { return; }

        glUseProgram(shader);

        glUniform1i(glGetUniformLocation(shader, "sampleCount"), static_cast<GLint>(size));
        glUniform1f(glGetUniformLocation(shader, "minVal"), shaderInp.minVal);
        glUniform1f(glGetUniformLocation(shader, "maxVal"), shaderInp.maxVal);
        glUniform1f(glGetUniformLocation(shader, "overlapRatio"), shaderInp.overlap);

        glBindTexture(GL_TEXTURE_2D, params.texture);
        glBindImageTexture(
            0,
            params.texture,
            0,
            GL_FALSE,
            0,
            GL_WRITE_ONLY,
            GL_RGBA8
        );

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, dataBuffer);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, size * sizeof(float), data);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, dataBuffer);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

        int groupsX = params.shader->dimensions > 0 ? (params.textureSize_x + wgSize[0] - 1) / wgSize[0] : 1;
        int groupsY = params.shader->dimensions > 1 ? (params.textureSize_y + wgSize[1] - 1) / wgSize[1] : 1;
        int groupsZ = 1;

        glDispatchCompute(groupsX, groupsY, groupsZ);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    /** Renders audio fft
     *
     * Renders an audio fft based on the provided sample data, using a shader.
     *
     * @param data Pointer to the sample data
     * @param holdData Pointer to the peak hold data
     * @param dataBuffer ID of the Opengl buffer for the sample data
     * @param holdDataBuffer ID of the Opengl buffer for the peak hold data
     * @param size Size of sample data buffer (# of samples)
     * @param params Parameters for shader handling
     * @param shaderInp Input (settings) to pass to the shader
     */
    void drawFft(const float *data, const float *holdData, GLuint dataBuffer, GLuint holdDataBuffer, size_t size, const ComputeShaderParams &params, const FftShaderInput &shaderInp) {
        ZoneScoped;

        if (!data || !holdData || !dataBuffer || !holdDataBuffer || !size || !params.texture || !params.shader) {
            return;
        }

        GLuint shader = params.shader->shader.getShaderProgram();

        GLint wgSize[3] = {
            params.shader->shader.getWorkgroupSizeX(),
            params.shader->shader.getWorkgroupSizeY(),
            params.shader->shader.getWorkgroupSizeZ()
        };

        if (!shader) { return; }

        if (wgSize[0] <= 0 || wgSize[1] <= 0 || wgSize[2] <= 0) { return; }

        glUseProgram(shader);

        glUniform1i(glGetUniformLocation(shader, "sampleCount"), static_cast<GLint>(size));
        glUniform1f(glGetUniformLocation(shader, "minVal"), shaderInp.minVal);
        glUniform1f(glGetUniformLocation(shader, "maxVal"), shaderInp.maxVal);
        glUniform1f(glGetUniformLocation(shader, "minFreq"), shaderInp.minFreq);
        glUniform1f(glGetUniformLocation(shader, "maxFreq"), shaderInp.maxFreq);
        glUniform1i(glGetUniformLocation(shader, "logScale"), shaderInp.logScale);

        glBindTexture(GL_TEXTURE_2D, params.texture);
        glBindImageTexture(
            0,
            params.texture,
            0,
            GL_FALSE,
            0,
            GL_WRITE_ONLY,
            GL_RGBA8
        );

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, dataBuffer);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, size * sizeof(float), data);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, dataBuffer);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, holdDataBuffer);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, size * sizeof(float), holdData);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, holdDataBuffer);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

        int groupsX = params.shader->dimensions > 0 ? (params.textureSize_x + wgSize[0] - 1) / wgSize[0] : 1;
        int groupsY = params.shader->dimensions > 1 ? (params.textureSize_y + wgSize[1] - 1) / wgSize[1] : 1;
        int groupsZ = 1;

        glDispatchCompute(groupsX, groupsY, groupsZ);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    /** Renders audio waterfall
     *
     * Renders a frequency domain waterfall display based on the provided sample data, using a shader.
     *
     * @param data Pointer to the sample data
     * @param colorMapData Pointer to the color map to be used
     * @param dataBuffer ID of the OpenGL buffer for the sample data
     * @param colorMapBuffer ID of the OpenGL buffer for the color map
     * @param size Size of sample data buffer (# of samples)
     * @param rowSize # of samples per waterfall row (should equal fft binsize)
     * @param colorMapSize # of elements in the color map
     * @param params Parameters for shader handling
     * @param shaderInp Input (settings) to pass to the shader
     */
    void drawWf(const float *data, const uint32_t *colorMapData, GLuint dataBuffer, GLuint colorMapBuffer, size_t size, size_t rowSize, size_t colorMapSize, const ComputeShaderParams &params, const WfShaderInput &shaderInp) {
        ZoneScoped;

        if (!data || !dataBuffer || !size || !params.texture || !params.shader) {
            return;
        }

        GLuint shader = params.shader->shader.getShaderProgram();

        GLint wgSize[3] = {
            params.shader->shader.getWorkgroupSizeX(),
            params.shader->shader.getWorkgroupSizeY(),
            params.shader->shader.getWorkgroupSizeZ()
        };

        if (!shader) { return; }

        if (wgSize[0] <= 0 || wgSize[1] <= 0 || wgSize[2] <= 0) { return; }

        glUseProgram(shader);

        glUniform1i(glGetUniformLocation(shader, "rows"), static_cast<GLint>(size / rowSize));
        glUniform1i(glGetUniformLocation(shader, "rowSize"), static_cast<GLint>(rowSize));
        glUniform1i(glGetUniformLocation(shader, "colorMapSize"), static_cast<GLint>(colorMapSize));
        glUniform1f(glGetUniformLocation(shader, "minVal"), shaderInp.minVal);
        glUniform1f(glGetUniformLocation(shader, "maxVal"), shaderInp.maxVal);
        glUniform1f(glGetUniformLocation(shader, "minFreq"), shaderInp.minFreq);
        glUniform1f(glGetUniformLocation(shader, "maxFreq"), shaderInp.maxFreq);
        glUniform1i(glGetUniformLocation(shader, "logScale"), shaderInp.logScale);

        glBindTexture(GL_TEXTURE_2D, params.texture);
        glBindImageTexture(
            0,
            params.texture,
            0,
            GL_FALSE,
            0,
            GL_WRITE_ONLY,
            GL_RGBA8
        );

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, dataBuffer);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, size * sizeof(float), data);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, dataBuffer);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, colorMapBuffer);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, colorMapSize * sizeof(uint32_t), colorMapData);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, colorMapBuffer);

        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

        int groupsX = params.shader->dimensions > 0 ? (params.textureSize_x + wgSize[0] - 1) / wgSize[0] : 1;
        int groupsY = params.shader->dimensions > 1 ? (params.textureSize_y + wgSize[1] - 1) / wgSize[1] : 1;
        int groupsZ = 1;

        glDispatchCompute(groupsX, groupsY, groupsZ);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }
}
