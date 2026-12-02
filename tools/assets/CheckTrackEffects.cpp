#include <NFS3/CollisionData.h>
#include <NFS3/NFS3Loader.h>
#include <NFS4/PC/CollisionData.h>
#include <NFS4/PC/NFS4Loader.h>
#include <iostream>

namespace OpenNFS::Tools::Assets {

    int CheckTrackEffects(int argc, char **argv) {
        try {
            if (argc != 2 && argc != 3)
                throw std::runtime_error("Usage: AssetTool track-effects track-directory [4]");
            bool highStakes = argc == 3;
            auto const track = highStakes ? LibOpenNFS::NFS4::Loader::LoadTrack(argv[1]) : LibOpenNFS::NFS3::Loader::LoadTrack(argv[1]);
            if (highStakes) {
                LibOpenNFS::NFS4::FrdFile frd;
                LibOpenNFS::NFS4::FrdFile::Load(std::string(argv[1]) + "/tr.frd", frd);
                LibOpenNFS::Shared::FshArchive archive;
                archive.Load(track.texturePath, true);
                auto const laneTextureBase = static_cast<unsigned>(archive.Textures().size());
                LibOpenNFS::Shared::FshArchive effects;
                auto const effectsPath = std::filesystem::path(argv[1]).parent_path().parent_path() / "gameart/sfx.fsh";
                if (!effects.Load(effectsPath.string()))
                    throw std::runtime_error("Missing lane texture source");
                for (size_t i = 0; i < frd.trackBlocks.size(); ++i) {
                    auto const &source = frd.trackBlocks[i];
                    auto const &decoded = track.trackBlocks[i];
                    size_t roadVertices = 0, laneVertices = 0, expectedRoadVertices = 0;
                    for (auto const &mesh : decoded.track)
                        roadVertices += mesh.geometry.m_vertices.size();
                    for (auto const &mesh : decoded.lanes) {
                        laneVertices += mesh.geometry.m_vertices.size();
                        for (auto id : mesh.geometry.m_textureIndices) {
                            if (id < laneTextureBase || id >= laneTextureBase + 10)
                                throw std::runtime_error("Lane references a track texture");
                            auto const *texture = effects.GetTexture("lin" + std::to_string(id - laneTextureBase));
                            if (!texture || track.trackTextureAssets.at(id).data != texture->ToRGBA())
                                throw std::runtime_error("Lane texture differs from original SFX asset");
                        }
                    }
                    for (unsigned chunk = 4; chunk < 11; ++chunk)
                        if (chunk != 6)
                            expectedRoadVertices += source.header.sz[chunk] * 6;
                    if (roadVertices != expectedRoadVertices || laneVertices != source.header.sz[6] * 6)
                        throw std::runtime_error("Road chunks duplicated or discarded triangles");
                }
                std::cout << "Road chunk counts and shared lane textures verified\n";
                auto const &raw = *track.nfs4Collision;
                if (track.environmentRoad.size() != raw.virtualRoad.size() ||
                    track.collisionAnimations.size() != raw.animatedObjects.size())
                    throw std::runtime_error("Environment data lost rows or animations");
                for (unsigned i = 0; i < raw.virtualRoad.size(); ++i) {
                    auto const flags = raw.virtualRoad[i].unknown2[4];
                    auto const &row = track.environmentRoad[i];
                    if (track.virtualRoad[i].right != raw.virtualRoad[i].right * glm::vec3(-1, 1, 1))
                        throw std::runtime_error("HS lateral road direction was scaled or not reflected");
                    if (row.position != raw.virtualRoad[i].refPt || row.leftCovered != ((flags & 255) == 2) ||
                        row.rightCovered != (((flags >> 8) & 255) == 2))
                        throw std::runtime_error("Decoded HS environment differs from source");
                }
                for (unsigned i = 0; i < raw.animatedObjects.size(); ++i) {
                    auto const &source = raw.animatedObjects[i];
                    auto const &decoded = track.collisionAnimations[i];
                    if (decoded.entityID != source.entityIndex || decoded.delay != source.delay ||
                        decoded.frames.size() != source.keyframes.size())
                        throw std::runtime_error("Collision animation identity changed");
                    for (unsigned j = 0; j < source.keyframes.size(); ++j) {
                        auto const &frame = source.keyframes[j];
                        if (decoded.frames[j].position != std::array<std::int32_t, 3>{frame.pt.x, frame.pt.y, frame.pt.z} ||
                            decoded.frames[j].rotation != std::array<std::int16_t, 4>{frame.od.x, frame.od.y, frame.od.z, frame.od.w})
                            throw std::runtime_error("Collision animation precision changed");
                    }
                }
            } else {
                auto const &raw = track.nfs3Collision->virtualRoad;
                if (track.environmentRoad.size() != raw.size())
                    throw std::runtime_error("Missing environment roads");
                for (unsigned i = 0; i < raw.size(); ++i) {
                    auto const flags = (raw[i].unknown >> 16) & 255;
                    unsigned const left = flags >> 4, right = flags & 15;
                    auto const &row = track.environmentRoad[i];
                    if (track.virtualRoad[i].right != glm::vec3(raw[i].right) / 128.f * glm::vec3(-1, 1, 1))
                        throw std::runtime_error("NFS3 lateral road direction was not reflected");
                    if (row.fixedPosition != std::array<std::int32_t, 3>{raw[i].refPt.x, raw[i].refPt.y, raw[i].refPt.z} ||
                        row.leftCovered != ((left ? left : right) == 2) || row.rightCovered != ((right ? right : left) == 2))
                        throw std::runtime_error("Decoded NFS3 environment differs from source");
                }
            }
            if (highStakes) {
                unsigned matched = 0;
                for (auto const &block : track.nfs4Collision->blocks)
                    for (auto const &reference : block.objectReferences) {
                        if ((reference.collision & 3) != 2)
                            continue;
                        LibOpenNFS::TrackEntity const *mesh = nullptr;
                        for (auto const &renderBlock : track.trackBlocks)
                            for (auto const &object : renderBlock.objects)
                                if (object.entityID == reference.globalno && object.dynamic)
                                    mesh = &object;
                        if (!mesh)
                            throw std::runtime_error("Missing High Stakes breakable mesh " + std::to_string(reference.globalno));
                        auto const point = LibOpenNFS::Utils::FixedToFloat(reference.pt) * glm::vec3(-1, 1, 1);
                        // The collision origin need not be the mesh centroid, but
                        // must lie near its world bounds (small signs and props).
                        auto minimum = mesh->geometry.m_vertices.front(), maximum = minimum;
                        for (auto v : mesh->geometry.m_vertices) {
                            minimum = glm::min(minimum, v);
                            maximum = glm::max(maximum, v);
                        }
                        minimum += mesh->geometry.initialPosition - glm::vec3(2);
                        maximum += mesh->geometry.initialPosition + glm::vec3(2);
                        if (glm::any(glm::lessThan(point, minimum)) || glm::any(glm::greaterThan(point, maximum)))
                            throw std::runtime_error("High Stakes reference is outside its prop mesh");
                        ++matched;
                    }
                unsigned textureCount = 0;
                for (auto const &[id, texture] : track.trackTextureAssets)
                    textureCount += texture.blend == LibOpenNFS::TrackBlend::Additive;
                std::cout << "Additive textures " << textureCount << "\n";
                unsigned additive = 0;
                for (auto const &block : track.trackBlocks) {
                    for (auto const &object : block.objects)
                        additive += object.blend == LibOpenNFS::TrackBlend::Additive;
                    for (auto const &object : block.track)
                        additive += object.blend == LibOpenNFS::TrackBlend::Additive;
                }
                std::cout << matched << " High Stakes breakable references matched; " << additive << " additive meshes\n";

                return 0;
            }
            unsigned animations = 0, props = 0, shafts = 0;
            LibOpenNFS::NFS3::FrdFile source;
            if (!LibOpenNFS::NFS3::FrdFile::Load((std::filesystem::path(argv[1]) / (track.name + ".frd")).string(), source))
                throw std::runtime_error("Cannot load source object groups");
            std::vector<std::size_t> importedVertices(source.extraObjectBlocks.size());
            for (auto const &block : track.trackBlocks)
                for (auto const &object : block.objects) {
                    if (object.type == LibOpenNFS::EntityType::XOBJ)
                        importedVertices.at(object.entityID) += object.geometry.m_vertices.size();
                    if (!object.animation.empty()) {
                        ++animations;
                        std::cout << "Animation block " << block.id << ": " << object.animation.size() << " frames at "
                                  << object.animationFrameSeconds << " seconds/frame\n";
                        if (glm::distance(object.animation.front().position, object.geometry.initialPosition) > .001f)
                            throw std::runtime_error("Animation origin differs from its mesh");
                        for (auto const &frame : object.animation)
                            if (std::abs(glm::dot(frame.rotation, frame.rotation) - 1.f) > .001f)
                                throw std::runtime_error("Animation rotation is not normalized");
                    }
                    if (object.dynamic) {
                        ++props;
                        if (!object.collidable)
                            throw std::runtime_error("Dynamic prop has no contact");
                    }
                    if (object.blend == LibOpenNFS::TrackBlend::Additive) {
                        ++shafts;
                        auto const color = object.geometry.m_shadingData.front();
                        std::cout << "Shaft block " << block.id << " row " << block.virtualRoadStartIndex << " at "
                                  << object.geometry.position.x << ',' << object.geometry.position.z << " colour " << color.r << ','
                                  << color.g << ',' << color.b << ',' << color.a << '\n';
                    }
                }
            std::cout << animations << " animations, " << props << " dynamic props, " << shafts << " additive objects\n";
            for (std::size_t group = 0; group < source.extraObjectBlocks.size(); ++group) {
                std::size_t expectedVertices = 0;
                for (auto const &object : source.extraObjectBlocks[group].obj)
                    expectedVertices += object.nPolygons * 6;
                // Material splitting may create more entities, but must neither
                // duplicate nor discard any source triangles, including the final
                // shared group after the four groups belonging to each road block.
                if (importedVertices[group] != expectedVertices)
                    throw std::runtime_error("Extra-object group " + std::to_string(group) + ": expected " +
                                             std::to_string(expectedVertices) + " vertices, imported " +
                                             std::to_string(importedVertices[group]));
            }
            std::cout << "Every source extra-object triangle imported exactly once\n";
            if (track.name == "tr00" && (!animations || !props || !shafts))
                throw std::runtime_error("Expected Hometown effects missing");
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Assets
