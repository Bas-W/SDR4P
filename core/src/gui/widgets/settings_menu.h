# pragma once
#include <map>
#include <string>
#include <vector>

namespace settings_menu {
    enum SettingsMenu_Type {
        settingsMenuType_regular,
        settingsMenuType_visual
    };

    class SettingsMenu {
    public:
        SettingsMenu();

        struct MenuItem_t {
            void(*drawHandler)(void* ctx);
            void* ctx;
            bool open;
        };

        void registerEntry(const char* name, SettingsMenu_Type type, bool open, void (*drawHandler)(void* ctx), void* ctx = NULL);
        void removeEntry(const char* name, SettingsMenu_Type type);
        void draw(SettingsMenu_Type type, bool* open);

    private:
        std::map<std::string, MenuItem_t> m_itemsRegular; // Regular settings
        std::map<std::string, MenuItem_t> m_itemsVisual; // Visual settings

        std::vector<std::string> m_itemsRegularOrder;
        std::vector<std::string> m_itemsVisualOrder;
    };
}