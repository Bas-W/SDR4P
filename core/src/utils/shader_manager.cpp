#include "shader_manager.h"

#include "core.h"
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace shader_manager {
    namespace {
        /** Recursive shader loading function
         *
         * Loads shaders in provided dir and runs recursively on all subdirs.
         * @TODO: This feel like garbage, categories could be improved
         *
         * @param rootDirPath absolute path of the search root dir.
         * @param dirRelPath path relative to the search root dir.
         * This also defines the category of the shaders found in this dir.
         */
        void loadShadersInDir(std::string rootDirPath, std::string dirRelPath, std::vector<std::shared_ptr<Shader> > *shaders, std::vector<std::string> *shaderCategories) {
            std::filesystem::path searchDir = std::filesystem::path(rootDirPath + "/" + dirRelPath);

            if (!exists(searchDir)) {
                flog::error("Shader Manager: failed to load; dir \"{}\" does not exist", searchDir.generic_string());
                return;
            }

            std::string shaderFilePath = searchDir.generic_string() + "/" + shader_fileName;
            std::string shaderInfoFilePath = searchDir.generic_string() + "/" + shader_info_fileName;
            std::string category = std::filesystem::path(dirRelPath).parent_path().generic_string();

            try {
                if (std::filesystem::is_regular_file(shaderFilePath) &&
                    std::filesystem::is_regular_file(shaderInfoFilePath)) {
                    flog::info("Shader Manager: shader found in directory \"{}\"", searchDir.generic_string());

                    std::shared_ptr<Shader> shader = std::make_shared<Shader>();

                    std::ifstream infoFile(shaderInfoFilePath);
                    json data;
                    infoFile >> data;
                    infoFile.close();

                    if (!data.contains("name")) {
                        flog::error("Failed to load shader: info file missing \"name\" key");
                        goto shaderLoadEnd;
                    }

                    if (!data["name"].is_string()) {
                        flog::error("Failed to load shader: info file value for key \"name\" is not a string");
                        goto shaderLoadEnd;
                    }

                    if (!data.contains("description")) {
                        flog::error("Failed to load shader: info file missing \"description\" key");
                        goto shaderLoadEnd;
                    }

                    if (!data["description"].is_string()) {
                        flog::error("Failed to load shader: info file value for key \"description\" is not a string");
                        goto shaderLoadEnd;
                    }

                    if (!data.contains("workgroup_dimensions")) {
                        flog::error("Failed to load shader: info file missing \"workgroup_dimensions\" key");
                        goto shaderLoadEnd;
                    }

                    if (!data["workgroup_dimensions"].is_number_unsigned()) {
                        flog::error("Failed to load shader: info file value for key \"workgroup_dimensions\" is not an unsigned integer");
                        goto shaderLoadEnd;
                    }

                    if (data["workgroup_dimensions"].get<uint32_t>() < 1 || data["workgroup_dimensions"].get<uint32_t>() > 2) {
                        flog::error("Failed to load shader: info file value for key \"workgroup_dimensions\" must be 1 or 2");
                        goto shaderLoadEnd;
                    }


                    std::FILE *shaderFile = fopen(shaderFilePath.c_str(), "r");
                    if (!shaderFile) {
                        flog::error("Failed to load shader: shader file could not be loaded");
                        goto shaderLoadEnd;
                    }

                    // Find existing shader
                    for (std::shared_ptr<Shader> &entry: *shaders) {
                        if (entry->name == data["name"] && entry->category == category) {
                            if (!entry->shader.load(shaderFile)) {
                                flog::error("Failed to load shader: shader program could not be loaded");
                            } else {
                                entry->description = data["description"];
                                entry->dimensions = data["workgroup_dimensions"];
                            }
                            goto shaderLoaded;
                        }
                    }

                    if (std::find(shaderCategories->begin(), shaderCategories->end(), category) == shaderCategories->end()) {
                        flog::info("New shader category added: {}", category);
                        shaderCategories->push_back(category);
                    }

                    shader->name = data["name"];
                    shader->description = data["description"];
                    shader->dimensions = data["workgroup_dimensions"];
                    shader->category = category;
                    if (!shader->shader.load(shaderFile)) {
                        flog::error("Failed to load shader: shader program could not be loaded");
                    } else {
                        shaders->push_back(shader);
                    }
                shaderLoaded:
                    fclose(shaderFile);
                }
            } catch (std::exception &e) {
                flog::error("Shader Manager: an error occured;\n{}", e.what());
            }
        shaderLoadEnd:

            for (const auto &subDir: std::filesystem::directory_iterator(searchDir)) {
                if (subDir.is_directory()) {
                    loadShadersInDir(rootDirPath, dirRelPath + "/" + subDir.path().filename().generic_string(),
                                     shaders, shaderCategories);
                }
            }
        }
    }

    ShaderManager::ShaderManager() {
        m_shaders = std::make_shared<std::vector<std::shared_ptr<Shader> > >();
        m_shaderCategories = std::make_shared<std::vector<std::string> >();
    }

    void ShaderManager::init() const {
        clearShaders();
        loadShaders();
    }

    /** Reload shaders
     *
     */
    void ShaderManager::reloadShaders() {
        loadShaders();
    }

    /** Unload shader
     *
     * Unloads all OpenGL objects
     */
    void ShaderManager::unloadShaders() {
        for (auto &shader: *m_shaders) {
            shader->shader.unload();
        }
    }

    /** Invalidate shaders
     *
     * Resets all shader ID's, but does not clean up OpenGL objects.
     * This function should only be used if the OpenGL context is no longer valid / doesn't exist
     */
    void ShaderManager::invalidateShaders() {
        for (auto &shader: *m_shaders) {
            shader->shader.invalidate();
        }
    }

    std::vector<std::string> ShaderManager::getCategories() const {
        return *m_shaderCategories;
    }

    std::shared_ptr<Shader> ShaderManager::getShader(const std::string &name, const std::string &category) const {
        for (auto &shader: *m_shaders) {
            if (shader->name == name && shader->category == category) {
                return shader;
            }
        }
        return nullptr;
    }

    void ShaderManager::loadShaders() const {
        core::configManager.acquire();
        std::string resDir = core::configManager.conf["resourcesDirectory"];
        core::configManager.release();

        std::string shaderDir = resDir + "/" + shader_dirName;

        flog::info("Shader Manager: loading shaders at \"{}\"", shaderDir);

        try {
            for (const auto &dir: std::filesystem::directory_iterator(shaderDir)) {
                loadShadersInDir(shaderDir, dir.path().filename().generic_string(), m_shaders.get(), m_shaderCategories.get());
            }
        } catch (std::exception &e) {
            flog::error("Shader Manager: an error occured;\n{}", e.what());
        }
    }

    void ShaderManager::clearShaders() const {
        m_shaders->clear();
        m_shaderCategories->clear();
    }
}
