#pragma once

#include "TrackAmbience.h"
#include "../../Scene/NFS4TrackIdentity.h"
#include <Entities/Track.h>
#include <NFS4/PC/CollisionData.h>

namespace OpenNFS::NFS4 {
    struct TrackAmbienceScene {
        int originalTrack{};
        std::vector<std::array<std::int16_t, 300>> neighbours;
        std::vector<std::uint32_t> sourceCounts;
        std::vector<StaticTrackEmitter> firstEmitters;
    };

    inline TrackAmbienceScene TrackAudioFromAssets(LibOpenNFS::Track const &track) {
        if (track.nfsVersion != NFSVersion::NFS_4 || !track.nfs4Collision ||
            track.nfs4Collision->blocks.size() != track.trackBlocks.size())
            throw std::invalid_argument("Missing original NFS4 track sound neighbourhoods");
        TrackAmbienceScene scene;
        scene.originalTrack = OriginalTrackIndex(track.name);
        for (std::size_t block = 0; block < track.trackBlocks.size(); ++block) {
            auto &neighbours = scene.neighbours.emplace_back();
            auto const &raw = track.nfs4Collision->blocks[block].header.nbdData;
            for (unsigned i = 0; i < neighbours.size(); ++i) neighbours[i] = raw[i].blk;
            auto const &sounds = track.trackBlocks[block].sounds;
            scene.sourceCounts.push_back(static_cast<std::uint32_t>(sounds.size()));
            auto &emitter = scene.firstEmitters.emplace_back();
            if (sounds.empty()) continue;
            if (!sounds.front().originalPositionQ16) throw std::invalid_argument("Missing original sound source coordinate");
            auto const &position = *sounds.front().originalPositionQ16;
            emitter = {{position.x, position.y, position.z}, sounds.front().type};
        }
        return scene;
    }
}
