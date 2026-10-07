#pragma once

#include "../Renderer/RaceHudRenderer.h"
#include "../Camera/DrivingView.h"
#include "../Config.h"
#include "UIAssets.h"

namespace OpenNFS {
    // Presentation only: the session owns pausing, restarting and leaving a race.
    class RacePauseMenu {
      public:
        enum class Action { None, Continue, Restart, Quit };
        void Reset() { m_page = Page::Main; }
        bool Back() {
            if (m_page == Page::Main) return true;
            m_page = Page::Main;
            return false;
        }
        Action Draw(ParamData &parameters, DrivingView &view) {
            if (!m_assets) m_assets = UIAssets::Acquire();
            auto const &theme = m_assets->classicTheme;
            auto ink = [](glm::vec4 c) { return ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, c.a}); };
            auto &io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            float const scale = std::min(io.DisplaySize.x / 640.f, io.DisplaySize.y / 480.f);
            ImVec2 const origin{(io.DisplaySize.x - 640 * scale) * .5f, (io.DisplaySize.y - 480 * scale) * .5f};
            auto &draw = *ImGui::GetForegroundDrawList();
            auto point = [&](float x, float y) { return ImVec2{origin.x + x * scale, origin.y + y * scale}; };
            ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 16, 65));
            m_art.DrawMenuText(draw, "Paused", point(320, 9), scale * 1.3f, ink(theme.title));
            ImGui::SetNextWindowPos({0, 0});
            ImGui::SetNextWindowSize(io.DisplaySize);
            ImGui::Begin("Race pause", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
            auto button = [&](char const *label, float x, float y, float width = 180.f) {
                auto const top = point(x - width * .5f, y);
                ImGui::SetCursorScreenPos(top);
                bool const clicked = ImGui::InvisibleButton(label, {width * scale, 24 * scale});
                bool const hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
                auto const &resource = m_assets->images.at(hovered ? theme.hoverResource : theme.buttonResource);
                draw.AddImage(resource.textureID, top, point(x + width * .5f, y + 24));
                m_art.DrawMenuText(draw, label, point(x - width * .08f, y + 2), scale * .75f, ink(hovered ? theme.hover : theme.text));
                return clicked;
            };
            Action action = Action::None;
            if (m_page == Page::Main) {
                // Positions from the installed PC pause.mnu, in its 640x480 canvas.
                if (button("Graphics", 320, 110)) m_page = Page::Graphics;
                if (button("Audio", 320, 140)) m_page = Page::Audio;
                if (button("Controls", 320, 170)) m_page = Page::Controls;
                if (button("Cameras", 320, 200)) m_page = Page::Cameras;
                if (button("Heads Up Display", 320, 230, 230)) m_page = Page::Hud;
                if (button("Continue", 82, 440, 140)) action = Action::Continue;
                if (button("Restart", 320, 440, 140)) m_page = Page::Restart;
                if (button("Quit", 558, 440, 140)) m_page = Page::Quit;
            } else {
                // Native controls remain keyboard-accessible; only options the
                // engine implements are offered, with no inert original entries.
                ImGui::SetCursorScreenPos(point(170, 100));
                ImGui::BeginChild("Options", {300 * scale, 285 * scale}, false);
                ImGui::SetWindowFontScale(scale);
                auto &config = Config::get();
                switch (m_page) {
                case Page::Audio: {
                    ImGui::TextUnformatted("Audio");
                    float volume = float(config.audio.musicVolume);
                    if (ImGui::SliderFloat("Music", &volume, 0.f, 1.f)) config.audio.musicVolume = volume;
                    ImGui::SliderFloat("Effects", &config.audio.effectsVolume, 0.f, 1.f);
                    break;
                }
                case Page::Graphics:
                    ImGui::TextUnformatted("Graphics");
                    ImGui::Checkbox("Classic lighting", &parameters.useClassicGraphics);
                    ImGui::Checkbox("Sky", &parameters.drawSkydome);
                    ImGui::Checkbox("Skid marks", &parameters.drawSkidMarks);
                    break;
                case Page::Controls:
                    ImGui::TextUnformatted("W: Accelerate   S: Brake\nA / D: Steer   R: Reverse\nSpace: Handbrake\n[ / ]: Shift down / up\nBackspace: Reset car\nL: Lights   C: Camera\nTab: Map   Keypad +/-: Map zoom\nEsc: Pause / Continue\nF1: Debug controls");
                    break;
                case Page::Cameras: {
                    int selected = int(view);
                    if (ImGui::Combo("View", &selected, "Cockpit\0Near\0Far\0ONFS orbit\0")) view = DrivingView(selected);
                    break;
                }
                case Page::Hud: {
                    int theme = config.display.HudChoice();
                    if (ImGui::Combo("Style", &theme, "Automatic\0NFS3\0High Stakes\0Off\0")) config.display.SetHudChoice(theme);
                    ImGui::Checkbox("Analog gauges", &config.display.analogHud);
                    ImGui::Checkbox("Rear view mirror", &config.display.rearViewMirror);
                    ImGui::Checkbox("Metric", &config.display.metricHud);
                    ImGui::Checkbox("Map", &parameters.drawMinimap);
                    ImGui::Checkbox("Legacy map", &config.display.legacyMinimap);
                    break;
                }
                case Page::Restart: ImGui::TextWrapped("Restart this race from the starting grid?"); break;
                case Page::Quit: ImGui::TextWrapped("Leave this race and return to the main menu?"); break;
                default: break;
                }
                ImGui::EndChild();
                if (m_page == Page::Restart || m_page == Page::Quit) {
                    if (button("Yes", 230, 400, 120)) action = m_page == Page::Restart ? Action::Restart : Action::Quit;
                    if (button("No", 410, 400, 120)) m_page = Page::Main;
                } else if (button("Done", 320, 440, 140)) m_page = Page::Main;
            }
            ImGui::End();
            return action;
        }
      private:
        enum class Page { Main, Graphics, Audio, Controls, Cameras, Hud, Restart, Quit };
        Page m_page{Page::Main};
        RaceHudRenderer m_art;
        std::shared_ptr<UIAssets const> m_assets;
    };
}
