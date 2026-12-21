#pragma once
#include <imgui/imgui.h>
#include <string>

#include <utils/opengl_include_code.h>

namespace icons {
    extern ImTextureID LOGO;
    extern ImTextureID PLAY;
    extern ImTextureID STOP;
    extern ImTextureID MENU;
    extern ImTextureID MUTED;
    extern ImTextureID UNMUTED;
    extern ImTextureID NORMAL_TUNING;
    extern ImTextureID CENTER_TUNING;
    extern ImTextureID EXPLORE;
    extern ImTextureID LEFT_PANEL_CLOSE;
    extern ImTextureID LEFT_PANEL_OPEN;
    extern ImTextureID RIGHT_PANEL_CLOSE;
    extern ImTextureID RIGHT_PANEL_OPEN;
    extern ImTextureID VIEW;
    extern ImTextureID SETTINGS;
    extern ImTextureID ADD;

    GLuint loadTexture(std::string path);
    bool load(std::string resDir);
}