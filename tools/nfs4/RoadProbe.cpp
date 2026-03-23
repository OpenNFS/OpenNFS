// Headless real-asset query probe. No original assets are redistributed.
#include "../../src/Physics/NFS4/NFS4TrackAdapter.h"
#include "../../src/Physics/NFS4/NFS4Recovery.h"
#include <NFS4/PC/FRD/FrdFile.h>
#include <NFS4/PC/HeightsFile.h>
#include <iostream>
#include <cmath>

int main(int argc,char **argv) {
    if (argc!=2) { std::cerr<<"Usage: NFS4RoadProbe path/to/tr.frd\n"; return 2; }
    try {
        LibOpenNFS::NFS4::FrdFile frd;
        if (!LibOpenNFS::NFS4::FrdFile::Load(argv[1],frd)) throw std::runtime_error("Cannot load High Stakes FRD");
        LibOpenNFS::NFS4::CollisionData collision;
        collision.virtualRoad=frd.vroadBlocks;
        collision.animatedObjects=LibOpenNFS::NFS4::CollectAnimatedObjects(frd);
        auto const animations=OpenNFS::NFS4::AnimationsFromTrack(collision,true);
        OpenNFS::NFS4::AnimatedScenery scenery(animations);
        unsigned animatedColliders=0;
        for (auto const &object:scenery.Objects()) if (object.collidable) ++animatedColliders;
        for (int tick=0;tick<1024;++tick) {
            scenery.Advance(tick);
            for (auto const &object:scenery.Objects()) {
                if (!std::isfinite(object.position.x) || !std::isfinite(object.position.y) || !std::isfinite(object.position.z))
                    throw std::runtime_error("Nonfinite scenery animation position");
                for (auto value:object.basis) if (!std::isfinite(value)) throw std::runtime_error("Nonfinite scenery animation basis");
            }
        }
        if (!LibOpenNFS::NFS4::LoadCeilingHeights(std::filesystem::path(argv[1]).parent_path()/"heights.sim",
            collision.virtualRoad.size(),collision.ceilingHeights)) throw std::runtime_error("Invalid ceiling height data");
        auto const directory=std::filesystem::path(argv[1]).parent_path();
        if (!LibOpenNFS::NFS4::LoadSpeedFile(directory/"spdfa.bin",collision.virtualRoad.size(),collision.forwardSpeed) ||
            !LibOpenNFS::NFS4::LoadSpeedFile(directory/"spdra.bin",collision.virtualRoad.size(),collision.reverseSpeed))
            throw std::runtime_error("Invalid forward/reverse speed data");
        for (auto const &b:frd.trackBlocks)
            collision.blocks.push_back({b.header,b.vertices,b.polyVroadData,b.polygonData,b.xobj,b.xobj2});
        auto const scene=OpenNFS::NFS4::RoadsFromTrack(collision);
        unsigned availableLanes=0;
        for (unsigned index=0;index<scene.rows.size();++index) {
            auto const &row=scene.rows[index]; auto const &raw=collision.virtualRoad[index];
            if ((!collision.forwardSpeed.recoveryOffsets.empty() &&
                 std::bit_cast<std::uint32_t>(row.forwardRecoveryOffset)!=std::bit_cast<std::uint32_t>(collision.forwardSpeed.recoveryOffsets[index])) ||
                (!collision.reverseSpeed.recoveryOffsets.empty() &&
                 std::bit_cast<std::uint32_t>(row.reverseRecoveryOffset)!=std::bit_cast<std::uint32_t>(collision.reverseSpeed.recoveryOffsets[index])))
                throw std::runtime_error("Recovery offsets changed in adapter");
            if (row.leftLaneWidth!=raw.unknown1[0] || row.rightLaneWidth!=raw.unknown1[1] ||
                std::bit_cast<std::uint32_t>(row.leftLaneCount)!=raw.unknown2[1] ||
                std::bit_cast<std::uint32_t>(row.rightLaneCount)!=raw.unknown2[2] || row.laneMask!=raw.unknown2[3])
                throw std::runtime_error("Lane metadata changed in adapter");
            for (int lane=0;lane<14;++lane) {
                if (OpenNFS::NFS4::RoadLaneAvailable(row,lane)) ++availableLanes;
                float const offset=lane<7 ? (float(lane)-6.5f)*row.leftLaneWidth : (float(lane)-6.5f)*row.rightLaneWidth;
                (void)OpenNFS::NFS4::RoadLane(row,offset);
            }
        }
        auto const roadside=OpenNFS::NFS4::RoadsideObjectsFromTrack(collision);
        unsigned roadsideCount=0,collidableRoadside=0;
        for (unsigned block=0;block<roadside.size();++block) {
            auto const &raw=collision.blocks[block].objectReferences;
            if (roadside[block].size()!=raw.size()) throw std::runtime_error("Roadside record count changed");
            for (unsigned index=0;index<raw.size();++index) {
                auto const &object=roadside[block][index]; auto const &source=raw[index];
                if (object.position!=std::array<std::int32_t,3>{source.pt.x,source.pt.y,source.pt.z} ||
                    std::bit_cast<std::uint16_t>(object.radius)!=source.unknown1 || object.stateIndex!=source.globalno ||
                    object.flags!=source.collision) throw std::runtime_error("Roadside record changed in adapter");
                ++roadsideCount;
                if (object.flags&3) ++collidableRoadside;
            }
        }
        unsigned collisionNeighbors=0,wallEdges=0;
        for (unsigned index=0;index<scene.blocks.size();++index) {
            auto const &block=scene.blocks[index]; auto const &raw=collision.blocks[index];
            if (!OpenNFS::NFS4::BlocksConnected(scene,index,index)) throw std::runtime_error("Block is not connected to itself");
            for (unsigned n=0;n<8;++n) {
                if (block.neighbors[n]!=raw.header.neighbors[n]) throw std::runtime_error("Collision neighbor changed in adapter");
                if (block.neighbors[n]<scene.blocks.size()) {
                    ++collisionNeighbors;
                    if (!OpenNFS::NFS4::BlocksConnected(scene,index,block.neighbors[n])) throw std::runtime_error("Collision neighbor was lost");
                }
            }
            for (unsigned polygon=0;polygon<block.polygons.size();++polygon) {
                for (unsigned edge=0;edge<4;++edge) {
                    auto const flag=block.polygons[polygon].wallEdges[edge];
                    if (flag!=raw.polygonRoad[polygon].flags[edge]) throw std::runtime_error("Wall edge flag changed in adapter");
                    if (flag) ++wallEdges;
                }
            }
        }
        OpenNFS::NFS4::RoadContact contact;
        unsigned hits=0,queries=0,centerHits=0,ceilingRows=0;
        for (unsigned row=0;row<scene.rows.size();++row) {
            auto const &road=scene.rows[row];
            if (road.leftType==2 || road.rightType==2) ++ceilingRows;
            if (road.ceilingHeight!=collision.ceilingHeights[row]) throw std::runtime_error("Ceiling height changed in adapter");
            for (int offset=-3;offset<=3;++offset) {
                auto point=road.position;
                point.x+=road.basis[0]*static_cast<float>(offset)*5;
                point.z+=road.basis[2]*static_cast<float>(offset)*5;
                bool const found=OpenNFS::NFS4::QueryRoad(scene,point,contact);
                ++queries;
                if (found) { ++hits; if (offset==0) ++centerHits; }
                if (contact.row>=scene.rows.size()) throw std::runtime_error("Query returned invalid road row");
            }
        }
        std::cout<<"rows="<<scene.rows.size()<<" blocks="<<scene.blocks.size()<<" queries="<<queries
                 <<" collision_neighbors="<<collisionNeighbors<<" wall_edges="<<wallEdges
                 <<" roadside_records="<<roadsideCount<<" collidable_roadside="<<collidableRoadside
                 <<" animated_objects="<<animations.size()<<" animated_collision_candidates="<<animatedColliders
                 <<" available_lanes="<<availableLanes
                 <<" polygon_hits="<<hits<<" center_hits="<<centerHits<<" ceiling_rows="<<ceilingRows<<'\n';
        if (hits==0) throw std::runtime_error("No road polygons found in the loaded track");
    } catch (std::exception const &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
