#include "MiniMapRenderer.h"

#include "../Config.h"
#include <GL/glew.h>
#include <algorithm>
#include <imgui.h>

#include "../Physics/Car.h"
#include "../Race/Agents/CarAgent.h"

namespace OpenNFS {
    void MiniMapRenderer::_Rescale() {
        // TODO: Need to calculate this from world-space track bounds
        left = -1000.f;
        right = 1000.f;
        bottom = -1000.f;
        top = 1000.f;
        projectionMatrix = glm::ortho(left, right, bottom, top, -1.0f, 1.0f);
    }

    MiniMapRenderer::~MiniMapRenderer() {
        m_miniMapShader.cleanup();
    }

    void MiniMapRenderer::Render(std::shared_ptr<Track> const &track, std::vector<std::shared_ptr<CarAgent>> const &racers,
                                 int windowWidth, int windowHeight) {
        if (!Config::get().display.legacyMinimap) {
            DrawClassic(*track, racers);
            return;
        }
        // Save current viewport
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT, viewport);
        int const minimapSize = static_cast<int>(std::min(windowWidth, windowHeight) * kMinimapFraction);
        glViewport(kMinimapPadding, kMinimapPadding, minimapSize, minimapSize);

        this->_Rescale();

        m_miniMapShader.use();
        m_miniMapShader.loadProjectionMatrix(projectionMatrix);
        m_miniMapShader.loadColour(glm::vec3(1.f, 1.f, 1.f));

        glm::mat4 const rotationMat{glm::rotate(glm::mat4(1.f), glm::radians(270.f), glm::vec3(-1.0, 0.0, 0.0))};

        for (auto const &trackBlockEntities : track->perTrackblockEntities) {
            for (auto const &entity : trackBlockEntities) {
                if (entity->Type() != LibOpenNFS::EntityType::ROAD) {
                    continue;
                }
                m_miniMapShader.loadTransformationMatrix(rotationMat * entity->Model().ModelMatrix);
                m_miniMapShader.loadLayer(1);
                entity->Model().Render();
            }
        }

        for (auto &racer : racers) {
            m_miniMapShader.loadColour(racer->vehicle->vehicleState.colour);
            auto racerMatrix{
                glm::scale(rotationMat * racer->vehicle->carBodyModel.ModelMatrix, glm::vec3(kVehicleScale, kVehicleScale, kVehicleScale))};
            m_miniMapShader.loadTransformationMatrix(racerMatrix);
            m_miniMapShader.loadLayer(0);
            racer->vehicle->carBodyModel.Render();
        }

        m_miniMapShader.unbind();
        m_miniMapShader.HotReload();

        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    }

    void MiniMapRenderer::DrawClassic(Track const &track, std::vector<std::shared_ptr<CarAgent>> const &racers) {
        if (m_mode == 3 || track.Assets().virtualRoad.empty() || racers.empty())
            return;
        if (m_cachedTrack != &track) {
            m_outline.clear();
            for (auto const &row : track.Assets().virtualRoad)
                m_outline.emplace_back(row.position.x, row.position.z);
            m_mapMinimum = m_mapMaximum = m_outline.front();
            for (auto point : m_outline) {
                m_mapMinimum = glm::min(m_mapMinimum, point);
                m_mapMaximum = glm::max(m_mapMaximum, point);
            }
            m_cachedTrack = &track;
        }
        auto const display = ImGui::GetIO().DisplaySize;
        float const uiScale = std::min(display.x / 640.f, display.y / 480.f);
        bool const local = m_mode == 0, centred = m_mode == 2;
        // RacerRacerMap rectangle from the PC HUD layout. The full-track
        // overlay keeps the same aspect ratio, enlarged around screen centre.
        ImVec2 size = centred ? ImVec2(360.f * uiScale, 330.f * uiScale) : ImVec2(display.x * .15f, display.y * .275f);
        ImVec2 origin =
            centred ? ImVec2((display.x - size.x) * .5f, (display.y - size.y) * .5f) : ImVec2(display.x * .846875f, display.y * .608f);
        auto const &player = *racers.front()->vehicle;
        glm::vec2 centre =
            local ? glm::vec2(player.carBodyModel.position.x, player.carBodyModel.position.z) : (m_mapMinimum + m_mapMaximum) * .5f;
        auto forward3 = player.carBodyModel.orientation * glm::vec3(0, 0, 1);
        glm::vec2 forward(forward3.x, forward3.z);
        if (glm::dot(forward, forward) > .001f)
            forward = glm::normalize(forward);
        else
            forward = {0, 1};
        float const mapScale = local ? std::min(size.x, size.y) / 220.f
                                     : std::min((size.x - 18 * uiScale) / std::max(1.f, m_mapMaximum.x - m_mapMinimum.x),
                                                (size.y - 18 * uiScale) / std::max(1.f, m_mapMaximum.y - m_mapMinimum.y));
        auto project = [&](glm::vec2 point) {
            point -= centre;
            if (local)
                point = {glm::dot(point, glm::vec2(forward.y, -forward.x)), glm::dot(point, forward)};
            return ImVec2(origin.x + size.x * .5f + point.x * mapScale * m_zoom, origin.y + size.y * .5f - point.y * mapScale * m_zoom);
        };
        auto &draw = *ImGui::GetBackgroundDrawList();
        draw.PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
        for (std::size_t i = 0; i < m_outline.size(); ++i) {
            auto a = project(m_outline[i]), b = project(m_outline[(i + 1) % m_outline.size()]);
            draw.AddLine(a, b, IM_COL32(0, 0, 0, 200), 5 * uiScale);
            draw.AddLine(a, b, IM_COL32(205, 205, 205, 230), 2 * uiScale);
        }
        for (auto const &racer : racers) {
            auto const &car = *racer->vehicle;
            auto p = project({car.carBodyModel.position.x, car.carBodyModel.position.z});
            auto const colour = car.vehicleState.colour;
            auto const tint =
                racer == racers.front() ? IM_COL32(255, 240, 0, 255) : ImGui::ColorConvertFloat4ToU32({colour.r, colour.g, colour.b, 1.f});
            draw.AddCircleFilled(p, 4 * uiScale, IM_COL32(0, 0, 0, 230));
            draw.AddCircleFilled(p, 2.5f * uiScale, tint);
        }
        draw.PopClipRect();
    }
} // namespace OpenNFS
