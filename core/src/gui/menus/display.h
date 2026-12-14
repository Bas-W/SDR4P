#pragma once

namespace displaymenu {
    void init();
    void checkKeybinds();
    void drawFftMenu(void* ctx);
    void drawSnrMenu(void* ctx);
    void drawGeneralMenu(void* ctx);
    void draw(void* ctx);
}