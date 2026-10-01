#include "RaceHudRenderer.h"
#include "../Config.h"
#include "../UI/HudGauges.h"
#include <Shared/FSH/FshArchive.h>
#include <Shared/FFN/BitmapFontReader.h>
#include <algorithm>
#include <cmath>

namespace OpenNFS {
    namespace {
        GLuint Upload(int width, int height, std::vector<uint8_t> const &pixels) {
            GLuint texture{};
            GLint previous{};
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D, previous);
            return texture;
        }
    }

    RaceHudRenderer::~RaceHudRenderer() { Clear(); }

    void RaceHudRenderer::Clear() {
        glDeleteTextures(1, &m_atlas);
        glDeleteTextures(1, &m_tachometer);
        glDeleteTextures(1, &m_fontTexture);
        m_atlas = m_tachometer = m_fontTexture = 0;
        m_loaded = false;
    }

    void RaceHudRenderer::Load(NFSVersion version, int redlineRpm) {
        Clear();
        m_attempted = true;
        m_version = version;
        bool const highStakes = version == NFSVersion::NFS_4;
        m_face = HudGauges::TachometerFace(redlineRpm);
        auto const directory = std::filesystem::path(RESOURCE_PATH) / (highStakes ? "NFS_4/data/gameart" : "NFS_3/gamedata/dashhud");
        m_layout = HudLayout::Load(directory / (highStakes ? "hud0.pos" : "edef.pos"), version);
        LibOpenNFS::Shared::FshArchive archive;
        if (!archive.Load((directory / (highStakes ? "hud98.qfs" : "hud98.fsh")).string())) throw std::runtime_error(archive.LastError());
        auto const *atlas = archive.GetTexture("4444");
        auto const *tachometer = archive.GetTexture(std::to_string(m_face) + "H");
        if (!atlas || !tachometer) throw std::runtime_error("Missing original gauge texture");
        m_font = LibOpenNFS::Shared::LoadBitmapFont((directory / (highStakes ? "640s.ffn" : "cp16bi.ffn")).string());
        std::vector<uint8_t> fontPixels(m_font.coverage.size() * 4, 255);
        for (size_t i = 0; i < m_font.coverage.size(); ++i) fontPixels[i * 4 + 3] = m_font.coverage[i];
        m_atlas = Upload(atlas->Width(), atlas->Height(), atlas->ToRGBA());
        m_tachometer = Upload(tachometer->Width(), tachometer->Height(), tachometer->ToRGBA());
        m_fontTexture = Upload(m_font.width, m_font.height, fontPixels);
        m_loaded = true;
        LOG(INFO) << "Loaded original " << (highStakes ? "High Stakes" : "NFS3") << " HUD instruments, tachometer face " << m_face;
    }

    void RaceHudRenderer::DrawLabel(ImDrawList &draw, std::string const &text, ImVec2 position, float scale, ImU32 colour) const {
        float width{};
        for (unsigned char code : text) {
            auto const glyph = std::find_if(m_font.glyphs.begin(), m_font.glyphs.end(), [code](auto const &g) { return g.code == code; });
            if (glyph != m_font.glyphs.end()) width += glyph->advance * scale;
        }
        position.x -= width * .5f;
        for (unsigned char code : text) {
            auto const glyph = std::find_if(m_font.glyphs.begin(), m_font.glyphs.end(), [code](auto const &g) { return g.code == code; });
            if (glyph == m_font.glyphs.end()) continue;
            ImVec2 const start{position.x + glyph->left * scale, position.y + glyph->top * scale};
            draw.AddImage(m_fontTexture, start, {start.x + glyph->width * scale, start.y + glyph->height * scale},
                          {float(glyph->x) / m_font.width, float(glyph->y) / m_font.height},
                          {float(glyph->x + glyph->width) / m_font.width, float(glyph->y + glyph->height) / m_font.height}, colour);
            position.x += glyph->advance * scale;
        }
    }

    bool RaceHudRenderer::Prepare(NFSVersion version, int redlineRpm) {
        if (!m_attempted || m_version != version || (m_loaded && m_face != HudGauges::TachometerFace(redlineRpm))) {
            try { Load(version, redlineRpm); }
            catch (std::exception const &error) { Clear(); LOG(WARNING) << "HUD: " << error.what(); }
        }
        return m_loaded;
    }

    std::optional<HudRectangle> RaceHudRenderer::RearViewRectangle(NFSVersion version, int redlineRpm) {
        if (!Prepare(version, redlineRpm)) return {};
        auto const *rectangle = m_layout.Find(version == NFSVersion::NFS_4 ? "RearView" : "RacerRearView");
        return rectangle ? std::optional(*rectangle) : std::nullopt;
    }

    bool RaceHudRenderer::Draw(RaceTelemetry const &telemetry, NFSVersion version, bool metric,
                               std::optional<RaceStanding> const &standing, bool analog, GLuint rearView) {
        bool const highStakes = version == NFSVersion::NFS_4;
        if (!Prepare(version, telemetry.redlineRpm)) return false;
        auto &draw = *ImGui::GetBackgroundDrawList();
        auto const display = ImGui::GetIO().DisplaySize;
        // Keep the original 640x480 gauge proportions on widescreen displays.
        float const scale = std::min(display.x / 640.f, display.y / 480.f);
        auto clock = [](int ticks) {
            auto const hundredths = std::int64_t(std::max(ticks, 0)) * 100 / 64;
            return std::format("{}:{:02}.{:02}", hundredths / 6000, (hundredths / 100) % 60, hundredths % 100);
        };
        auto label = [&](std::string const &text, ImVec2 position, float size = 1.f) {
            DrawLabel(draw, text, {position.x + scale, position.y + scale}, scale * size, IM_COL32(0,0,0,220));
            DrawLabel(draw, text, position, scale * size, IM_COL32(224,224,224,255));
        };
        auto at = [&](char const *name, std::string const &text, float size = 1.f) {
            if (auto const *rectangle = m_layout.Find(name))
                label(text, {(rectangle->x + rectangle->width * .5f) * display.x, rectangle->y * display.y}, size);
        };
        if (!highStakes) {
            // The PC HUD's translucent blue strip sits behind both digital
            // instruments and optional analog dials. Keep its height at 49/480.
            float const bottom = display.y * (49.f / 480.f);
            draw.AddRectFilledMultiColor({0, 0}, {display.x, bottom}, IM_COL32(24,28,76,190), IM_COL32(24,28,76,190),
                                         IM_COL32(10,4,38,215), IM_COL32(10,4,38,215));
            draw.AddLine({0, bottom}, {display.x, bottom}, IM_COL32(156,164,192,160), scale);
            if (standing) {
                at("RacerTime", clock(standing->elapsedTicks), .85f);
                at("RacerLapCounter", std::format("{}/{} Laps", standing->lap, standing->lapCount), .8f);
                at("RacerSplitTime", standing->lastLapTicks ? clock(*standing->lastLapTicks) : "--:--.--", .85f);
                if (standing->position > 0) {
                    int const position = standing->position;
                    std::string const suffix = position % 100 >= 11 && position % 100 <= 13 ? "th" :
                        position % 10 == 1 ? "st" : position % 10 == 2 ? "nd" : position % 10 == 3 ? "rd" : "th";
                    at("RacerPosition", std::format("{}{} of {}", position, suffix, standing->fieldSize), .8f);
                }
            }
        }
        auto panel = [&](ImVec2 start, ImVec2 end) {
            draw.AddRectFilled(start, end, IM_COL32(8,12,22,90), 3 * scale);
            draw.AddRectFilled(start, {end.x, start.y + 13 * scale}, IM_COL32(2,0,18,235), 3 * scale);
            draw.AddRect(start, end, IM_COL32(0,190,192,255), 3 * scale, 0, scale);
        };
        if (highStakes) {
            for (char const *name : {"Times", "Speedometer", "Tachometer"}) {
                if (analog && std::string_view(name) != "Times") continue;
                if (auto const *rectangle = m_layout.Find(name))
                    panel({rectangle->x * display.x, rectangle->y * display.y},
                          {(rectangle->x + rectangle->width) * display.x, (rectangle->y + rectangle->height) * display.y});
            }
        }
        if (!analog) {
            auto const *speed = m_layout.Find(highStakes ? "Speedometer" : "RacerDigitalSpeedometer");
            auto const *rpm = m_layout.Find(highStakes ? "Tachometer" : "RacerDigitalTachometer");
            float const size = highStakes ? .8f : 1.f;
            if (speed) {
                float const x = (speed->x + speed->width * .5f) * display.x, y = speed->y * display.y;
                if (highStakes) {
                    DrawLabel(draw, metric ? "KPH" : "MPH", {x, y + scale}, scale * .55f, IM_COL32(56,112,224,255));
                    label(std::to_string(std::lround(telemetry.speedMetresPerSecond * (metric ? 3.6f : 2.2369f))),
                          {x, y + 24 * scale}, size);
                } else label(std::format("{} {}", std::lround(telemetry.speedMetresPerSecond * (metric ? 3.6f : 2.2369f)),
                                  metric ? "KPH" : "MPH"), {x, y}, size);
                std::string const gear = !telemetry.hasPowertrain ? "--" : telemetry.gear < 0 ? "R" :
                    telemetry.gear == 0 ? "N" : std::to_string(telemetry.gear);
                if (!highStakes) label("GEAR " + gear, {x, y + 23 * scale}, size * .75f);
            }
            if (rpm) {
                float const x = (rpm->x + rpm->width * .5f) * display.x, y = rpm->y * display.y;
                if (highStakes) {
                    DrawLabel(draw, "RPM X1000", {x, y + scale}, scale * .5f, IM_COL32(56,112,224,255));
                    label(telemetry.hasPowertrain ? std::format("{:.1f}", telemetry.rpm / 1000.f) : "--", {x, y + 24 * scale}, size);
                    std::string const gear = !telemetry.hasPowertrain ? "--" : telemetry.gear < 0 ? "R" :
                        telemetry.gear == 0 ? "N" : std::to_string(telemetry.gear);
                    label("GEAR " + gear, {x, y + 53 * scale}, size * .7f);
                } else {
                    label(telemetry.hasPowertrain ? std::format("{:.1f} RPM", telemetry.rpm / 1000.f) : "-- RPM", {x, y}, size);
                    label("X1000", {x, y + 23 * scale}, size * .75f);
                }
            }
        }
        if (analog) for (bool tachometer : {false, true}) {
            auto const *rectangle = m_layout.Find(highStakes ? (tachometer ? "Tachometer" : "Speedometer") :
                                                  (tachometer ? "RacerAnalogTachometer" : "RacerAnalogSpeedometer"));
            if (!rectangle) continue;
            ImVec2 const centre{(rectangle->x + rectangle->width * .5f) * display.x,
                                (rectangle->y + rectangle->height * .5f) * display.y};
            ImVec2 const start{centre.x - 32.f * scale, centre.y - 32.f * scale};
            ImVec2 const end{centre.x + 32.f * scale, centre.y + 32.f * scale};
            if (tachometer) {
                draw.AddImage(m_tachometer, start, end, {0, 0}, {.5f, 1});
            } else {
                float const top = metric ? .25f : 0.f;
                draw.AddImage(m_atlas, start, end, {.5f / 256.f, top + .5f / 256.f},
                              {63.5f / 256.f, top + 63.5f / 256.f});
            }
            if (!tachometer || telemetry.hasPowertrain) {
                auto const kind = tachometer ? HudGauges::GaugeKind::Tachometer : HudGauges::GaugeKind::Speedometer;
                float const reading = tachometer ? float(std::clamp(telemetry.rpm, 0, telemetry.redlineRpm)) : telemetry.speedMetresPerSecond;
                auto const needle = highStakes ? HudGauges::HighStakesNeedle(kind, reading, start.x, start.y, end.x, end.y) :
                                                HudGauges::HotPursuitNeedle(kind, reading, start.x, start.y, end.x, end.y);
                draw.AddTriangleFilled({needle[0].x, needle[0].y - 1}, {needle[1].x, needle[1].y - 1},
                                       {needle[2].x, needle[2].y - 1}, IM_COL32(32,32,32,255));
                draw.AddTriangleFilled({needle[0].x, needle[0].y}, {needle[1].x, needle[1].y},
                                       {needle[2].x, needle[2].y}, IM_COL32(255,0,0,255));
            }
            std::string const label = tachometer ? (telemetry.hasPowertrain ?
                (telemetry.gear < 0 ? "R" : telemetry.gear == 0 ? "N" : std::to_string(telemetry.gear)) : "--") :
                std::to_string(std::lround(telemetry.speedMetresPerSecond * (metric ? 3.6f : 2.2369f)));
            DrawLabel(draw, label, {centre.x, end.y + 2 * scale}, scale, IM_COL32(240,240,240,255));
        }
        if (standing && highStakes) {
            auto const *times = m_layout.Find("Times");
            if (times) {
                float const x = (times->x + times->width * .5f) * display.x;
                float const y = times->y * display.y;
                DrawLabel(draw, standing->finished ? "FINISH" : "TIME", {x, y + scale}, scale * .55f, IM_COL32(56,112,224,255));
                label(clock(standing->finished ? standing->elapsedTicks : standing->currentLapTicks), {x, y + 24 * scale}, .6f);
                label(standing->bestLapTicks ? clock(*standing->bestLapTicks) : "--:--.--", {x, y + 53 * scale}, .6f);
            }
            float const bottomY = display.y - 25 * scale;
            if (auto const *laps = m_layout.Find("Laps")) {
                float const x = (laps->x + laps->width * .5f) * display.x;
                panel({x - 44 * scale, bottomY}, {x + 44 * scale, display.y - scale});
                label(std::format("LAP {}/{}", standing->lap, standing->lapCount), {x, bottomY + scale}, .65f);
            }
            if (auto const *position = m_layout.Find("Position"); position && standing->position > 0) {
                float const x = position->x * display.x + 48 * scale;
                panel({x - 47 * scale, bottomY}, {x + 47 * scale, display.y - scale});
                label(std::format("POS {}/{}", standing->position, standing->fieldSize), {x, bottomY + scale}, .65f);
            }
        }
        if (rearView) {
            if (auto rectangle = RearViewRectangle(version, telemetry.redlineRpm)) {
                ImVec2 const start{rectangle->x * display.x, rectangle->y * display.y};
                ImVec2 const end{(rectangle->x + rectangle->width) * display.x, (rectangle->y + rectangle->height) * display.y};
                // GL's vertical origin and a physical mirror both reverse an axis.
                draw.AddImage(rearView, start, end, {1, 1}, {0, 0});
                draw.AddRect(start, end, IM_COL32(168,176,184,255), 0, 0, 2 * scale);
            }
        }
        return true;
    }
    void RaceHudRenderer::DrawMenuText(ImDrawList &draw, std::string const &text, ImVec2 centre, float scale, ImU32 colour) {
        if (Prepare(NFSVersion::NFS_3, 8000)) {
            DrawLabel(draw, text, {centre.x + scale, centre.y + scale}, scale, IM_COL32(0, 0, 0, 255));
            DrawLabel(draw, text, centre, scale, colour);
        } else {
            auto const size = ImGui::CalcTextSize(text.c_str());
            draw.AddText({centre.x - size.x * .5f, centre.y}, colour, text.c_str());
        }
    }

    void RaceHudRenderer::DrawField(std::span<RaceFieldEntry const> field) {
        if (!m_loaded || field.empty()) return;
        auto &draw = *ImGui::GetBackgroundDrawList();
        auto const display = ImGui::GetIO().DisplaySize;
        float const scale = std::min(display.x / 640.f, display.y / 480.f);
        // PC opponent list: one bevelled translucent panel, names and signed
        // minute:second gaps. Rows grow upwards from the bottom-left anchor.
        constexpr float PanelWidth = 142.f, RowHeight = 11.f, Padding = 4.f;
        float const x = scale, bottom = display.y - scale;
        float const y = bottom - (float(field.size()) * RowHeight + Padding * 2) * scale;
        draw.AddRectFilled({x, y}, {x + PanelWidth * scale, bottom}, IM_COL32(22, 20, 52, 115));
        draw.AddRect({x, y}, {x + PanelWidth * scale, bottom}, IM_COL32(150, 154, 163, 255));
        draw.AddRect({x + scale, y + scale}, {x + (PanelWidth - 1) * scale, bottom - scale}, IM_COL32(24, 23, 27, 255));
        float rowY = y + Padding * scale;
        for (auto const &racer : field) {
            auto const colour = ImGui::ColorConvertFloat4ToU32({racer.colour[0], racer.colour[1], racer.colour[2], 1.f});
            auto label = [&](std::string const &text, float edge, bool right, ImU32 ink) {
                float width{};
                float const fontScale = scale * .65f;
                for (unsigned char code : text)
                    for (auto const &glyph : m_font.glyphs)
                        if (glyph.code == code) { width += glyph.advance * fontScale; break; }
                float const centre = x + edge * scale + (right ? -width : width) * .5f;
                for (auto const offset : {ImVec2{-scale, 0}, ImVec2{scale, 0}, ImVec2{0, -scale}, ImVec2{0, scale}})
                    DrawLabel(draw, text, {centre + offset.x, rowY + offset.y}, fontScale, IM_COL32(0, 0, 0, 255));
                DrawLabel(draw, text, {centre, rowY}, fontScale, ink);
            };
            draw.PushClipRect({x + Padding * scale, rowY - scale}, {x + 76 * scale, rowY + RowHeight * scale}, true);
            label(racer.name.substr(0, 12), Padding, false, colour);
            draw.PopClipRect();
            std::string gap = "--------";
            if (!racer.player && racer.gapSeconds) {
                auto const hundredths = static_cast<unsigned>(std::lround(std::min(std::abs(*racer.gapSeconds), 5999.99) * 100.));
                gap = std::format("{} {}:{:02}.{:02}", *racer.gapSeconds < 0 ? "-" : "+",
                                  hundredths / 6000, hundredths / 100 % 60, hundredths % 100);
            }
            auto const gapColour = racer.player ? IM_COL32(235, 235, 235, 255) :
                racer.gapSeconds && *racer.gapSeconds < 0 ? IM_COL32(224, 30, 22, 255) : IM_COL32(80, 235, 70, 255);
            label(gap, PanelWidth - Padding, true, gapColour);
            rowY += RowHeight * scale;
        }
    }
}
