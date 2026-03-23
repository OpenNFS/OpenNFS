#include "NFS4RoadResponse.h"
#include <cmath>
#include <algorithm>

namespace OpenNFS::NFS4 {
    void RefreshRoadFrame(RoadPreparationState &state, RoadScene const &scene) {
        state.frame=ContactFrame(scene,state.contact);
        auto const &a=scene.rows.at(state.contact.row).position;
        auto const &b=scene.rows.at((state.contact.row+1)%scene.rows.size()).position;
        float const turns=static_cast<float>(std::atan2(static_cast<double>(b.x-a.x),static_cast<double>(b.z-a.z))*.159154958);
        state.heading=static_cast<int>(std::nearbyint(turns*1024.0f));
    }

    void PrepareRoad(RoadPreparationState &state, RoadScene const &scene, Vector3 const &position,
                     bool active, bool weatherEnabled, int trackWeather) {
        if (!active) return;
        auto flags=[&] {
            return state.contact.polygon<0 ? 1u : unsigned(scene.blocks.at(state.contact.block).polygons.at(state.contact.polygon).flags);
        };
        state.weather=0;
        if (weatherEnabled) {
            auto const &row=scene.rows.at(state.contact.row);
            if (!HasCeiling(position,row,row.leftType,row.rightType,(flags()&0x20u)!=0)) state.weather=trackWeather;
        }
        bool const found=QueryRoad(scene,position,state.contact);
        unsigned const surface=flags()&31u;
        if (found && state.contact.polygon>=0 && surface!=0 && surface!=14 && state.contact.outsideSide==0)
            state.lastRoadPosition=position;
        if (state.contact.polygonChanged) RefreshRoadFrame(state,scene);
        state.surfaceFlags=flags(); state.surface=state.surfaceFlags&31u;
    }
    void StepRoad(RoadBodyState &body, RoadStepState &state, RoadStepParameters const &parameters,
        RoadScene const &scene, RoadContact const &contact, RoadFrame const &road, OriginalRandom &random) {
        if (!parameters.active || !parameters.raceStarted) return;
        constexpr float kGravityPerRoadStep = -.30656251311302185f;
        constexpr float kReducedGravityPerRoadStep = -.06131250038743019f;
        constexpr double kMinimumSupportedRoadNormal = .6;
        constexpr float kContactClearance = .6f;
        auto aerodynamics = parameters.aerodynamics;
        aerodynamics.airborne = state.landing.airborneTicks != 0;
        aerodynamics.alignment = body.normalInBody.y;
        aerodynamics.planarSpeed = body.planarSpeed;
        ApplyAerodynamics(body.velocity,body.basis,aerodynamics);
        state.roadHeight = RoadHeight(body.position,road.basis,road.point);
        Vector3 const normal{road.basis[3],road.basis[4],road.basis[5]};
        auto recordImpact = [&](ContactResult const &result) {
            if (result.approaching) {
                state.landing.collision.impact = result.impact;
                state.landing.collision.impulse = result.impulse;
                if (result.impact != 0) {
                    state.landing.collision.point = result.contact;
                    state.landing.collision.flags = parameters.landing.surface | 0x30000;
                    state.landing.collision.otherObject = 0;
                }
            }
        };
        if (!parameters.skipSceneResponse && !parameters.ceilingBlocked) {
            auto const &row = scene.rows.at(contact.row);
            bool const polygonCeiling = contact.polygon >= 0 &&
                (scene.blocks.at(contact.block).polygons.at(contact.polygon).flags & 0x20) != 0;
            if (HasCeiling(body.position,row,row.leftType,row.rightType,polygonCeiling))
                recordImpact(ResolveCeilingContact(body,state.landing.airborneTicks!=0,state.roadHeight,
                    row.ceilingHeight,road.point,normal));
        }
        body.clearance = RoadClearance(body,scene,contact,road.point,normal);
        if (state.landing.airborneTicks == 0 &&
            (!IsBodySupported(body,scene,contact,parameters.landing.supportAssist) || normal.y < kMinimumSupportedRoadNormal))
            ++state.landing.airborneTicks;
        body.planarSpeed = ClassicPhysics::OriginalPlanarMagnitude(body.velocity.x,body.velocity.z);
        if (state.landing.airborneTicks != 0) {
            body.velocity.y += parameters.reducedGravity ? kReducedGravityPerRoadStep : kGravityPerRoadStep;
        } else if (!parameters.gravityDisabled) {
            auto const &frame = state.handlingFrame;
            float const sideGravity = frame[1]*kGravityPerRoadStep;
            float const normalGravity = frame[4]*kGravityPerRoadStep;
            float const forwardGravity = frame[7]*kGravityPerRoadStep;
            Vector3 const forward{frame[6]*forwardGravity,frame[7]*forwardGravity,frame[8]*forwardGravity};
            body.velocity.x += frame[3]*normalGravity;
            body.velocity.y += frame[4]*normalGravity;
            body.velocity.z += frame[5]*normalGravity;
            if (normal.y < parameters.steepNormalThreshold) {
                body.velocity.x += frame[0]*sideGravity + forward.x;
                body.velocity.y += frame[1]*sideGravity + forward.y;
                body.velocity.z += frame[2]*sideGravity + forward.z;
            } else if (body.normalInBody.y > .9f) {
                body.velocity.x += forward.x; body.velocity.y += forward.y; body.velocity.z += forward.z;
            }
        }
        state.leftRoad = false;
        if (body.clearance < kContactClearance) {
            if (state.landing.airborneTicks == 0) {
                recordImpact(ResolveGroundContact(body,scene,contact,road.basis,parameters.steepNormalThreshold,
                    parameters.landing.contactSpeedThreshold));
            } else {
                if (parameters.playerVehicle && !parameters.preserveAirborneHandling) {
                    // 0x004ff350: the apparent RPM branch is unreachable in the
                    // reference executable (two consecutive equal gear checks).
                    auto const &frame = state.handlingFrame;
                    state.lateralVelocity = Dot(body.velocity,{frame[0],frame[1],frame[2]});
                    state.forwardVelocity = Dot(body.velocity,{frame[6],frame[7],frame[8]});
                    state.wheelspin = false; state.slip = 0;
                    state.landing.frontYawResponse = 0; state.landing.rearYawResponse = 0;
                }
                if (ResolveLanding(body,state.landing,parameters.landing,scene,contact,road.basis))
                    TriggerSettledOscillation(body.normalInBody.y,state.landing.airborneTicks,state.oscillation,random);
            }
        } else {
            state.leftRoad = state.landing.airborneTicks == 0;
            ++state.landing.airborneTicks;
            LimitAirborneRotation(body.angularVelocity);
        }
        if (!parameters.skipSceneResponse) {
            state.handlingFrame = HandlingFrame(body.basis,normal,body.normalInBody.y,parameters.playerVehicle);
            state.wheelContacts = WheelContactPoints(body,state.handlingFrame,normal,state.roadHeight);
            auto const &row = scene.rows.at(contact.row);
            Vector3 const relative{body.position.x-row.position.x,body.position.y-row.position.y,body.position.z-row.position.z};
            // Original 0x004f647e/0x004f649c/0x004f64ba loads right.x three
            // times. Preserve this behavior rather than silently correcting it.
            state.roadOffset = Dot(relative,{row.basis[0],row.basis[0],row.basis[0]});
        }
    }
    float RoadClearance(RoadBodyState const &body, RoadScene const &scene,
        RoadContact const &contact, Vector3 const &planePoint, Vector3 const &normal) {
        if (body.shape != 2)
            return BoxPlaneClearance(body.position,body.basis,body.half,planePoint,normal);
        if (contact.polygon < 0 || contact.outsideSide != 0) return 0;
        auto const hull = CollisionHull(body.half,body.shape,true);
        auto const &point = scene.blocks.at(contact.block).polygons.at(contact.polygon).vertices[0];
        float clearance = 0;
        for (unsigned i = 0; i < 5; ++i) {
            auto corner = Transform(hull[i],body.basis);
            corner.x += body.position.x; corner.y += body.position.y; corner.z += body.position.z;
            float const distance = Dot({corner.x-point.x,corner.y-point.y,corner.z-point.z},contact.normal);
            if (i == 0 || distance < clearance) clearance = distance;
        }
        return clearance;
    }
    bool HasCeiling(Vector3 const &position, RoadRow const &row,
        unsigned leftType, unsigned rightType, bool polygonCeiling) {
        if (polygonCeiling) return true;
        Vector3 const relative{position.x-row.position.x,position.y-row.position.y,position.z-row.position.z};
        float const side = Dot({row.basis[0],row.basis[1],row.basis[2]},relative);
        return (side <= 0 ? leftType : rightType) == 2;
    }
    ContactResult ResolveCeilingContact(RoadBodyState &body, bool airborne, float roadHeight,
        float ceilingHeight, Vector3 const &planePoint, Vector3 const &roadNormal) {
        if (roadHeight + ceilingHeight >= body.position.y) return {};
        Vector3 const point{planePoint.x,planePoint.y+ceilingHeight,planePoint.z};
        Vector3 const normal{-roadNormal.x,-roadNormal.y,-roadNormal.z};
        auto const result = ResolveBodyPlane(body.position,body.velocity,body.angularVelocity,body.basis,body.half,
            body.shape,airborne,body.normalInBody.y,point,normal,body.mass,body.inverseMass,body.inertia,
            body.bodyResponse,1.0f,0);
        LimitAirborneRotation(body.angularVelocity);
        return result;
    }
    Matrix3 HandlingFrame(Matrix3 const &bodyBasis, Vector3 const &roadNormal,
                          float alignment, bool playerVehicle) {
        constexpr float kUseBodyAlignment = .9f;
        constexpr float kUseForwardAlignment = .5f;
        Matrix3 frame = bodyBasis;
        frame[3] = roadNormal.x; frame[4] = roadNormal.y; frame[5] = roadNormal.z;
        if (alignment > kUseBodyAlignment && !playerVehicle) return frame;
        auto cross = [](Vector3 const &a, Vector3 const &b) {
            return Vector3{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
        };
        auto normalize = [](Vector3 v) {
            float const length = std::sqrt(Dot(v,v));
            if (length != 0) {
                float const inverse = 1.0f/length;
                v = {v.x*inverse,v.y*inverse,v.z*inverse};
            }
            return v;
        };
        Vector3 right{bodyBasis[0],bodyBasis[1],bodyBasis[2]};
        Vector3 forward{bodyBasis[6],bodyBasis[7],bodyBasis[8]};
        if (alignment < kUseForwardAlignment && std::abs(Dot(right,roadNormal)) > kUseForwardAlignment) {
            right = normalize(cross(roadNormal,forward));
            forward = normalize(cross(right,roadNormal));
        } else {
            forward = normalize(cross(right,roadNormal));
            right = normalize(cross(roadNormal,forward));
        }
        frame[0] = right.x; frame[1] = right.y; frame[2] = right.z;
        frame[6] = forward.x; frame[7] = forward.y; frame[8] = forward.z;
        return frame;
    }
    std::array<Vector3, 4> WheelContactPoints(RoadBodyState const &body,
        Matrix3 const &handlingFrame, Vector3 const &roadNormal, float roadHeight) {
        constexpr float kMinimumWheelAlignment = 0.8000000715255737f; // original 0x3f4cccce comparison
        Vector3 const forward{handlingFrame[6] * body.half.z, handlingFrame[7] * body.half.z,
                              handlingFrame[8] * body.half.z};
        Vector3 const right{handlingFrame[0] * body.half.x, handlingFrame[1] * body.half.x,
                            handlingFrame[2] * body.half.x};
        Vector3 center{body.position.x, roadHeight, body.position.z};
        if (body.normalInBody.y >= kMinimumWheelAlignment) {
            float const offset = -body.half.y - body.clearance;
            center = {body.position.x + roadNormal.x * offset,
                      body.position.y + roadNormal.y * offset,
                      body.position.z + roadNormal.z * offset};
        }
        Vector3 const front{center.x + forward.x, center.y + forward.y, center.z + forward.z};
        Vector3 const rear{center.x - forward.x, center.y - forward.y, center.z - forward.z};
        return {{{front.x - right.x, front.y - right.y, front.z - right.z},
                 {front.x + right.x, front.y + right.y, front.z + right.z},
                 {rear.x - right.x, rear.y - right.y, rear.z - right.z},
                 {rear.x + right.x, rear.y + right.y, rear.z + right.z}}};
    }
    void TriggerSettledOscillation(float alignment, std::uint16_t airborneTicks,
                                  BodyOscillationState &oscillation, OriginalRandom &random) {
        constexpr double kOverturnedAlignment = -.9;
        constexpr float kAmplitudeTurns = 1.0f / 240;
        constexpr unsigned kMinimumTicks = 24;
        constexpr unsigned kTickVariation = 12;
        if (alignment > kOverturnedAlignment || airborneTicks != 0) return;
        oscillation.pitchAmplitude = kAmplitudeTurns;
        oscillation.pitchTicks = static_cast<int>(random.Next() % kTickVariation + kMinimumTicks);
        if (random.Next() % 256 > 128) oscillation.pitchAmplitude = -oscillation.pitchAmplitude;
        oscillation.rollAmplitude = kAmplitudeTurns;
        oscillation.rollTicks = static_cast<int>(random.Next() % kTickVariation + kMinimumTicks);
        if (random.Next() % 256 > 128) oscillation.rollAmplitude = -oscillation.rollAmplitude;
    }
    bool ResolveLanding(RoadBodyState &body, LandingState &state,
        LandingParameters const &parameters, RoadScene const &scene,
        RoadContact const &contact, Matrix3 const &roadFrame) {
        constexpr double kUprightLandingAlignment = 0.9722222222222222;
        constexpr float kMaximumRestitutionAdjustment = .2f;
        constexpr float kBaseRestitution = .5f;
        constexpr float kSettlingAngularSpeed = .5f;
        constexpr float kLandingImpactScale = 4;
        constexpr std::uint32_t kLandingCollisionFlag = 0x10000;
        Vector3 const normal{roadFrame[3], roadFrame[4], roadFrame[5]};
        float const incomingSpeed = Dot(body.velocity, normal);
        if (incomingSpeed < 0) {
            auto const contactResult = ResolveAirborneContacts(body, scene, contact, &state.collision, parameters.surface);
            if (contactResult.approaching) {
                body.clearance = 0;
                if (parameters.vehicle && body.normalInBody.y > kUprightLandingAlignment) {
                    if (parameters.hasPerformance) {
                        float stiffness;
                        if (parameters.applySuspensionTuning)
                            stiffness = ClassicPhysics::MultiplyOriginalConstant(parameters.suspensionTuning, .1) * parameters.suspensionStiffness;
                        else
                            stiffness = ClassicPhysics::MultiplyOriginalConstant(parameters.suspensionStiffness, .1);
                        auto const &damage = parameters.suspensionDamage;
                        float const averageDamage = ((damage[0] + damage[1]) + damage[2] + damage[3]) * .25f;
                        float const adjustment = ClassicPhysics::MultiplyOriginalConstant(averageDamage, .2) + stiffness;
                        float const restitution = std::clamp(adjustment, 0.0f, kMaximumRestitutionAdjustment) + kBaseRestitution;
                        auto local = RoadNormalInBody(roadFrame, body.velocity);
                        local.y *= restitution;
                        body.velocity = Transform(local, roadFrame);
                        body.angularVelocity.x *= restitution;
                        body.angularVelocity.y *= restitution;
                        body.angularVelocity.z *= restitution;
                    }
                    state.collision.impact = std::abs(incomingSpeed) * kLandingImpactScale;
                    state.collision.flags = parameters.surface | kLandingCollisionFlag;
                    state.collision.otherObject = 0;
                    float const rearOffset = body.half.z * .75f;
                    float const lowerOffset = body.half.y * .75f;
                    state.collision.point = {
                        (body.position.x - body.basis[6] * rearOffset) - body.basis[3] * lowerOffset,
                        (body.position.y - body.basis[7] * rearOffset) - body.basis[4] * lowerOffset,
                        (body.position.z - body.basis[8] * rearOffset) - body.basis[5] * lowerOffset};
                }
            }
        }
        if (Dot(body.velocity, normal) < parameters.contactSpeedThreshold) {
            if (std::abs(body.angularVelocity.x) >= kSettlingAngularSpeed ||
                std::abs(body.angularVelocity.z) >= kSettlingAngularSpeed ||
                !IsBodySupported(body, scene, contact, parameters.supportAssist) || body.clearance > 0) {
                if (parameters.vehicle && body.normalInBody.y > kUprightLandingAlignment) {
                    constexpr float kYawResponseScale = 5;
                    state.frontYawResponse = body.angularVelocity.y * kYawResponseScale;
                    state.rearYawResponse = body.angularVelocity.y * kYawResponseScale;
                }
            } else {
                state.airborneTicks = 0;
                return parameters.vehicle;
            }
        }
        return false;
    }
    bool IsBodySupported(RoadBodyState const &body, RoadScene const &scene,
                         RoadContact const &contact, bool supportAssist) {
        constexpr double kAssistedAlignment = 0.9722222222222222;
        constexpr float kMaximumSupportAngleTurns = 0.013888888992369175f;
        constexpr double kTurnsPerRadian = 0.159154958;
        if (supportAssist && std::abs(body.normalInBody.y) > kAssistedAlignment) return true;
        if (body.shape == 2) {
            if (contact.polygon < 0 || contact.outsideSide != 0) return true;
            auto const hull = CollisionHull(body.half, body.shape, true);
            auto const &planePoint = scene.blocks.at(contact.block).polygons.at(contact.polygon).vertices[0];
            std::array<float, 5> distances{};
            for (unsigned i = 0; i < distances.size(); ++i) {
                auto point = Transform(hull[i], body.basis);
                point.x += body.position.x;
                point.y += body.position.y;
                point.z += body.position.z;
                distances[i] = Dot({point.x - planePoint.x, point.y - planePoint.y, point.z - planePoint.z}, contact.normal);
            }
            constexpr double kSupportClearance = .1;
            bool allBottomCorners = true;
            for (unsigned i = 0; i < 4; ++i) allBottomCorners &= distances[i] < kSupportClearance;
            if (allBottomCorners) return true;
            if (distances[4] < kSupportClearance) {
                for (unsigned i = 0; i < 4; ++i)
                    if (distances[i] < kSupportClearance && distances[(i + 1) % 4] < kSupportClearance) return true;
            }
            return false;
        }
        float const right = std::abs(body.normalInBody.x) * .5f;
        float const up = std::abs(body.normalInBody.y) * .5f;
        float const forward = std::abs(body.normalInBody.z) * .5f;
        auto angle = [](float numerator, float denominator) {
            return static_cast<float>(std::atan2(static_cast<double>(numerator), static_cast<double>(denominator)) * kTurnsPerRadian);
        };
        bool const onTopOrBottom = angle(forward * body.half.y, up * body.half.z) < kMaximumSupportAngleTurns &&
                                   angle(right * body.half.y, up * body.half.x) < kMaximumSupportAngleTurns;
        bool const onSide = angle(up * body.half.x, right * body.half.y) < kMaximumSupportAngleTurns &&
                            angle(forward * body.half.x, right * body.half.z) < kMaximumSupportAngleTurns;
        bool const onEnd = angle(up * body.half.z, forward * body.half.y) < kMaximumSupportAngleTurns &&
                           angle(right * body.half.z, forward * body.half.x) < kMaximumSupportAngleTurns;
        if (body.shape == 1) return onTopOrBottom || onSide;
        if (body.shape == 3) return body.half.z > body.half.x && (onSide || onEnd);
        return onTopOrBottom || onSide || onEnd;
    }
    ContactResult ResolveAirborneContacts(RoadBodyState &body, RoadScene const &scene,
        RoadContact const &contact, RoadCollisionEvent *event, std::uint32_t surface) {
        auto const hull = CollisionHull(body.half, body.shape, true);
        ContactResult result;
        constexpr unsigned kLandingCornerCount = 8;
        for (unsigned corner = 0; corner < kLandingCornerCount; ++corner) {
            auto point = Transform(hull[corner], body.basis);
            point.x += body.position.x;
            point.y += body.position.y;
            point.z += body.position.z;
            auto candidate = contact;
            if (!QueryRoad(scene, point, candidate) || candidate.outsideSide != 0) continue;
            auto const &polygon = scene.blocks[candidate.block].polygons[candidate.polygon];
            unsigned const polygonSurface = polygon.flags & 31;
            if (polygonSurface == 0 || polygonSurface == 14) continue;
            auto const &planePoint = polygon.vertices[0];
            Vector3 const relative{point.x - planePoint.x, point.y - planePoint.y, point.z - planePoint.z};
            if (Dot(relative, candidate.normal) >= 0) continue;
            auto const impact = ResolvePointContact(body.position, body.velocity, body.angularVelocity,
                body.basis, point, planePoint, candidate.normal, body.mass, body.inverseMass,
                body.inertia, body.bodyResponse, body.surfaceResponse);
            if (impact.approaching) {
                result = impact;
                if (event) {
                    event->impact = impact.impact;
                    if (impact.impact != 0) {
                        event->point = impact.contact;
                        event->impulse = impact.impulse;
                        event->flags = surface | 0x30000;
                        event->otherObject = 0;
                    }
                }
            }
        }
        return result;
    }
    float RoadHeight(Vector3 const &position, Matrix3 const &basis, Vector3 const &point) {
        constexpr float kMinimumRoadNormalY = .1f;
        constexpr float kInvalidRoadHeight = -32000;
        if (basis[4] <= kMinimumRoadNormalY) return kInvalidRoadHeight;
        auto local = RoadNormalInBody(basis,{position.x-point.x,position.y-point.y,position.z-point.z});
        local.y = 0;
        return Transform(local,basis).y + point.y;
    }
    void ApplyAerodynamics(Vector3 &velocity, Matrix3 const &basis, AerodynamicState const &state) {
        if (!state.vehicle) return;
        constexpr float kDownforceAlignment = .75f;
        constexpr float kDownforceMinimumSpeed = 10;
        constexpr float kDamageDownforceReduction = .2f;
        constexpr float kRoadStepSeconds = 1.0f / 32;
        if (!state.reducedAerodynamics && state.alignment > kDownforceAlignment && state.planarSpeed > kDownforceMinimumSpeed) {
            float downforce = state.downforce;
            if (state.aerodynamicDamage != 0) downforce *= 1.0f - state.aerodynamicDamage * kDamageDownforceReduction;
            float const forward = Dot(velocity,{basis[6],basis[7],basis[8]});
            if (state.doubledDownforce) downforce *= 2;
            auto local = RoadNormalInBody(basis,velocity);
            if (forward > 0) local.y -= downforce * forward;
            velocity = Transform(local,basis);
        }
        if (state.airborne) {
            constexpr float kSideDrag = .004f, kVerticalDrag = .006f;
            float const forwardDrag = state.reducedAerodynamics ? .004f : .002f;
            auto drag = [&](float speed, unsigned axis) {
                float const coefficient = (kVerticalDrag * std::abs(basis[3+axis]) + kSideDrag * std::abs(basis[axis]))
                                          + forwardDrag * std::abs(basis[6+axis]);
                float const change = ((speed * speed) * coefficient) * kRoadStepSeconds;
                return speed > 0 ? -change : change;
            };
            float const x = drag(velocity.x,0), z = drag(velocity.z,2);
            velocity.x += x;
            velocity.z += z;
        }
    }
    ContactResult ResolveGroundContact(RoadBodyState &b, RoadScene const &scene,
        RoadContact const &contact, Matrix3 const &roadFrame, float steepNormalThreshold, float contactSpeedThreshold) {
        constexpr float kStepSeconds=1.0f/32;
        constexpr double kSettledAlignment=0.9722222222222222;
        constexpr double kSettledAngularError=.02;
        constexpr float kMaximumCorrection=.5f;
        auto scale=[](Vector3 v,float s) { return Vector3{v.x*s,v.y*s,v.z*s}; };
        auto normalize=[&](Vector3 &v) { float const length=std::sqrt(Dot(v,v)); if (length!=0) v=scale(v,1.0f/length); };
        auto frame=roadFrame;
        Vector3 normal{frame[3],frame[4],frame[5]};
        auto direction=b.velocity;
        normalize(direction);
        Vector3 const right{b.basis[0]*b.half.x,b.basis[1]*b.half.x,b.basis[2]*b.half.x};
        Vector3 const forward{b.basis[6]*b.half.z,b.basis[7]*b.half.z,b.basis[8]*b.half.z};
        auto const offset=Transform({Dot(direction,right),-b.half.y,Dot(direction,forward)},b.basis);
        Vector3 const probe{(b.position.x+offset.x)+b.velocity.x*kStepSeconds,
                            (b.position.y+offset.y)+b.velocity.y*kStepSeconds,
                            (b.position.z+offset.z)+b.velocity.z*kStepSeconds};
        auto ahead=contact;
        bool const found=QueryRoad(scene,probe,ahead);
        ContactResult result;
        if (found && ahead.polygonChanged && ahead.outsideSide==0) {
            unsigned const surface=scene.blocks[ahead.block].polygons[ahead.polygon].flags&31;
            if (surface!=0 && surface!=14) {
                auto const next=ContactFrame(scene,ahead);
                Vector3 nextNormal{next.basis[3],next.basis[4],next.basis[5]};
                if (1.0f-std::abs(normal.y-nextNormal.y)>=steepNormalThreshold ||
                    Dot(b.velocity,nextNormal)>=0 || normal.y<=nextNormal.y) {
                    frame=BlendRoadFrames(roadFrame,next.basis,.5f);
                } else {
                    nextNormal.y=0;
                    normalize(nextNormal);
                    result=ResolveBodyPlane(b.position,b.velocity,b.angularVelocity,b.basis,b.half,b.shape,false,
                        b.normalInBody.y,probe,nextNormal,b.mass,b.inverseMass,b.inertia,b.bodyResponse,b.surfaceResponse,
                        b.planarSpeed*kStepSeconds);
                }
            }
        }
        if (b.clearance<=0) {
            normal={frame[3],frame[4],frame[5]};
            b.position.x+=normal.x*-b.clearance; b.position.y+=normal.y*-b.clearance; b.position.z+=normal.z*-b.clearance;
            b.clearance=0;
            auto local=RoadNormalInBody(frame,b.velocity);
            if (local.y<contactSpeedThreshold) local.y=0;
            b.velocity=Transform(local,frame);
        }
        if (b.shape!=2) {
            unsigned axis;
            float alignment;
            if (std::abs(b.normalInBody.y)>kSettledAlignment) { axis=3; alignment=b.normalInBody.y; }
            else if (std::abs(b.normalInBody.x)>kSettledAlignment) { axis=0; alignment=b.normalInBody.x; }
            else if (std::abs(b.normalInBody.z)>kSettledAlignment) { axis=6; alignment=b.normalInBody.z; }
            else return result;
            float const sign=alignment>0 ? 1.0f : -1.0f;
            float const roll=sign*b.basis[axis]-normal.x;
            float const pitch=normal.z-sign*b.basis[axis+2];
            if (std::abs(roll)<=kSettledAngularError && std::abs(pitch)<=kSettledAngularError) {
                b.angularVelocity.x=0; b.angularVelocity.z=0;
            } else {
                b.angularVelocity.x=std::clamp(pitch,-kMaximumCorrection,kMaximumCorrection);
                b.angularVelocity.z=std::clamp(roll,-kMaximumCorrection,kMaximumCorrection);
            }
        }
        return result;
    }
}
