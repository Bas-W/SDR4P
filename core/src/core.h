#pragma once
#include <config.h>
#include <module.h>
#include <module_com.h>
#include "command_args.h"

namespace shader_manager {
    class ShaderManager;
}

namespace core {
    SDRPP_EXPORT ConfigManager configManager;
    SDRPP_EXPORT ModuleManager moduleManager;
    SDRPP_EXPORT ModuleComManager modComManager;
    SDRPP_EXPORT CommandArgsParser args;
    SDRPP_EXPORT shader_manager::ShaderManager& getShaderManager();

    void setInputSampleRate(double samplerate);
};

int sdrpp_main(int argc, char* argv[]);