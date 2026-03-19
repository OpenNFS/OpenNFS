#include "NFS4RoadGeometry.h"
#include <cmath>
#include <algorithm>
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
    bool RequiresWallContact(float bodyHeight,bool airborne,RoadPolygon const *predicted,
                             unsigned outsideSide,bool blocksConnected) {
        if (!predicted || outsideSide || !blocksConnected) return true;
        unsigned const surface=predicted->flags&31;
        if (surface==0 || surface==14) return true;
        float minimum=predicted->vertices[0].y;
        for (unsigned i=1;i<4;++i) minimum=std::min(minimum,predicted->vertices[i].y);
        constexpr double kGroundedWallHeightOffset=-.6, kAirborneWallHeightOffset=-2.0;
        float const threshold=static_cast<float>(double(minimum)+(airborne ? kAirborneWallHeightOffset : kGroundedWallHeightOffset));
        return bodyHeight<threshold;
    }

    unsigned WallBoundaryMask(Vector3 const &point,RoadPolygon const &current,bool samePolygon,
                              unsigned currentOutside,unsigned predictedOutside) {
        unsigned mask=currentOutside|predictedOutside;
        if (samePolygon) return mask;
        constexpr float kSideEdgeTolerance=1.5f;
        for (unsigned edge=0;edge<4;++edge) {
            auto const &a=current.vertices[edge]; auto const &b=current.vertices[(edge+1)%4];
            float const side=(b.x-a.x)*(point.z-a.z)-(point.x-a.x)*(b.z-a.z);
            if (side<=(edge%2 ? kSideEdgeTolerance : 0.0f)) mask|=1u<<edge;
        }
        return mask;
    }

    Vector3 WallEdgeNormal(RoadPolygon const &polygon,unsigned edgeMask) {
        unsigned edge;
        switch (edgeMask) { case 1:edge=0;break; case 2:edge=1;break; case 4:edge=2;break; case 8:edge=3;break;
            default:return {-0.0f,0,0}; }
        auto const &a=polygon.vertices[edge]; auto const &b=polygon.vertices[(edge+1)%4];
        Vector3 normal{-(b.z-a.z),0,b.x-a.x};
        float const length=std::sqrt(Dot(normal,normal));
        if (length!=0) {
            float const inverse=1.0f/length;
            normal.x*=inverse; normal.y*=inverse; normal.z*=inverse;
        }
        return normal;
    }

    bool BlocksConnected(RoadScene const &scene,unsigned current,unsigned predicted) {
        if (current==predicted) return true;
        if (current>=scene.blocks.size()) return false;
        auto const &neighbors=scene.blocks[current].neighbors;
        return std::find(neighbors.begin(),neighbors.end(),predicted)!=neighbors.end();
    }

}
