// Headless real-asset query probe. No original assets are redistributed.
#include "../../src/Physics/NFS4/NFS4TrackAdapter.h"
#include <NFS4/PC/FRD/FrdFile.h>
#include <NFS4/PC/HeightsFile.h>
#include <iostream>

int main(int argc,char **argv) {
    if (argc!=2) { std::cerr<<"Usage: NFS4RoadProbe path/to/tr.frd\n"; return 2; }
    try {
        LibOpenNFS::NFS4::FrdFile frd;
        if (!LibOpenNFS::NFS4::FrdFile::Load(argv[1],frd)) throw std::runtime_error("Cannot load High Stakes FRD");
        LibOpenNFS::NFS4::CollisionData collision;
        collision.virtualRoad=frd.vroadBlocks;
        if (!LibOpenNFS::NFS4::LoadCeilingHeights(std::filesystem::path(argv[1]).parent_path()/"heights.sim",
            collision.virtualRoad.size(),collision.ceilingHeights)) throw std::runtime_error("Invalid ceiling height data");
        for (auto const &b:frd.trackBlocks)
            collision.blocks.push_back({b.header,b.vertices,b.polyVroadData,b.polygonData,b.xobj,b.xobj2});
        auto const scene=OpenNFS::NFS4::RoadsFromTrack(collision);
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
                 <<" polygon_hits="<<hits<<" center_hits="<<centerHits<<" ceiling_rows="<<ceilingRows<<'\n';
        if (hits==0) throw std::runtime_error("No road polygons found in the loaded track");
    } catch (std::exception const &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
