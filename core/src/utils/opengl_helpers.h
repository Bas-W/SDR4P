#pragma once
#include "utils/opengl_include_code.h"
#include <cstdio>

#include "flog.h"

namespace opengl_helpers {
    inline GLuint loadComputeShader(std::FILE *file) {
        std::fseek(file, 0, SEEK_END);
        size_t size = std::ftell(file);
        std::rewind(file);

        if (size <= 0) {
            flog::error("Shader file contents invalid");
            return 0;
        }

        char *data = (char *) malloc(size * sizeof(char));
        size_t read = std::fread(data, 1, size, file);

        if (read != size) {
            free(data);
            flog::error("Failed to read complete file");
            return 0;
        }

        GLuint shader_id = 0;
        shader_id = glCreateShader(GL_COMPUTE_SHADER);
        const GLchar *source = data;
        GLint sourceSize = static_cast<GLint>(size);
        glShaderSource(shader_id, 1, &source, &sourceSize);
        glCompileShader(shader_id);

        GLint rslt = GL_FALSE;
        glGetShaderiv(shader_id, GL_COMPILE_STATUS, &rslt);

        if (rslt != GL_TRUE) {
            free(data);
            GLint logLength = 0;
            glGetShaderiv(shader_id, GL_INFO_LOG_LENGTH, &logLength);

            char *log = (char *) malloc((logLength + 1) * sizeof(char));
            glGetShaderInfoLog(shader_id, logLength, nullptr, (GLchar *) log);

            flog::error("Failed to compile shader:\n{}", log);

            free(log);
            glDeleteShader(shader_id);
            return 0;
        }

        free(data);
        return shader_id;
    }

    inline GLuint linkComputeShader(GLuint shader) {
        if (!shader) {
            return 0;
        }
        GLuint program = glCreateProgram();
        glAttachShader(program, shader);
        glLinkProgram(program);

        GLint rslt = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &rslt);

        if (rslt != GL_TRUE) {
            GLint logLength = 0;
            glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);

            char *log = (char *) malloc((logLength + 1) * sizeof(char));
            glGetProgramInfoLog(program, logLength, nullptr, (GLchar *) log);

            flog::error("Failed to link shader:\n{}", log);

            free(log);
            glDeleteProgram(program);
            return 0;
        }

        return program;
    }

    class computeShader {
    public:
        computeShader() {
            m_shaderProgram = 0;
        }

        ~computeShader() {
            unload();
        }

        computeShader(const computeShader &) = delete;

        computeShader &operator=(const computeShader &) = delete;

        bool load(std::FILE *file) {
            GLuint shader = loadComputeShader(file);
            if (shader) {
                GLuint program = linkComputeShader(shader);
                glDeleteShader(shader);
                if (!program) {
                    return false;
                }
                if (m_shaderProgram) {
                    glDeleteProgram(m_shaderProgram);
                    m_shaderProgram = 0;
                }
                m_shaderProgram = program;
                glGetProgramiv(program, GL_COMPUTE_WORK_GROUP_SIZE, m_wgSize);
                return true;
            }
            return false;
        }

        void unload() {
            if (m_shaderProgram) {
                glDeleteProgram(m_shaderProgram);
                m_shaderProgram = 0;
            }
            m_wgSize[0] = 0;
            m_wgSize[1] = 0;
            m_wgSize[2] = 0;
        }

        /** Invalidate shader
         *
         * Resets shader ID, but does not clean up OpenGL objects.
         * This function should only be used if the OpenGL context is no longer valid / doesn't exist.
         */
        void invalidate() {
            m_shaderProgram = 0;
            m_wgSize[0] = 0;
            m_wgSize[1] = 0;
            m_wgSize[2] = 0;
        }

        GLuint getShaderProgram() {
            return m_shaderProgram;
        }

        GLint getWorkgroupSizeX() {
            return m_wgSize[0];
        }

        GLint getWorkgroupSizeY() {
            return m_wgSize[1];
        }

        GLint getWorkgroupSizeZ() {
            return m_wgSize[2];
        }

    private:
        GLuint m_shaderProgram;
        GLint m_wgSize[3] = {};
    };
}
