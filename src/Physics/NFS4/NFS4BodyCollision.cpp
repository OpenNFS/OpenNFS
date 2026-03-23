#include "NFS4BodyCollision.h"
#include "../Shared/OriginalFloat.h"
#include <cmath>
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    namespace {
        Vector3 Scale(Vector3 const &v,float s) { return {v.x*s,v.y*s,v.z*s}; }
        Vector3 Subtract(Vector3 const &a,Vector3 const &b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
        Vector3 ContactVelocity(RoadBodyState const &body,Vector3 const &lever) {
            constexpr float kRadiansPerTurn=6.2831854820251465f;
            auto const a=Scale(body.angularVelocity,kRadiansPerTurn);
            return {a.y*lever.z-a.z*lever.y+body.velocity.x,
                    a.z*lever.x-a.x*lever.z+body.velocity.y,
                    a.x*lever.y-a.y*lever.x+body.velocity.z};
        }
        float Energy(CollisionBody const &b) {
            return BodyCollisionEnergy(b.body.velocity,b.body.angularVelocity,b.body.mass,b.body.inertia);
        }
    }
    CollisionBody PrepareCollisionBody(float mass,Vector3 const &half,unsigned shape,float response) {
        if (shape>3) throw std::invalid_argument("Invalid High Stakes collision body shape");
        CollisionBody result;
        auto &body=result.body;
        body.mass=mass==0 ? 1000.0f : mass;
        body.inverseMass=1.0f/body.mass;
        body.half=half; body.shape=shape; body.bodyResponse=response;
        result.radius=std::sqrt(Dot(half,half));
        float const x=half.x*half.x*4.0f,y=half.y*half.y*4.0f,z=half.z*half.z*4.0f;
        if (shape==2) {
            constexpr float kShapeTwoInertiaScale=.0125f,kShapeTwoYawScale=.05f;
            float const scale=body.mass*kShapeTwoInertiaScale;
            body.inertia={(y*8.0f+z*4.0f)*scale,(x+z)*(body.mass*kShapeTwoYawScale),
                          (y*8.0f+x*4.0f)*scale};
        } else {
            constexpr double kBoxInertiaFactor=.0833333;
            float const scale=ClassicPhysics::MultiplyOriginalConstant(body.mass,kBoxInertiaFactor);
            body.inertia={(y+z)*scale,(x+z)*scale,(x+y)*scale};
        }
        return result;
    }

    BodyContactKind FindBodyPairContact(RoadBodyState const &first,RoadBodyState const &second,
                                       BodyPairProjection const &projection,BodyPairContact &contact) {
        // Face centers first, followed by the original edge/corner order. The
        // first accepted sample determines which refinement path the solver uses.
        constexpr std::array<Vector3,26> kSamples{{
            {1,0,0},{0,1,0},{0,0,1},{-1,0,0},{0,-1,0},{0,0,-1},
            {-1,0,1},{1,0,1},{1,0,-1},{-1,0,-1},{0,1,1},{0,1,-1},{1,1,0},{-1,1,0},
            {1,1,1},{1,1,-1},{-1,1,1},{-1,1,-1},{0,-1,1},{0,-1,-1},{1,-1,0},{-1,-1,0},
            {1,-1,1},{1,-1,-1},{-1,-1,1},{-1,-1,-1}}};
        for (unsigned pass=0;pass<2;++pass) {
            auto const &source=pass==0 ? second : first;
            auto const &target=pass==0 ? first : second;
            auto const &m=pass==0 ? projection.secondExtentInFirst : projection.firstExtentInSecond;
            auto const &offset=pass==0 ? projection.secondCenterInFirst : projection.secondCenterInSecond;
            for (unsigned index=0;index<kSamples.size();++index) {
                auto const &v=kSamples[index];
                Vector3 local{(v.x*m[0]+v.y*m[1])+v.z*m[2],
                              (v.x*m[3]+v.y*m[4])+v.z*m[5],
                              (v.x*m[6]+v.y*m[7])+v.z*m[8]};
                if (pass==0) { local.x+=offset.x; local.y+=offset.y; local.z+=offset.z; }
                else local=Subtract(local,offset);
                contact.localPoint=local;
                if (local.z>target.half.z || local.z<-target.half.z || local.x>target.half.x ||
                    local.x<-target.half.x || local.y>target.half.y || local.y<-target.half.y) continue;
                auto const &basis=source.basis;
                if (index<6) {
                    contact.normal=Transform(v,basis);
                    if (pass!=0) contact.normal=Scale(contact.normal,-1.0f);
                }
                // The executable adds the origin after the X contribution, before
                // Y and Z. Keep that order: regrouping changes contact rounding.
                contact.point={((basis[0]*source.half.x*v.x+source.position.x)+basis[3]*source.half.y*v.y)+basis[6]*source.half.z*v.z,
                               ((basis[1]*source.half.x*v.x+source.position.y)+basis[4]*source.half.y*v.y)+basis[7]*source.half.z*v.z,
                               ((basis[2]*source.half.x*v.x+source.position.z)+basis[5]*source.half.y*v.y)+basis[8]*source.half.z*v.z};
                if (pass==0) return index<6 ? BodyContactKind::SecondFace : BodyContactKind::SecondEdgeOrCorner;
                return index<6 ? BodyContactKind::FirstFace : BodyContactKind::FirstEdgeOrCorner;
            }
        }
        return BodyContactKind::None;
    }

    void RefineBodyPairNormal(RoadBodyState const &first,RoadBodyState const &second,
                             bool firstInsideSecond,BodyPairContact &contact) {
        constexpr float kVelocityNormalThreshold=15.0f;
        auto const &target=firstInsideSecond ? second : first;
        auto const &source=firstInsideSecond ? first : second;
        auto const delta=Subtract(source.velocity,target.velocity);
        float const maximum=std::max(std::max(std::abs(delta.x),std::abs(delta.y)),std::abs(delta.z));
        std::array<float,3> const local{contact.localPoint.x,contact.localPoint.y,contact.localPoint.z};
        std::array<Vector3,3> axes;
        for (unsigned i=0;i<3;++i) {
            axes[i]={target.basis[3*i],target.basis[3*i+1],target.basis[3*i+2]};
            if (firstInsideSecond ? local[i]>0 : local[i]<0) axes[i]=Scale(axes[i],-1.0f);
        }
        unsigned axis;
        if (maximum>kVelocityNormalThreshold) {
            // Relative speed selects this branch, but the original projects the
            // source body's world velocity (not the relative velocity).
            float const x=std::abs(Dot(axes[0],source.velocity));
            float const y=std::abs(Dot(axes[1],source.velocity));
            float const z=std::abs(Dot(axes[2],source.velocity));
            axis=x>y && x>z ? 0 : (y>z ? 1 : 2);
        } else {
            float const x=target.half.x-std::abs(local[0]);
            float const y=target.half.y-std::abs(local[1]);
            float const z=target.half.z-std::abs(local[2]);
            axis=x<y && x<z ? 0 : (y<z ? 1 : 2);
        }
        contact.normal=axes[axis];
    }

    bool SeparateBodyOverlap(CollisionBody &first,CollisionBody &second,BodyPairContact &contact) {
        constexpr unsigned kSeparationStepsPerBatch=4;
        auto const &a=first.body;
        auto const &b=second.body;
        auto axis=[](Matrix3 const &basis,unsigned index) {
            return Vector3{basis[index*3],basis[index*3+1],basis[index*3+2]};
        };
        BodyPairProjection projection;
        std::array<float,3> const halfA{a.half.x,a.half.y,a.half.z},halfB{b.half.x,b.half.y,b.half.z};
        for (unsigned row=0;row<3;++row) {
            for (unsigned column=0;column<3;++column) {
                float const alignment=Dot(axis(a.basis,row),axis(b.basis,column));
                projection.secondExtentInFirst[3*row+column]=alignment*halfB[column];
                projection.firstExtentInSecond[3*column+row]=alignment*halfA[row];
            }
        }
        bool hit=false;
        for (unsigned step=0;step<kSeparationStepsPerBatch;++step) {
            auto const delta=Subtract(b.position,a.position);
            auto project=[&](Matrix3 const &basis) {
                return Vector3{Dot(axis(basis,0),delta),Dot(axis(basis,1),delta),Dot(axis(basis,2),delta)};
            };
            projection.secondCenterInFirst=project(a.basis);
            projection.secondCenterInSecond=project(b.basis);
            auto const kind=FindBodyPairContact(a,b,projection,contact);
            if (kind==BodyContactKind::None) break;
            if (kind==BodyContactKind::SecondEdgeOrCorner || kind==BodyContactKind::FirstEdgeOrCorner)
                RefineBodyPairNormal(a,b,kind==BodyContactKind::FirstEdgeOrCorner,contact);
            // Separation follows the line between centers, not the refined normal.
            SeparateBodyPair(first,second,delta);
            hit=true;
        }
        return hit;
    }

    bool ResolveBodyPair(CollisionBody &first,CollisionBody &second,BodyPairContact &contact) {
        constexpr unsigned kMaximumOverlapBatches=33;
        bool hit=false;
        for (unsigned batch=0;batch<kMaximumOverlapBatches;++batch) {
            if (!SeparateBodyOverlap(first,second,contact)) break;
            hit=true;
        }
        if (hit) ResolveBodyPairImpulse(first,second,contact.point);
        return hit;
    }

    void SeparateBodyPair(CollisionBody &first,CollisionBody &second,Vector3 separation) {
        constexpr float kSeparationStep=.25f;
        float const length=std::sqrt((separation.x*separation.x+separation.y*separation.y)+separation.z*separation.z);
        if (length!=0) separation=Scale(separation,1.0f/length);
        auto &a=first.body; auto &b=second.body;
        float const total=a.mass+b.mass;
        auto const firstStep=Scale(separation,-((b.mass/total)*kSeparationStep));
        auto const secondStep=Scale(separation,(a.mass/total)*kSeparationStep);
        bool const fixedA=first.disabled && !second.disabled;
        bool const fixedB=second.disabled && !first.disabled;
        auto add=[](Vector3 &v,Vector3 const &delta) { v.x+=delta.x; v.y+=delta.y; v.z+=delta.z; };
        if (!fixedA) {
            add(a.position,firstStep);
            if (fixedB) { a.position=Subtract(a.position,secondStep); return; }
        } else b.position=Subtract(b.position,firstStep);
        add(b.position,secondStep);
    }

    void ResolveBodyPairImpulse(CollisionBody &first,CollisionBody &second,Vector3 const &contact) {
        constexpr float kGroundedVelocityAdjustment=-.30656251311302185f;
        constexpr std::uint32_t kBodyCollisionFlags=0x50005;
        auto &a=first.body; auto &b=second.body;
        bool const fixedA=first.disabled && !second.disabled;
        bool const fixedB=second.disabled && !first.disabled;
        if (!first.airborne) a.velocity.y+=kGroundedVelocityAdjustment;
        if (!second.airborne) b.velocity.y+=kGroundedVelocityAdjustment;
        auto const leverA=Subtract(contact,a.position),leverB=Subtract(contact,b.position);
        auto const velocityA=ContactVelocity(a,leverA),velocityB=ContactVelocity(b,leverB);
        float const inverseTotalMass=1.0f/(a.mass+b.mass);
        auto const impulseA=Scale(Subtract(velocityB,velocityA),b.mass);
        auto const impulseB=Scale(Subtract(velocityA,velocityB),a.mass);
        auto const separation=Subtract(b.position,a.position);
        float const before=Energy(first)+Energy(second);
        float shareA=0,shareB=0;
        auto apply=[&](CollisionBody &target,CollisionBody const &other,Vector3 const &impulse,Vector3 const &lever,float share) {
            auto &body=target.body;
            target.event.impact=ApplyCollisionImpulse(body.velocity,body.angularVelocity,body.basis,impulse,lever,
                body.mass,body.inverseMass,body.inertia,share,b.bodyResponse*a.bodyResponse);
            if (target.event.impact!=0) {
                target.event.otherObject=other.id; target.event.flags=kBodyCollisionFlags; target.event.point=contact;
                target.event.impulse=Scale(Scale(impulse,inverseTotalMass),body.mass);
            }
        };
        if (Dot(separation,impulseA)<0 && !fixedA) {
            shareA=fixedB ? 1.0f : inverseTotalMass*a.mass;
            apply(first,second,impulseA,leverA,shareA);
        }
        if (Dot(separation,impulseB)>0 && !fixedB) {
            shareB=fixedA ? 1.0f : inverseTotalMass*b.mass;
            apply(second,first,impulseB,leverB,shareB);
        }
        float const after=Energy(first)+Energy(second);
        if (before<after) {
            float const excess=1.0f-before/after;
            auto damp=[&](RoadBodyState &body,float share) {
                float const factor=std::sqrt(1.0f-excess*share);
                body.velocity=Scale(body.velocity,factor); body.angularVelocity=Scale(body.angularVelocity,factor);
            };
            damp(a,shareA); damp(b,shareB);
        }
    }
    void BodyCollisionPass::Submit(CollisionBody &current,BodyCollisionFilter const &filter,BodyPairContact &contact) {
        auto const previousCount=m_bodies.size();
        m_bodies.push_back(&current);
        for (std::size_t index=0;index<previousCount;++index) {
            auto &previous=*m_bodies[index];
            if (current.vehicle && filter.multiplayer && filter.suppressLocalVehiclePairs &&
                current.playerIndex==filter.localPlayerIndex && previous.vehicle) continue;
            float const radius=current.radius+previous.radius;
            // Test against the updated poses after every earlier collision.
            auto const delta=Subtract(current.body.position,previous.body.position);
            if (std::abs(delta.z)<radius && std::abs(delta.x)<radius && std::abs(delta.y)<radius)
                (void)ResolveBodyPair(current,previous,contact);
        }
    }

    void ResolveTrackObjects(CollisionBody &body,std::span<TrackCollisionObject const> objects,BodyPairContact &contact) {
        constexpr float kSceneryResponse=.87f;
        for (auto const &object:objects) {
            if (!object.active || !object.collidable) continue;
            Vector3 const center{object.position.x+object.basis[3]*object.half.y,
                                 object.position.y+object.basis[4]*object.half.y,
                                 object.position.z+object.basis[5]*object.half.y};
            auto const delta=Subtract(body.body.position,center);
            float const radius=std::sqrt(Dot(object.half,object.half))+body.radius;
            if (std::sqrt(Dot(delta,delta))>=radius) continue;
            auto scenery=PrepareCollisionBody(body.body.mass,object.half,0,kSceneryResponse);
            scenery.disabled=true;
            scenery.body.position=center; scenery.body.basis=object.basis; scenery.body.velocity=object.velocity;
            (void)ResolveBodyPair(body,scenery,contact);
            // The temporary body's address must not survive in the event record,
            // even when the broad-phase candidate produced no narrow-phase hit.
            body.event.otherObject=0;
        }
    }

    bool TouchesRoadsideObject(RoadBodyState const &body,Vector3 const &position,float radius) {
        Vector3 const delta{position.x-body.position.x,0,position.z-body.position.z};
        Vector3 const right{body.basis[0],body.basis[1],body.basis[2]};
        Vector3 const forward{body.basis[6],body.basis[7],body.basis[8]};
        return std::abs(Dot(delta,right))<=body.half.x+radius &&
               std::abs(Dot(delta,forward))<=body.half.z+radius;
    }

    void ResolveRoadsideObject(CollisionBody &body,Vector3 const &position,float radius,RoadsideResponse response) {
        constexpr std::uint32_t kSolidObjectFlags=0x6000a, kTriggerObjectFlags=0x6000b;
        auto &b=body.body;
        if (response==RoadsideResponse::None) return;
        if (response==RoadsideResponse::Solid) {
            Vector3 normal{b.position.x-position.x,0,b.position.z-position.z};
            float const length=std::sqrt(Dot(normal,normal));
            if (length!=0) normal=Scale(normal,1.0f/length);
            Vector3 const point{position.x+normal.x*radius,position.y+normal.y*radius,position.z+normal.z*radius};
            auto const result=ResolveBodyPlane(b.position,b.velocity,b.angularVelocity,b.basis,b.half,b.shape,
                body.airborne,b.normalInBody.y,point,normal,b.mass,b.inverseMass,b.inertia,b.bodyResponse,1.0f,0);
            if (result.approaching) body.event.impact=result.impact;
            if (result.impact!=0) {
                body.event.otherObject=0;
                body.event.impulse=result.impulse;
            }
            if (body.event.impact!=0) {
                body.event.flags=kSolidObjectFlags;
                body.event.point={position.x,b.position.y,position.z};
            }
        } else if (response==RoadsideResponse::Broken || b.planarSpeed>2.0f) {
            constexpr float kBrokenImpactSpeedScale=.14913241565227509f;
            body.event.impact=response==RoadsideResponse::Broken ? b.planarSpeed*kBrokenImpactSpeedScale+5.0f : 15.0f;
            body.event.impulse={}; body.event.otherObject=0;
            body.event.flags=response==RoadsideResponse::Broken ? kSolidObjectFlags : kTriggerObjectFlags;
            body.event.point={position.x,b.position.y,position.z};
        }
    }

    void ResolveRoadsideObjects(CollisionBody &body,std::span<RoadsideObject const> objects,
                                RoadsideResponseResolver const &resolveResponse) {
        constexpr float kTrackCoordinateScale=1.0f/65536.0f;
        for (auto const &object:objects) {
            unsigned const type=object.flags&3;
            if (type==0) continue;
            auto radiusUnits=object.radius;
            if (type==1) radiusUnits>>=1;
            if (type==2) radiusUnits=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(int(radiusUnits)*2));
            float const radius=float(int(radiusUnits)*256)*kTrackCoordinateScale;
            Vector3 const position{float(object.position[0])*kTrackCoordinateScale,
                                   float(object.position[1])*kTrackCoordinateScale,
                                   float(object.position[2])*kTrackCoordinateScale};
            float const x=position.x-body.body.position.x,z=position.z-body.body.position.z;
            if (std::sqrt(x*x+z*z)>=radius+body.radius || body.body.clearance>=radius*2.0f ||
                !TouchesRoadsideObject(body.body,position,radius)) continue;
            ResolveRoadsideObject(body,position,radius,resolveResponse(body,object));
        }
    }

    RoadsideInteraction SelectRoadsideResponse(Vector3 const &velocity,unsigned objectFlags,bool aiVehicle,bool &broken) {
        unsigned const type=objectFlags&3;
        if (type==3) return {RoadsideResponse::Trigger,0};
        if (type!=2) return {RoadsideResponse::Solid,0};
        if (broken) return {};
        constexpr float kPlayerBreakSpeed=11.0f, kFastBreakSpeed=25.0f;
        // Original FISTP uses nearest-even rounding before either comparison.
        float const speed=std::nearbyint(std::abs(velocity.z)+std::abs(velocity.x));
        if (speed<(aiVehicle ? 0.0f : kPlayerBreakSpeed)) return {RoadsideResponse::Solid,0};
        broken=true;
        return {RoadsideResponse::Broken,speed<kFastBreakSpeed ? 2u : 3u};
    }

    bool ResolveWalls(CollisionBody &body,RoadScene const &scene,RoadContact const &contact) {
        // The original dispatcher cannot reach this callback after a failed
        // road query: its surface flags become 1, clearing the wall bit (0x80).
        if (contact.polygon<0) return false;
        auto &b=body.body;
        auto const &polygon=scene.blocks.at(contact.block).polygons.at(contact.polygon);
        constexpr float kPredictionSeconds=1.0f/32.0f;
        Vector3 const predictedPosition{b.velocity.x*kPredictionSeconds+b.position.x,
                                        b.velocity.y*kPredictionSeconds+b.position.y,
                                        b.velocity.z*kPredictionSeconds+b.position.z};
        auto predictedBasis=b.basis;
        RotateBasis(predictedBasis,Scale(b.angularVelocity,kPredictionSeconds));
        bool const fullHull=body.airborne || std::abs(b.normalInBody.y)<=.5f;
        auto const hull=CollisionHull(b.half,b.shape,fullHull);
        unsigned const count=fullHull ? 14 : 8;
        auto world=[](Vector3 const &local,Matrix3 const &basis,Vector3 const &position) {
            auto result=Transform(local,basis);
            result.x+=position.x; result.y+=position.y; result.z+=position.z;
            return result;
        };
        for (unsigned i=0;i<count;++i) {
            auto const predictedPoint=world(hull[i],predictedBasis,predictedPosition);
            auto const currentPoint=world(hull[i],b.basis,b.position);
            auto query=contact;
            (void)QueryRoad(scene,predictedPoint,query);
            auto const *predicted=query.polygon<0 ? nullptr : &scene.blocks.at(query.block).polygons.at(query.polygon);
            if (!RequiresWallContact(b.position.y,body.airborne,predicted,query.outsideSide,
                                     BlocksConnected(scene,contact.block,query.block))) continue;
            unsigned const crossed=WallBoundaryMask(predictedPoint,polygon,
                contact.block==query.block && contact.polygon==query.polygon,contact.outsideSide,query.outsideSide);
            if (!crossed) continue;
            unsigned mask=0,edges=0;
            Vector3 normal{};
            for (unsigned edge=0;edge<4;++edge) {
                if (!(crossed&(1u<<edge)) || !polygon.wallEdges[edge]) continue;
                auto const direction=WallEdgeNormal(polygon,1u<<edge);
                normal.x+=direction.x; normal.y+=direction.y; normal.z+=direction.z;
                mask|=1u<<edge; ++edges;
            }
            if (!edges) { normal={b.position.x-predictedPoint.x,0,b.position.z-predictedPoint.z}; mask=crossed; }
            else {
                if (edges!=1) { normal.x/=float(edges); normal.z/=float(edges); }
                normal.y=0;
            }
            float const length=std::sqrt(Dot(normal,normal));
            if (length==0) return false;
            normal=Scale(normal,1.0f/length);
            unsigned const vertex=(mask&1) ? ((mask&2) ? 1 : 0) :
                                  (mask&4) ? ((mask&2) ? 2 : 3) : ((mask&2) ? 1 : 0);
            auto point=polygon.vertices[vertex]; point.y=currentPoint.y;
            auto const motion=Subtract(predictedPoint,currentPoint);
            float const distance=std::sqrt(Dot(motion,motion));
            auto const result=ResolveBodyPlane(b.position,b.velocity,b.angularVelocity,b.basis,b.half,b.shape,
                body.airborne,b.normalInBody.y,point,normal,b.mass,b.inverseMass,b.inertia,b.bodyResponse,1.0f,distance);
            if (!result.approaching) continue;
            body.event.impact=result.impact;
            if (result.impact!=0) { body.event.impulse=result.impulse; body.event.point=result.contact; body.event.otherObject=0; }
            auto const &row=scene.rows.at(contact.row);
            float const side=Dot(Subtract(b.position,row.position),{row.basis[0],row.basis[1],row.basis[2]});
            unsigned type=side<0 ? row.leftType : row.rightType;
            if (type==0 || type>7) type=4;
            body.event.flags=0x40000|type;
            return true;
        }
        return false;
    }

    bool RecoverOffRoad(CollisionBody &body,RoadScene const &scene,RoadContact const &contact,
                        Vector3 const &lastRoadPosition,bool recoveryDisabled) {
        if (recoveryDisabled) return false;
        auto query=contact;
        (void)QueryRoad(scene,body.body.position,query);
        unsigned const surface=query.polygon<0 ? 1 : scene.blocks.at(query.block).polygons.at(query.polygon).flags&31;
        if (query.polygon>=0 && surface!=0 && surface!=14 && !query.outsideSide) return false;
        auto &b=body.body;
        if (body.event.impact==0) {
            constexpr float kRecoveryImpactScale=.5f;
            body.event.impact=std::sqrt(Dot(b.velocity,b.velocity))*kRecoveryImpactScale;
            body.event.flags=0x30001; body.event.otherObject=0; body.event.point=b.position;
            body.event.impulse={(-b.velocity.x*kRecoveryImpactScale)*b.mass,
                                (-b.velocity.y*kRecoveryImpactScale)*b.mass,
                                (-b.velocity.z*kRecoveryImpactScale)*b.mass};
        }
        b.position=lastRoadPosition;
        b.velocity.x=0; b.velocity.z=0;
        return true;
    }

    CollisionStepResult StepCollisions(CollisionBody &body,CollisionStepState &state,
        RoadPreparationState const &road,CollisionScene const &scene,BodyCollisionPass &pairs,
        BodyPairContact &pairContact,BodyCollisionFilter const &filter,RoadsideResponseResolver const &resolveResponse) {
        if (state.cooldown>0) --state.cooldown;
        if (!state.active) return {};
        bool allowPairs=state.cooldown==0;
        if (body.vehicle && filter.multiplayer) {
            if (state.networkState==1 || state.networkState==4) allowPairs=false;
            if (filter.suppressLocalVehiclePairs && body.playerIndex!=filter.localPlayerIndex) allowPairs=false;
        }
        if (allowPairs) pairs.Submit(body,filter,pairContact);
        ResolveTrackObjects(body,scene.globalObjects,pairContact);
        constexpr unsigned kRoadsideObjects=0x40, kWallContacts=0x80;
        if ((road.surfaceFlags&kRoadsideObjects) && allowPairs)
            ResolveRoadsideObjects(body,scene.roadsideObjects,resolveResponse);
        CollisionStepResult result;
        if (road.surfaceFlags&kWallContacts) result.wallImpact=ResolveWalls(body,scene.road,road.contact);
        result.recovered=RecoverOffRoad(body,scene.road,road.contact,road.lastRoadPosition,state.recoveryDisabled);
        return result;
    }

}
