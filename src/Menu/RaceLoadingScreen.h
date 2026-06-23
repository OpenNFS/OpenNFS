#pragma once

#include "../UI/UIImage.h"
#include "../UI/UIManager.h"
#include "../UI/UIShape.h"
#include "MenuCatalog.h"
#include <Shared/FSH/FshArchive.h>

namespace OpenNFS {
    // Original NFS3 track slide, with progress tied to completed load stages.
    class RaceLoadingScreen {
      public:
        RaceLoadingScreen(NFSVersion version, std::string const &track) : m_ui("../resources/ui/menu/layout/raceLoading.json", {}) {
            m_ui.SetText("loadingTrack", TrackMenuValue(version, track, "name", track));
            if (version == NFSVersion::NFS_3 && track.size() == 6 && track.starts_with("trk00") && track.back() >= '0' &&
                track.back() <= '8') {
                LibOpenNFS::Shared::FshArchive archive;
                auto const path = std::string(RESOURCE_PATH) + "NFS_3/fedata/art/slides/t" + track.back() + "_00.qfs";
                if (archive.Load(path)) {
                    if (auto const *image = archive.GetTexture("back")) {
                        auto const pixels = image->ToRGBA();
                        glGenTextures(1, &m_texture);
                        glBindTexture(GL_TEXTURE_2D, m_texture);
                        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image->Width(), image->Height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                                     pixels.data());
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                        auto target = std::static_pointer_cast<UIImage>(m_ui.GetElementWithID("loadingArt"));
                        target->resource = UIResource{m_texture, image->Width(), image->Height()};
                    }
                }
            }
        }
        ~RaceLoadingScreen() {
            if (m_texture)
                glDeleteTextures(1, &m_texture);
        }
        RaceLoadingScreen(RaceLoadingScreen const &) = delete;
        RaceLoadingScreen &operator=(RaceLoadingScreen const &) = delete;

        void Render(unsigned completedStages) {
            m_ui.ResizeToWindow();
            constexpr char const *labels[]{"Loading track", "Loading player car", "Preparing opponents and race", "Ready"};
            auto const stage = std::min(completedStages, 3u);
            m_ui.SetText("loadingStatus", labels[stage]);
            auto fill = std::static_pointer_cast<UIShape>(m_ui.GetElementWithID("loadingFill"));
            auto bar = std::static_pointer_cast<UIShape>(m_ui.GetElementWithID("loadingBar"));
            fill->width = bar->width * float(stage) / 3.f;
            fill->visible = stage != 0;
            m_ui.Render();
        }

      private:
        UIManager m_ui;
        GLuint m_texture{};
    };
} // namespace OpenNFS
