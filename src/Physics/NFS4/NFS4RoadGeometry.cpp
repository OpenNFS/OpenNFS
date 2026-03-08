#include "NFS4RoadGeometry.h"
#include <stdexcept>

namespace OpenNFS::NFS4 {
    RoadFrame ContactFrame(RoadScene const &scene, RoadContact const &contact) {
        if (contact.polygon<0 || contact.outsideSide!=0) {
            auto const &row=scene.rows.at(contact.row);
            return {row.basis,row.position};
        }
        auto const &n=contact.normal;
        auto const &f=contact.forward;
        Matrix3 basis{n.y*f.z-n.z*f.y,n.z*f.x-n.x*f.z,n.x*f.y-n.y*f.x,
                      n.x,n.y,n.z,f.x,f.y,f.z};
        return {basis,scene.blocks.at(contact.block).polygons.at(contact.polygon).vertices[0]};
    }
    namespace {
        bool Contains(RoadPolygon const &polygon, Vector3 const &point) {
            for (unsigned i = 0; i < 4; ++i) {
                auto const &a = polygon.vertices[i], &b = polygon.vertices[(i+1)%4];
                if ((point.z-b.z)*(a.x-b.x) > (point.x-b.x)*(a.z-b.z)) return false;
            }
            return true;
        }
        unsigned NearestRow(RoadScene const &scene, unsigned block, Vector3 const &point) {
            unsigned const first = block * 8;
            auto distance = [&](unsigned row) {
                float const x = point.x-scene.rows[row].position.x, z = point.z-scene.rows[row].position.z;
                return x*x + z*z;
            };
            unsigned nearest = first;
            float best = distance(first);
            for (unsigned row=first+1; row<first+scene.blocks[block].rowCount; ++row) {
                float const value = distance(row);
                if (value < best) { nearest=row; best=value; }
            }
            return nearest;
        }
    }
    bool QueryRoad(RoadScene const &scene, Vector3 const &point, RoadContact &contact) {
        if (scene.blocks.empty() || scene.rows.empty() || contact.row >= scene.rows.size())
            throw std::invalid_argument("Invalid High Stakes road query scene or initial row");
        if (contact.polygon >= 0 && contact.block < scene.blocks.size() &&
            static_cast<unsigned>(contact.polygon) < scene.blocks[contact.block].polygons.size() &&
            Contains(scene.blocks[contact.block].polygons[contact.polygon],point)) {
            contact.rowChanged=false; contact.polygonChanged=false;
            return true;
        }
        unsigned backward=contact.row/8, forward=(backward+1)%scene.blocks.size();
        unsigned closestBlock=backward;
        float closestDistance=0;
        for (unsigned step=0; step<scene.blocks.size(); ++step) {
            unsigned block;
            if (step%2 == 0) { block=backward; backward=backward ? backward-1 : static_cast<unsigned>(scene.blocks.size()-1); }
            else { block=forward; forward=(forward+1)%scene.blocks.size(); }
            auto const &candidate=scene.blocks[block];
            if (candidate.rowCount==0 || block*8+candidate.rowCount>scene.rows.size())
                throw std::invalid_argument("Invalid High Stakes block row range");
            if (candidate.minimum.z<=point.z && point.z<=candidate.maximum.z &&
                candidate.minimum.x<=point.x && point.x<=candidate.maximum.x) {
                auto coordinate=[](float value,float low,float high) {
                    if (high<=low) throw std::invalid_argument("Degenerate High Stakes road block bounds");
                    return static_cast<std::uint8_t>(((value-low)*255.0f)/(high-low));
                };
                auto const x=coordinate(point.x,candidate.minimum.x,candidate.maximum.x);
                auto const z=coordinate(point.z,candidate.minimum.z,candidate.maximum.z);
                for (unsigned p=0; p<candidate.polygons.size(); ++p) {
                    auto const &polygon=candidate.polygons[p];
                    if (z<polygon.minZ || z>polygon.maxZ || x<polygon.minX || x>polygon.maxX || !Contains(polygon,point)) continue;
                    unsigned const row=NearestRow(scene,block,point);
                    // Original flags are sticky until the cache-hit path or reset.
                    if (contact.block!=block || contact.polygon!=static_cast<int>(p)) contact.polygonChanged=true;
                    if (contact.row!=row) contact.rowChanged=true;
                    contact.row=row; contact.block=block; contact.polygon=static_cast<int>(p);
                    contact.queryPosition=point; contact.normal=polygon.normal; contact.forward=polygon.forward;
                    contact.outsideSide=0;
                    return true;
                }
            }
            float const x=point.x-(candidate.minimum.x+candidate.maximum.x)*.5f;
            float const z=point.z-(candidate.minimum.z+candidate.maximum.z)*.5f;
            float const distance=z*z+x*x;
            if (step==0 || distance<closestDistance) { closestBlock=block; closestDistance=distance; }
        }
        contact.row=NearestRow(scene,closestBlock,point);
        contact.block=contact.row/8;
        contact.polygon=-1;
        contact.rowChanged=false; contact.polygonChanged=false;
        contact.queryPosition=point;
        auto const &a=scene.rows[contact.row].position;
        auto const &b=scene.rows[(contact.row+1)%scene.rows.size()].position;
        contact.outsideSide=(point.x-b.x)*(a.z-b.z)<(a.x-b.x)*(point.z-b.z) ? 8 : 2;
        return false;
    }
}
