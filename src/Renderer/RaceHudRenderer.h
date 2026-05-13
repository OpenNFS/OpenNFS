#pragma once

#include <GL/glew.h>
#include <imgui.h>
#include <Common/NFSVersion.h>
#include "../UI/HudLayout.h"
#include "../UI/UIBitmapFont.h"
#include "../UI/RaceTelemetry.h"
#include "../Race/RaceStanding.h"

namespace OpenNFS {
    // Owns only HUD resources and presentation; receives a read-only telemetry snapshot.
    class RaceHudRenderer {
      public:
        RaceHudRenderer() = default;
        ~RaceHudRenderer();
        RaceHudRenderer(RaceHudRenderer const &) = delete;
        RaceHudRenderer &operator=(RaceHudRenderer const &) = delete;
        bool Draw(RaceTelemetry const &telemetry, NFSVersion version, bool metric,
                  std::optional<RaceStanding> const &standing = {});
      private:
        void Load(NFSVersion version, int redlineRpm);
        void DrawLabel(ImDrawList &draw, std::string const &text, ImVec2 position, float scale, ImU32 colour) const;
        void Clear();
        HudLayout m_layout;
        UIBitmapFont m_font;
        GLuint m_atlas{}, m_tachometer{}, m_fontTexture{};
        int m_face{};
        NFSVersion m_version{NFSVersion::NFS_4};
        bool m_attempted{}, m_loaded{};
    };
}
