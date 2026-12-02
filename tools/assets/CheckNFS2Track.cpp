#include <NFS2/NFS2Loader.h>
#include <Shared/FSH/FshArchive.h>
#include <Shared/HRZ/TrackSky.h>
#include <cmath>
#include <iostream>

namespace OpenNFS::Tools::Assets {

    int CheckNFS2Track(int argc, char **argv) {
        try {
            if (argc != 3 || (std::string(argv[2]) != "2" && std::string(argv[2]) != "se"))
                throw std::runtime_error("Usage: AssetTool nfs2-track track-base-path 2|se");
            auto const version = std::string(argv[2]) == "se" ? NFSVersion::NFS_2_SE : NFSVersion::NFS_2;
            auto const track = LibOpenNFS::NFS2::Loader<LibOpenNFS::NFS2::PC>::LoadTrack(version, argv[1]);
            if (!track.sky || track.sky->panorama.rgba.empty() ||
                track.sky->panorama.rgba.size() != size_t(track.sky->panorama.width) * track.sky->panorama.height * 4)
                throw std::runtime_error("Missing NFS2 horizon");
            LibOpenNFS::NFS2::TrkFile<LibOpenNFS::NFS2::PC> rawTrack;
            if (!LibOpenNFS::NFS2::TrkFile<LibOpenNFS::NFS2::PC>::Load(std::string(argv[1]) + ".trk", rawTrack, version))
                throw std::runtime_error("Cannot load reference geometry");
            std::size_t wrappedNeighbours = 0;
            for (auto const &superBlock : rawTrack.superBlocks) {
                for (auto rawBlock : superBlock.trackBlocks) {
                    using LibOpenNFS::NFS2::ExtraBlockID;
                    if (!rawBlock.IsBlockPresent(ExtraBlockID::NEIGHBOUR_BLOCK_ID))
                        continue;
                    auto const &rawNeighbours = rawBlock.GetExtraObjectBlock(ExtraBlockID::NEIGHBOUR_BLOCK_ID).blockNeighbours;
                    auto const &neighbours = track.trackBlocks.at(rawBlock.serialNum).neighbourIds;
                    if (rawNeighbours.size() != neighbours.size())
                        throw std::runtime_error("Lost visibility entries");
                    for (std::size_t i = 0; i < neighbours.size(); ++i) {
                        auto const count = static_cast<int64_t>(rawTrack.nBlocks);
                        auto const expected = (int64_t(rawNeighbours[i]) % count + count) % count;
                        wrappedNeighbours += rawNeighbours[i] < 0;
                        if (neighbours[i] != expected)
                            throw std::runtime_error("Incorrect wrapped visibility block");
                    }
                }
            }
            std::size_t vertices = 0;
            auto check = [&](auto const &entity) {
                if (!entity.animKeyframes.empty()) {
                    if (entity.animation.size() != entity.animKeyframes.size() || entity.animationFrameSeconds <= 0)
                        throw std::runtime_error("Lost NFS2 animation frames");
                    if (glm::distance(entity.animation.front().position, entity.geometry.initialPosition) > .001f)
                        throw std::runtime_error("NFS2 animation starts away from its placed origin");
                    for (auto const &frame : entity.animation)
                        if (!std::isfinite(glm::dot(frame.rotation, frame.rotation)))
                            throw std::runtime_error("Invalid NFS2 animation rotation");
                }
                auto const &g = entity.geometry;
                vertices += g.m_vertices.size();
                if (g.m_uvs.size() != g.m_vertices.size() || g.m_normals.size() != g.m_vertices.size() ||
                    g.m_textureIndices.size() != g.m_vertices.size() || g.m_shadingData.size() != g.m_vertices.size())
                    throw std::runtime_error("Inconsistent track vertex attributes");
                for (auto const &normal : g.m_normals)
                    if (!std::isfinite(normal.x) || !std::isfinite(normal.y) || !std::isfinite(normal.z))
                        throw std::runtime_error("Nonfinite track normal");
                for (auto const &p : g.m_vertices)
                    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
                        throw std::runtime_error("Nonfinite track vertex");
                for (auto const &uv : g.m_uvs)
                    if (!std::isfinite(uv.x) || !std::isfinite(uv.y))
                        throw std::runtime_error("Nonfinite track UV");
                for (auto const id : g.m_textureIndices)
                    if (!track.trackTextureAssets.contains(id))
                        throw std::runtime_error("Missing polygon texture");
            };
            for (auto const &block : track.trackBlocks) {
                if (block.id >= track.trackBlocks.size() || track.trackBlocks[block.id].id != block.id)
                    throw std::runtime_error("Track block order does not match renderer indexing");
                for (auto const neighbour : block.neighbourIds)
                    if (neighbour >= track.trackBlocks.size())
                        throw std::runtime_error("Invalid visible track block");
                for (auto const &entity : block.track)
                    check(entity);
                for (auto const &entity : block.objects)
                    check(entity);
                for (auto const &entity : block.lanes)
                    check(entity);
            }
            for (auto const &entity : track.globalObjects)
                check(entity);
            for (auto const &[id, texture] : track.trackTextureAssets)
                if (!texture.width || !texture.height || texture.data.size() != std::size_t(texture.width) * texture.height * 4)
                    throw std::runtime_error("Invalid decoded texture dimensions");
            LibOpenNFS::Shared::FshArchive archive;
            if (!archive.Load(track.texturePath))
                throw std::runtime_error("Cannot load reference texture archive");
            std::size_t keyedPixels = 0, previouslyOpaque = 0;
            uint8_t const keyGreen = version == NFSVersion::NFS_2_SE ? 248 : 0;
            for (std::size_t id = 0; id < archive.Textures().size(); ++id) {
                auto const raw = archive.Textures()[id].ToRGBA();
                auto const &decoded = track.trackTextureAssets.at(static_cast<uint32_t>(id)).data;
                for (std::size_t pixel = 0; pixel < raw.size(); pixel += 4) {
                    bool const keyed = raw[pixel] == 0 && raw[pixel + 1] == keyGreen && raw[pixel + 2] == 0;
                    if (keyed) {
                        ++keyedPixels;
                        previouslyOpaque += raw[pixel + 3] != 0;
                    }
                    for (std::size_t channel = 0; channel < 4; ++channel) {
                        uint8_t const expected = keyed && channel == 3 ? 0 : raw[pixel + channel];
                        if (decoded[pixel + channel] != expected)
                            throw std::runtime_error("Texture colour key or source pixel mismatch");
                    }
                }
            }
            if (!vertices || track.virtualRoad.empty())
                throw std::runtime_error("Empty track geometry/road");
            for (auto const &road : track.virtualRoad) {
                if (glm::length(road.respawn - (road.rightWall - road.leftWall) * 0.5f) > 0.00001f)
                    throw std::runtime_error("Road reset position is not centered between borders");
                for (auto const direction : {road.forward, road.right, road.normal}) {
                    float const length = glm::length(direction);
                    if (!std::isfinite(length) || length < 0.9f || length > 1.1f)
                        throw std::runtime_error("Road basis is not a dimensionless direction");
                }
            }
            std::cout << "blocks=" << track.trackBlocks.size() << " textures=" << track.trackTextureAssets.size()
                      << " vertices=" << vertices << " road=" << track.virtualRoad.size() << " keyed=" << keyedPixels
                      << " repaired=" << previouslyOpaque << " negativeNeighbours=" << wrappedNeighbours << '\n';
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Assets
