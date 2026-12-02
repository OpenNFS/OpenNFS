#include "../../src/Menu/MenuCatalog.h"
#include "Scenarios.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

namespace OpenNFS::Tools {
    bool RunTrackScenario(SceneContext const &context, std::shared_ptr<Track> const &track) {
        auto const &options = context.options;
        auto const &window = context.window;
        auto const &logger = context.logger;
        auto const version = options.version, carVersion = options.carVersion;

        if (!options.mode.empty() && options.mode == "props") {
            PhysicsManager physics(track);
            unsigned solid{}, dynamic{};
            std::vector<std::pair<Entity *, btVector3>> solidPositions;
            for (auto const &block : track->perTrackblockEntities)
                for (auto const &entity : block) {
                    if (!entity->Collidable() || entity->Type() == LibOpenNFS::EntityType::ROAD)
                        continue;
                    if (!entity->RigidBody()->isInWorld())
                        throw std::runtime_error("Collidable prop missing from physics world");
                    if (entity->Dynamic())
                        ++dynamic;
                    else {
                        ++solid;
                        if (entity->RigidBody()->getInvMass() != 0)
                            throw std::runtime_error("Solid prop has mass");
                        solidPositions.emplace_back(entity.get(), entity->RigidBody()->getWorldTransform().getOrigin());
                    }
                }
            if (!solid || !dynamic)
                throw std::runtime_error("Probe track needs both solid and knockable props");
            ValidateTrackEffects(*track, physics);
            for (auto const &[entity, position] : solidPositions)
                if (entity->RigidBody()->getWorldTransform().getOrigin() != position)
                    throw std::runtime_error("Solid prop moved during contact simulation");
            std::cout << "Registered " << solid << " solid and " << dynamic << " knockable props\n";
            return true;
        }

        if (!options.mode.empty() && options.mode == "finish-session") {
            ValidateRaceFinish(window, logger, track, carVersion, options.carName.c_str(), options.output.c_str());
            return true;
        }
        if (!options.mode.empty() && options.mode == "skid-cache") {
            ValidateSkidCache(version == NFSVersion::NFS_4
                                  ? std::filesystem::path(track->Assets().basePath).parent_path().parent_path() / "gameart/sfx.fsh"
                                  : std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/render/pc/sfx.fsh",
                              version == NFSVersion::NFS_4);
            return true;
        }
        if (!options.mode.empty() && (options.mode == "fallback-ai" || options.mode == "fallback-ai3")) {
            ValidateFallbackAI(track,
                               options.explicitCarVersion       ? carVersion
                               : options.mode == "fallback-ai3" ? NFSVersion::NFS_3
                                                                : NFSVersion::NFS_4,
                               options.carName.c_str());
            return true;
        }
        if (version == NFSVersion::NFS_3_PS1)
            std::cout << "Track selector label: " << TrackMenuValue(version, options.trackName.c_str(), "name", options.trackName.c_str())
                      << '\n';
        unsigned textureClips = 0;
        auto reportTextures = [&](auto const &objects, unsigned block) {
            for (auto const &object : objects)
                for (auto const &clip : object.geometry.textureAnimations) {
                    if (textureClips++ < 12)
                        std::cout << "Texture animation block=" << block << " frames=" << clip.frames.size()
                                  << " first=" << clip.frames.front().texture << " seconds=" << clip.frameSeconds << '\n';
                }
        };
        for (auto const &block : track->Assets().trackBlocks) {
            reportTextures(block.track, block.id);
            reportTextures(block.objects, block.id);
        }
        reportTextures(track->Assets().globalObjects, 9999);
        std::cout << "Texture clips=" << textureClips << '\n';
        if (!options.mode.empty() && options.mode == "ai") {
            ValidateAIProgress(track, options.carName.c_str());
            return true;
        }

        return false;
    }
} // namespace OpenNFS::Tools
