/*
Cloak V4
Copyright (C) 2025 Maintainer_(Ivan Shkatov) <ivanskatov672@gmail.com>
Copyright (C) 2025 Prounce <prouncedev@gmail.com>
This program is free software; you can redistribute it and/or modify
it under the terms of the GNU Lesser General Public License as published by
the Free Software Foundation; either version 2.1 of the License, or
(at your option) any later version.
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Lesser General Public License for more details.
You should have received a copy of the GNU Lesser General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/

/***************************************************************************************************
 *                                          NewMenu.cpp:                                           *
 *                                                                                                 *
 *          The menu supports various interactive elements, such as categories, sliders,           * 
 *      selection boxes, and dropdowns, using core::rect<s32> for mouse events and collisions      *
 *                                                                                                 *
 *                                  Core functionality includes:                                   *
 *                                                                                                 *
 * - Dynamic creation and cleanup of GUI elements via `create()` and `close()` methods.            *
 * - Drawing methods (`drawCategory`, `drawSelectionBox`, etc.) for rendering menu components.     *
 * - Event handling through `OnEvent()` for togglable cheats, sliders, and selection boxes.        *
 * - Helper methods for geometric calculations and slider value mapping.                           *
 *                                                                                                 *
 *                            This code is cursed as fuck, but it works.                           *
 *                       When you work on this file, increment the counter:                        *
 *                                   Total hours spent here: 195                                   *
 *                                                                                                 *
 *                        This makes me want to jump off a bridge -plus22                          *
 ***************************************************************************************************/

#include "NewMenu.h"
#include "porting.h"
#include "filesys.h"
#include <chrono>
#include "client/color_theme.h"

std::chrono::high_resolution_clock::time_point NewMenu::lastTime = std::chrono::high_resolution_clock::now();

float NewMenu::getDeltaTime() {
    auto currentTime = std::chrono::high_resolution_clock::now();
    std::chrono::duration<float> deltaTime = currentTime - lastTime;
    lastTime = currentTime;

    return deltaTime.count();
}

NewMenu::NewMenu(gui::IGUIEnvironment* env, 
    gui::IGUIElement* parent, 
    s32 id, IMenuManager* menumgr, 
    Client* client)
    : IGUIElement(gui::EGUIET_ELEMENT, env, parent, id, 
    core::rect<s32>(0, 0, 0, 0)), 
    m_menumgr(menumgr), isDragging(false), draggedRectIndex(-1),
    m_client(client)
{    
    infostream << "[NEWMENU] Successfully created" << std::endl;
    this->env = env;
}

NewMenu::~NewMenu()
{
    for (size_t i = 0; i < cheatSettingTextFields.size(); ++i) {
        for (size_t c = 0; c < cheatSettingTextFields[i].size(); ++c) {
            for (size_t s = 0; s < cheatSettingTextFields[i][c].size(); ++s) {
                delete cheatSettingTextFields[i][c][s];
            }
        }
    }

    for (auto element : hudElements) {
        delete element;
    }
    hudElements.clear();
}

s32 NewMenu::roundToGrid(s32 num) {
    return std::round(num / (category_height / 2)) * (category_height / 2);
}

float slowTransitionHue(float h) {
    if (h >= 2.0f && h < 3.0f) {
        return 2.0f + (h - 2.0f) / 2.0f;
    } else if (h >= 3.0f) {
        return 2.5f + (h - 3.0f);
    } else {
        return h;
    }
}

video::SColor getNextRainbowColor() {
    static float m_rainbow_offset = 0.0f;
    static auto last_update = std::chrono::steady_clock::now();

    auto now = std::chrono::steady_clock::now();
    std::chrono::duration<float> elapsed = now - last_update;

    if (elapsed.count() >= 0.05f) {
        m_rainbow_offset += 0.06f;
        if (m_rainbow_offset >= 6.0f)
            m_rainbow_offset -= 6.0f;
        last_update = now;
    }

    float h = m_rainbow_offset;
    h = slowTransitionHue(h);

    float x = (1 - fabs(fmod(h, 2.0f) - 1.0f)) * 255.0f;

    switch ((int)h) {
        case 0: return video::SColor(255, 255, (u8)x, 0);
        case 1: return video::SColor(255, (u8)x, 255, 0);
        case 2: return video::SColor(255, 0, 255, (u8)x);
        case 3: return video::SColor(255, 0, (u8)x, 255);
        case 4: return video::SColor(255, (u8)x, 0, 255);
        case 5: return video::SColor(255, 255, 0, (u8)x);
        default: return video::SColor(255, 255, 0, 0);
    }
}


void NewMenu::setColorsFromTheme(const ColorTheme theme)
{
    settingBackgroundColor = theme.background_top;
    settingBarColor = theme.primary;
    sliderColor = theme.text;
    sliderBarColor = theme.text;
    sliderColorActive = theme.text_muted;
    sliderBarColorActive = theme.primary_muted;
    option_color = theme.background_top;
}

void NewMenu::setWidthFromMultiplier(const s32 multiplier)
{
    const float ratio = 5.0f;

    category_height = Environment->getVideoDriver()->getScreenSize().Height * 0.035 * (multiplier / 10.0f);

    category_width  = category_height * 5;

    if (m_initialized) {
        GET_SCRIPT_POINTER
        for (size_t i = 0; i < script->m_cheat_categories.size(); ++i) {
            respaceMenu(i);
        }
    }
}

void NewMenu::adjustCategoryPositions() {
    if (!m_initialized) return;

    video::IVideoDriver* driver = Environment->getVideoDriver();
    auto newSize = driver->getScreenSize();

    if (newSize == lastScreenSize)
        return;

    float scaleX = float(newSize.Width) / lastScreenSize.Width;
    float scaleY = float(newSize.Height) / lastScreenSize.Height;

    for (size_t i = 0; i < category_positions.size(); ++i) {
        category_positions[i].X = std::round(category_positions[i].X * scaleX);
        category_positions[i].Y = std::round(category_positions[i].Y * scaleY);
    }

    for (size_t i = 0; i < category_positions.size(); ++i) {
        respaceMenu(i);
    }

    lastScreenSize = newSize;
}

void NewMenu::create()
{
    GET_SCRIPT_POINTER

    if (script->m_cheat_categories.empty()) {
        std::cout << "No categories available." << std::endl;
        return;
    }

    if (!m_initialized) {
        for (auto element : hudElements) {
            delete element;
        }
        hudElements.clear();

        themes_path = porting::path_user + DIR_DELIM + "themes";
        theme_manager = ThemeManager();
        theme_manager.LoadThemes(themes_path);

        s32 multiplier = g_settings->getS32("WidthMultiplier");

        setWidthFromMultiplier(multiplier);

        if (g_settings->exists("ColorTheme")) {
            current_theme_name = g_settings->get("ColorTheme");
        } else {
            current_theme_name = "Modern";
            g_settings->set("ColorTheme", current_theme_name);
        }

        current_theme = theme_manager.GetThemeByName(current_theme_name);
        setColorsFromTheme(current_theme);

        video::IVideoDriver* driver = Environment->getVideoDriver();
        lastScreenSize = driver->getScreenSize();

        // INITIALIZE CHEAT HUD ELEMENTS
        if (g_settings->exists("HudElement_Position1_target")) {
            v2f position = g_settings->getV2F("HudElement_Position1_target");
            v2f position2 = g_settings->getV2F("HudElement_Position2_target");
            if (g_settings->exists("use_menu_grid") && g_settings->getBool("use_menu_grid")) {
                hudElements.push_back(new TargetHUD(core::rect<s32>(roundToGrid(position.X), roundToGrid(position.Y), roundToGrid(position2.X), roundToGrid(position2.Y))));
            } else {
                hudElements.push_back(new TargetHUD(core::rect<s32>(position.X, position.Y, position2.X, position2.Y)));
            }
        } else {
            hudElements.push_back(new TargetHUD(core::rect<s32>(400, 400, 600, 500)));
        }

        hudElements[0]->elementName = "target";

        if (g_settings->exists("HudElement_Position1_coords")) {
            v2f position = g_settings->getV2F("HudElement_Position1_coords");
            v2f position2 = g_settings->getV2F("HudElement_Position2_coords");
            if (g_settings->exists("use_menu_grid") && g_settings->getBool("use_menu_grid")) {
                hudElements.push_back(new coordsHUD(core::rect<s32>(roundToGrid(position.X), roundToGrid(position.Y), roundToGrid(position2.X), roundToGrid(position2.Y))));
            } else {
                hudElements.push_back(new coordsHUD(core::rect<s32>(position.X, position.Y, position2.X, position2.Y)));
            }
        } else {
            hudElements.push_back(new coordsHUD(core::rect<s32>(400, 400, 600, 500)));
        }

        hudElements[1]->elementName = "coords";
        editHUDbuttonBounds = core::rect<s32>(
            roundToGrid(lastScreenSize.Width - ((category_height/2) * 9)),
            roundToGrid(lastScreenSize.Height - ((category_height/2) * 3)),
            roundToGrid(lastScreenSize.Width - (category_height/2)) + 1,
            roundToGrid(lastScreenSize.Height - (category_height/2)) + 1
        );

        // Ensure "Client" category exists
        ScriptApiCheatsCategory *client_category = nullptr;

        for (auto *category : script->m_cheat_categories) {
            if (category && category->m_name == "Client") {
                client_category = category;
                break;
            }
        }

        if (!client_category) {
            client_category = new ScriptApiCheatsCategory("Client");
            script->m_cheat_categories.push_back(client_category);
        }

        // Ensure "Appearance" cheat exists in Client category
        ScriptApiCheatsCheat *appearance_cheat = nullptr;
        ScriptApiCheatsCheat *grid = nullptr;
        ScriptApiCheatsCheat *hints_cheat = nullptr;

        for (auto *cheat : client_category->m_cheats) {
            if (cheat && cheat->m_name == "Appearance") {
                appearance_cheat = cheat;
                break;
            }
        }

        for (auto *cheat : client_category->m_cheats) {
            if (cheat && cheat->m_name == "MenuGrid") {
                grid = cheat;
                break;
            }
        }

        for (auto *cheat : client_category->m_cheats) {
            if (cheat && cheat->m_name == "Hints") {
                hints_cheat = cheat;
                break;
            }
        }

        if (!appearance_cheat) {
            appearance_cheat = new ScriptApiCheatsCheat("Appearance", "appearance", "");
            client_category->m_cheats.push_back(appearance_cheat);
        }

        if (!grid) {
            grid = new ScriptApiCheatsCheat("MenuGrid", "use_menu_grid", "");
            client_category->m_cheats.push_back(grid);
        }

        if (!hints_cheat) {
            hints_cheat = new ScriptApiCheatsCheat("Hints", "use_hints", "");
            client_category->m_cheats.push_back(hints_cheat);
        }

        // --- Ensure "Theme" setting exists or update it ---
        ScriptApiCheatsCheatSetting* theme_setting = nullptr;

        for (auto *setting : appearance_cheat->m_cheat_settings) {
            if (setting && setting->m_name == "Theme") {
                theme_setting = setting;
                break;
            }
        }

        if (!theme_setting) {
            theme_setting = new ScriptApiCheatsCheatSetting("Theme", "ColorTheme");
            theme_setting->m_type = "selectionbox";
            appearance_cheat->m_cheat_settings.push_back(theme_setting);
        } else {
            // Clear old options if already present
            theme_setting->m_options.clear();
        }

        std::vector<std::string> theme_names = theme_manager.GetThemes();
        for (const std::string &name : theme_names) {
            theme_setting->m_options.push_back(new std::string(name));
        }

        // --- Ensure "Width Scale" setting exists or update it ---
        ScriptApiCheatsCheatSetting* width_multiplier_setting = nullptr;

        for (auto *setting : appearance_cheat->m_cheat_settings) {
            if (setting && setting->m_name == "Menu size") {
                width_multiplier_setting = setting;
                break;
            }
        }

        if (!width_multiplier_setting) {
            width_multiplier_setting = new ScriptApiCheatsCheatSetting("Menu size", "WidthMultiplier");
            width_multiplier_setting->m_type = "selectionbox";
            appearance_cheat->m_cheat_settings.push_back(width_multiplier_setting);
        } else {
            width_multiplier_setting->m_options.clear();
        }

        for (int i = 8; i <= 13; ++i) {
            width_multiplier_setting->m_options.push_back(new std::string(std::to_string(i)));
        }

        // START RESIZING ALL ARRAYS
        category_positions.resize(script->m_cheat_categories.size(), core::position2d<s32>(0, 0));
        categoryRects.resize(script->m_cheat_categories.size(), core::rect<s32>(0,0,0,0));
        dropdownRects.resize(script->m_cheat_categories.size(), core::rect<s32>(0,0,0,0));
        textRects.resize(script->m_cheat_categories.size(), core::rect<s32>(0,0,0,0));
        selectionBoxRects.resize(script->m_cheat_categories.size());
        selectedCategory.resize(script->m_cheat_categories.size(), false);
        selectedCheat.resize(script->m_cheat_categories.size());
        dropdownHovered.resize(script->m_cheat_categories.size(), false);
        textHovered.resize(script->m_cheat_categories.size(), false);
        cheatRects.resize(script->m_cheat_categories.size());
        cheatRectAnimationProgress.resize(script->m_cheat_categories.size());
        cheatTextRects.resize(script->m_cheat_categories.size());
        cheatDropdownRects.resize(script->m_cheat_categories.size());
        cheatDropdownHovered.resize(script->m_cheat_categories.size());
        cheat_positions.resize(script->m_cheat_categories.size());
        cheatTextHovered.resize(script->m_cheat_categories.size());
        cheatSettingRects.resize(script->m_cheat_categories.size());
        cheatSliderRects.resize(script->m_cheat_categories.size());
        cheatSliderBarRects.resize(script->m_cheat_categories.size());
        cheatSettingTextRects.resize(script->m_cheat_categories.size());
        cheatSettingTextFields.resize(script->m_cheat_categories.size());
        cheatSettingTextLasts.resize(script->m_cheat_categories.size());
        cheatSettingTextHovered.resize(script->m_cheat_categories.size());
        cheatSliderHovered.resize(script->m_cheat_categories.size());
        selectionBoxHovered.resize(script->m_cheat_categories.size());
        cheat_setting_positions.resize(script->m_cheat_categories.size());
        cheatSettingOptionHovered.resize(script->m_cheat_categories.size());
        cheatSettingOptionRects.resize(script->m_cheat_categories.size());

        for (size_t i = 0; i < script->m_cheat_categories.size(); ++i) {
            if (g_settings->exists("Category_Dropdown_" + std::to_string(i)) && g_settings->getBool("save_menu_category_positions")) {
                selectedCategory[i] = g_settings->getBool("Category_Dropdown_" + std::to_string(i));
            }
            
            if (g_settings->exists("Category_Position_" + std::to_string(i)) && g_settings->getBool("save_menu_category_positions")) {
                v2f position = g_settings->getV2F("Category_Position_" + std::to_string(i));
                category_positions[i] = core::position2d<s32>(position.X, position.Y);
            } else {
                category_positions[i] = core::position2d<s32>(category_height / 2, category_height / 2 + ((category_height + category_height / 2) * i));
            }
            categoryRects[i] = core::rect<s32>(category_positions[i].X, category_positions[i].Y, 
                                            category_positions[i].X + category_width, category_positions[i].Y + category_height);

            textRects[i] = core::rect<s32>(category_positions[i].X, category_positions[i].Y, 
                                        category_positions[i].X + (category_width - category_height), category_positions[i].Y + category_height);

            dropdownRects[i] = core::rect<s32>(category_positions[i].X + (category_width - category_height), category_positions[i].Y, 
                                            category_positions[i].X + category_width, category_positions[i].Y + category_height);
                                    
            cheatRects[i].resize(script->m_cheat_categories[i]->m_cheats.size(), core::rect<s32>(0,0,0,0));
            cheatRectAnimationProgress[i].resize(script->m_cheat_categories[i]->m_cheats.size(), 1.0f);
            cheatTextRects[i].resize(script->m_cheat_categories[i]->m_cheats.size(), core::rect<s32>(0,0,0,0));
            cheatDropdownRects[i].resize(script->m_cheat_categories[i]->m_cheats.size(), core::rect<s32>(0,0,0,0));
            cheatDropdownHovered[i].resize(script->m_cheat_categories[i]->m_cheats.size(), false);
            cheatTextHovered[i].resize(script->m_cheat_categories[i]->m_cheats.size(), false);
            selectedCheat[i].resize(script->m_cheat_categories[i]->m_cheats.size(), false);
            cheat_positions[i].resize(script->m_cheat_categories[i]->m_cheats.size(), core::position2d<s32>(0, 0));
            cheatSettingRects[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSliderRects[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSliderBarRects[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            selectionBoxRects[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSettingTextRects[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSettingTextFields[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSettingTextLasts[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSettingTextHovered[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSliderHovered[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            selectionBoxHovered[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheat_setting_positions[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSettingOptionHovered[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            cheatSettingOptionRects[i].resize(script->m_cheat_categories[i]->m_cheats.size());
            for (size_t c = 0; c < script->m_cheat_categories[i]->m_cheats.size(); ++c) {
                if (g_settings->exists("Cheat_Dropdown_" + std::to_string(i) + "_" + std::to_string(c)) && g_settings->getBool("save_menu_category_positions")) {
                    selectedCheat[i][c] = g_settings->getBool("Cheat_Dropdown_" + std::to_string(i) + "_" + std::to_string(c));
                }
                cheatRectAnimationProgress[i][c] = static_cast<float>(!script->m_cheat_categories[i]->m_cheats[c]->is_enabled());
                cheatSettingRects[i][c].resize(script->m_cheat_categories[i]->m_cheats[c]->m_cheat_settings.size());
            
