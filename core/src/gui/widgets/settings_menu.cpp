#include "settings_menu.h"

#include "imgui.h"
#include "gui/style.h"

#include <utils/flog.h>

namespace settings_menu {
    SettingsMenu::SettingsMenu() = default;

    void SettingsMenu::registerEntry(const char* name, SettingsMenu_Type type, void (*drawHandler)(void* ctx), void* ctx) {
        if (drawHandler == nullptr) {
            flog::error("Failed to register entry: Invalid input for argument \"drawHandler\"");
            return;
        }

        MenuItem_t item{drawHandler, ctx, true};

        std::map<std::string, MenuItem_t>* map = nullptr;

        switch (type) {
        case settingsMenuType_regular:
            map = &m_itemsRegular;
            break;
        case settingsMenuType_visual:
            map = &m_itemsVisual;
            break;
        }

        if (map == nullptr) {
            flog::error("Failed to register entry: Invalid map pointer");
            return;
        }

        map->insert_or_assign(name, item);
    }

    void SettingsMenu::removeEntry(const char* name, SettingsMenu_Type type) {
        std::map<std::string, MenuItem_t>* map = nullptr;

        switch (type) {
        case settingsMenuType_regular:
            map = &m_itemsRegular;
            break;
        case settingsMenuType_visual:
            map = &m_itemsVisual;
            break;
        }

        if (map == nullptr) {
            flog::error("Failed to remove entry: Invalid map pointer");
            return;
        }

        map->erase(name);
    }

    void SettingsMenu::draw(SettingsMenu_Type type, bool* open) {
        std::map<std::string, MenuItem_t>* map = nullptr;
        std::string menuName;

        switch (type) {
        case settingsMenuType_regular:
            map = &m_itemsRegular;
            menuName = "Settings";
            break;
        case settingsMenuType_visual:
            map = &m_itemsVisual;
            menuName = "Display Settings";
            break;
        }

        ImVec2 viewportSize = ImGui::GetMainViewport()->Size;
        ImGui::SetNextWindowSize(ImVec2(450.0f * style::uiScale, 450.0f * style::uiScale), ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImVec2(viewportSize.x / 2.0f, viewportSize.y / 2.0f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (ImGui::Begin("Display Settings##displaysettingsMenu", open, ImGuiWindowFlags_None)) {
            for (auto& [name, item] : *map) {
                ImGui::SetNextItemOpen(item.open);
                if (ImGui::CollapsingHeader(name.c_str())) {
                    item.open = true;
                    if (item.drawHandler) {
                        item.drawHandler(item.ctx);
                    }
                    ImGui::Separator();
                    ImGui::Spacing();
                }
                else {
                    item.open = false;
                }
            }
        }
        ImGui::End();
    }
}