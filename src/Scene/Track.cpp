#include "Track.h"

#include "Common/TextureUtils.h"

namespace OpenNFS {
    Track::Track(LibOpenNFS::Track track) : m_assets(std::move(track)), cullTree(kCullTreeInitialSize) {
        assetPath = TRACK_PATH + magic_enum::enum_name(m_assets.nfsVersion).data() + "/" + m_assets.name;
        this->_GenerateEntities();
        this->_LoadTextures();
        this->_GenerateSpline();
        this->_GenerateAabbTree();
    }

    Track::~Track() {
        glDeleteTextures(1, &textureArrayID);
    }

    void Track::_LoadTextures() {
        // Only extract textures if they weren't loaded directly from FSH
        // Check if any texture asset has pixel data - if so, skip extraction
        bool const hasDirectPixelData = !m_assets.trackTextureAssets.empty() && m_assets.trackTextureAssets.begin()->second.HasPixelData();
        if (!hasDirectPixelData) {
            CHECK_F(LibOpenNFS::TextureUtils::ExtractTrackTextures(m_assets.basePath, m_assets.name, m_assets.nfsVersion, assetPath),
                    "Could not extract %s texture pack", m_assets.name.c_str());
        }

        // Load textures into GL objects
        for (auto &[id, trackTextureAsset] : m_assets.trackTextureAssets) {
            textureMap[id] = GLTexture::LoadTexture(m_assets.nfsVersion, trackTextureAsset);
        }
        textureArrayID = GLTexture::MakeTextureArray(textureMap, false);
    }

    void Track::_GenerateEntities() {
        perTrackblockEntities.resize(m_assets.trackBlocks.size());
        for (auto &trackBlock : m_assets.trackBlocks) {
            for (auto &trackObject : trackBlock.objects) {
                // Animated entities go to the global vector
                auto &entityList{trackObject.animKeyframes.empty() ? perTrackblockEntities.at(trackBlock.id) : globalEntities};
                entityList.emplace_back(std::make_shared<Entity>(trackObject));
            }
            for (auto &trackSurface : trackBlock.track) {
                perTrackblockEntities.at(trackBlock.id).emplace_back(std::make_shared<Entity>(trackSurface));
            }
            for (auto &trackLane : trackBlock.lanes) {
                perTrackblockEntities.at(trackBlock.id).emplace_back(std::make_shared<Entity>(trackLane));
            }
            for (auto &trackLight : trackBlock.lights) {
                perTrackblockEntities.at(trackBlock.id).emplace_back(std::make_shared<Entity>(trackLight));
            }
        }
        for (auto &trackGlobalObject : m_assets.globalObjects) {
            globalEntities.emplace_back(std::make_shared<Entity>(trackGlobalObject));
        }

        // Enable all models to ensure GL Buffers are generated for track
        for (auto const &trackBlockEntities : perTrackblockEntities) {
            for (auto const &entity : trackBlockEntities) {
                entity->Model().Enable();
                entity->UpdateMatrices();
            }
        }
        for (auto const &globalEntity : globalEntities) {
            globalEntity->Model().Enable();
            globalEntity->UpdateMatrices();
        }
    }

    void Track::_GenerateSpline() {
        // Build a spline through the center of the track
        std::vector<glm::vec3> cameraPoints;
        cameraPoints.reserve(m_assets.trackBlocks.size());
        for (auto &trackBlock : m_assets.trackBlocks) {
            cameraPoints.emplace_back(trackBlock.position.x, trackBlock.position.y + 0.2, trackBlock.position.z);
        }
        centerSpline = HermiteCurve(cameraPoints, 0.1f, 0.0f);
    }

    void Track::_GenerateAabbTree() {
        // Build an optimised BvH of AABB's so that culling for render becomes cheap
        for (auto const &trackBlockEntities : perTrackblockEntities) {
            for (auto const &entity : trackBlockEntities) {
                cullTree.insertObject(entity);
            }
        }
        for (auto const &globalEntity : globalEntities) {
            cullTree.insertObject(globalEntity);
        }
    }
} // namespace OpenNFS
