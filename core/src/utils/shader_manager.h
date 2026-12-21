#pragma once
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include "opengl_helpers.h"

//@TODO: Add refresh signal to reload shaders down the line

namespace shader_manager {
    constexpr char shader_dirName[] = "shaders";
    constexpr char shader_fileName[] = "shader.glsl";
    constexpr char shader_info_fileName[] = "info.json";

    struct Shader {
        std::string name;
        std::string description;
        std::string category;
        uint32_t dimensions = 1;
        opengl_helpers::computeShader shader;
    };

    class ShaderManager {
    public:
        ShaderManager();

        void init() const;

        void reloadShaders();

        void unloadShaders();

        void invalidateShaders();

        std::vector<std::string> getCategories() const;

        std::shared_ptr<Shader> getShader(const std::string &name, const std::string &category) const;
    private:
        std::shared_ptr<std::vector<std::shared_ptr<Shader>>> m_shaders;
        std::shared_ptr<std::vector<std::string>> m_shaderCategories;

        void loadShaders() const;
        void clearShaders() const;
    };
}
