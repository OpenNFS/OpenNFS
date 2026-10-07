#pragma once

#include <Entities/Track.h>
#include <vector>

#include "../Physics/AABBTree.h"
#include "../Renderer/GLTexture.h"
#include "../Renderer/HermiteCurve.h"
#include "Entity.h"

namespace OpenNFS {
    class Track {
        // Assets outlive all instances which refer to their geometry.
        LibOpenNFS::Track m_assets;
        static constexpr uint32_t kCullTreeInitialSize{50000};

      public:
        explicit Track(LibOpenNFS::Track track);
        LibOpenNFS::Track const &Assets() const { return m_assets; }
        Track(Track const &) = delete;
        Track &operator=(Track const &) = delete;
        Track() : cullTree(kCullTreeInitialSize) {
        }
        ~Track();

        // GL 3D Render Data
        HermiteCurve centerSpline;
        GLuint textureArrayID{0};
        std::vector<std::vector<std::shared_ptr<Entity>>>
            perTrackblockEntities; // [Trackblock 0: [entity 0, entity 1, ...], Trackblock 1: [entity X, ...]]
        std::vector<std::shared_ptr<Entity>> globalEntities;
        AABBTree cullTree;

      private:
        void _LoadTextures();
        void _GenerateEntities();
        void _GenerateSpline();
        void _GenerateAabbTree();

        std::string assetPath;
        std::map<uint32_t, GLTexture> textureMap;
    };
} // namespace OpenNFS