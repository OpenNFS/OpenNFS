#pragma once

#include "../Config.h"
#include "../Input/InputManager.h"
#include "../Scene/Track.h"
#include "../UI/UIResource.h"
#include <map>

namespace OpenNFS {
    struct TrackPreview {
        UIResource scene{0, 1280, 720};
        UIResource route{0, 512, 512};
        std::vector<glm::vec3> routePoints;
    };

    // Capture original geometry once, then release the large track and keep only thumbnails.
    // The cache belongs to GameContext so returning to selection doesn't reload tracks.
    class TrackPreviewCache {
      public:
        TrackPreviewCache() = default;
        TrackPreviewCache(TrackPreviewCache const &) = delete;
        TrackPreviewCache &operator=(TrackPreviewCache const &) = delete;
        ~TrackPreviewCache();
        TrackPreview const &Get(NFSVersion version, std::string const &name, InputManager const &input);

      private:
        std::map<std::string, TrackPreview> previews;

        static void Upload(UIResource &image, unsigned char const *pixels);

        static void Capture(Track const &track, std::string const &key, InputManager const &input, UIResource &image, int study = -1);

        static void MakeRoute(Track const &track, UIResource &image);
    };
} // namespace OpenNFS
