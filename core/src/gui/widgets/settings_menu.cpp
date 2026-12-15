#include "settings_menu.h"

#include "imgui.h"
#include "gui/style.h"

#include <utils/flog.h>

namespace settings_menu {
    SettingsMenu::SettingsMenu() = default;

    void SettingsMenu::registerEntry(const char* name, SettingsMenu_Type type, bool open, void (*drawHandler)(void* ctx), void* ctx) {
        if (drawHandler == nullptr) {
            flog::error("Failed to register entry: Invalid input for argument \"drawHandler\"");
            return;
        }

        MenuItem_t item{ drawHandler, ctx, open };

        std::map<std::string, MenuItem_t>* map = nullptr;
        std::vector<std::string>* orderVec = nullptr;

        switch (type) {
        case settingsMenuType_regular:
            map = &m_itemsRegular;
            orderVec = &m_itemsRegularOrder;
            break;
        case settingsMenuType_visual:
            map = &m_itemsVisual;
            orderVec = &m_itemsVisualOrder;
            break;
        }

        map->insert_or_assign(name, item);
        if (std::find(orderVec->begin(), orderVec->end(), name) == orderVec->end()) {
            orderVec->push_back(name);
        }
    }

    void SettingsMenu::removeEntry(const char* name, SettingsMenu_Type type) {
        std::map<std::string, MenuItem_t>* map = nullptr;
        std::vector<std::string>* orderVec = nullptr;

        switch (type) {
        case settingsMenuType_regular:
            map = &m_itemsRegular;
            orderVec = &m_itemsRegularOrder;
            break;
        case settingsMenuType_visual:
            map = &m_itemsVisual;
            orderVec = &m_itemsVisualOrder;
            break;
        }

        map->erase(name);
    }

    void SettingsMenu::draw(SettingsMenu_Type type, bool* open) {
        std::string menuName;

        std::map<std::string, MenuItem_t>* map = nullptr;
        std::vector<std::string>* orderVec = nullptr;

        switch (type) {
        case settingsMenuType_regular:
            menuName = "Settings##generalsettingsMenu";
            map = &m_itemsRegular;
            orderVec = &m_itemsRegularOrder;
            break;
        case settingsMenuType_visual:
            menuName = "Display Settings##displaysettingsMenu";
            map = &m_itemsVisual;
            orderVec = &m_itemsVisualOrder;
            break;
        }

        ImVec2 viewportSize = ImGui::GetMainViewport()->Size;
        ImVec2 windowSize = ImVec2(viewportSize.x / 4.0f * style::uiScale, viewportSize.y / 2.0f);
        ImGui::SetNextWindowSize(windowSize, ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImVec2(viewportSize.x / 2.0f, viewportSize.y / 3.0f), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

        if (ImGui::Begin(menuName.c_str(), open, ImGuiWindowFlags_None)) {
            for (auto& entry : *orderVec) {
                if (map->find(entry) != map->end()) {
                    MenuItem_t* item = &(*map)[entry];
                    ImGui::SetNextItemOpen(item->open);
                    item->open = ImGui::CollapsingHeader(entry.c_str(), ImGuiTreeNodeFlags_SpanFullWidth);
                    if (item->open) {
                        if (item->drawHandler) {
                            item->drawHandler(item->ctx);
                        }
                        ImGui::Separator();
                        ImGui::Spacing();
                    }
                }
            }
        }
        ImGui::End();
    }
}