#include "NFS3Simulation.h"
#include "NFS3Float.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    BodyParameters PrepareBody(float mass, Vector3 half) {
        if (mass <= 0 || half.x <= 0 || half.y <= 0 || half.z <= 0)
            throw std::invalid_argument("Invalid original NFS3 body dimensions");
        // 0x004a0d20 uses these dimensions directly, with 0.0833333 (binary64),
        // even though the same dimensions are used as collision half-extents.
        float const yawInertia = MultiplyOriginalConstant(mass, 0.0833333) * (half.z * half.z + half.x * half.x);
        return {half, mass, 1.0f / mass, std::sqrt((half.x * half.x + half.y * half.y) + half.z * half.z), 1.0f / yawInertia};
    }
    Simulation::Simulation(VehicleParameters parameters, BodyParameters body, std::shared_ptr<std::vector<RoadRow> const> roads,
                           bool includeCountdown)
        : m_parameters(std::move(parameters)), m_powertrain(PreparePowertrain(m_parameters.powertrain)), m_body(body),
          m_roads(std::move(roads)) {
        if (!m_roads || m_roads->empty())
            throw std::invalid_argument("NFS3 physics requires original track collision data");
        m_parameters.inverseYawInertia = body.inverseYawInertia;
        m_tick = includeCountdown ? 0 : 512;
    }
    void Simulation::Reset(Vector3 const &position, Matrix3 const &basis) {
        m_position = position;
        m_basis = basis;
        m_state = {};
        m_state.powertrain.rpm = m_parameters.powertrain.minimumRPM;
        m_contact = {};
        m_wheelContacts = {};
        m_airborne = 0;
        m_accumulatedTurns = m_speed = 0;
        m_normalizationTicks = 64;
        // Reset can teleport arbitrarily far. Seed the original local search
        // with the globally nearest 3D row only at this explicit discontinuity.
        // Ignoring height can respawn onto the other deck of an overpass.
        double nearest = INFINITY;
        for (std::size_t i = 0; i < m_roads->size(); ++i) {
            auto const &center = (*m_roads)[i].center;
            double const x = position.x - center[0] / 65536.0, y = position.y - center[1] / 65536.0,
                         z = position.z - center[2] / 65536.0;
            if (x * x + y * y + z * z < nearest) {
                nearest = x * x + y * y + z * z;
                m_contact.row = i;
            }
        }
        for (auto &wheel : m_wheelContacts)
            wheel.row = m_contact.row;
        UpdateContact();
        UpdateRoadAlignment();
        UpdateWheelContacts();
    }
    void Simulation::UpdateContact() {
        m_contact = QueryRoad(m_position, *m_roads, m_contact);
        Vector3 const normal{m_contact.frame[3], m_contact.frame[4], m_contact.frame[5]};
        m_environment.roadNormalY = normal.y;
        m_environment.defaultSurface = std::min(m_contact.surface, 15u);
    }
    void Simulation::UpdateRoadAlignment() {
        // 0x004a2690 runs after each 64 Hz orientation update. A new road
        // polygon at the start of a handling tick does not refresh this cache.
        Vector3 const normal{m_contact.frame[3], m_contact.frame[4], m_contact.frame[5]};
        m_alignment = Dot({m_basis[3], m_basis[4], m_basis[5]}, normal);
        m_environment.roadBasis = BuildRoadBasis(m_basis, normal, m_alignment, true);
    }
    void Simulation::UpdateWheelContacts() {
        // 0x004299a0, after handling/collisions at 32 Hz. These predictive
        // surface probes differ from the road-frame wheel points in 0x004a1090.
        auto const probes = TireSurfaceProbePoints(m_position, m_state.motion.velocity, m_basis, m_body.halfExtents);
        for (unsigned i = 0; i < 4; ++i) {
            auto &contact = m_wheelContacts[i];
            RoadContact seed;
            seed.row = m_contact.row;
            contact = QueryRoad(probes[i], *m_roads, seed);
            m_wheelContactPositions[i] = probes[i];
            m_wheelContactPositions[i].y = RoadHeight(probes[i], contact.frame, contact.point);
        }
    }
    void Simulation::RoadResponse() {
        auto &motion = m_state.motion;
        auto const &frame = m_contact.frame;
        Vector3 const normal{frame[3], frame[4], frame[5]};
        ApplyBodyAerodynamics(motion, m_basis, m_alignment, m_speed, m_parameters.downforceMultiplier, m_airborne != 0, true, false);
        auto const &row = (*m_roads)[m_contact.row];
        float const height = RoadHeight(m_position, frame, m_contact.point);
        if (row.ceilingHeight && HasRoadCeiling(m_position, row) && height + *row.ceilingHeight < m_position.y) {
            Vector3 const ceiling{m_contact.point.x, m_contact.point.y + *row.ceilingHeight, m_contact.point.z};
            (void)ResolveBodyPlane(m_position, motion, m_basis, m_body.halfExtents, ceiling, {-normal.x, -normal.y, -normal.z}, m_body.mass,
                                   m_body.inverseMass, m_body.rotationInertia, m_airborne != 0, 0);
            LimitAirborneRotation(motion.angularVelocity);
        }
        float &clearance = m_clearance;
        clearance = BoxPlaneClearance(m_position, m_basis, m_body.halfExtents, m_contact.point, normal);
        if ((!(std::abs(m_alignment) > 0.9f) || normal.y < 0.6) && m_airborne == 0)
            m_airborne = 1;
        m_speed = std::max(std::abs(motion.velocity.x), std::abs(motion.velocity.z)) +
                  std::min(std::abs(motion.velocity.x), std::abs(motion.velocity.z)) * 0.25f;
        ApplyRoadGravity(motion.velocity, m_environment.roadBasis, normal.y, m_alignment, m_airborne != 0);
        if (clearance > 0.5999999642372131f) {
            ++m_airborne;
            LimitAirborneRotation(motion.angularVelocity);
            return;
        }
        if (!m_airborne) {
            Matrix3 responseFrame = frame;
            auto direction = motion.velocity;
            (void)Normalize(direction);
            auto const &half = m_body.halfExtents;
            // The leading body point follows the car's axes (0x004a1657),
            // including pitch/roll, rather than the current road frame.
            Vector3 const right{m_basis[0] * half.x, m_basis[1] * half.x, m_basis[2] * half.x};
            Vector3 const forward{m_basis[6] * half.z, m_basis[7] * half.z, m_basis[8] * half.z};
            auto const offset = Transform({Dot(direction, right), -half.y, Dot(direction, forward)}, m_basis);
            Vector3 const lookAhead{(m_position.x + offset.x) + motion.velocity.x * kTickSeconds,
                                    (m_position.y + offset.y) + motion.velocity.y * kTickSeconds,
                                    (m_position.z + offset.z) + motion.velocity.z * kTickSeconds};
            auto const ahead = QueryRoad(lookAhead, *m_roads, m_contact);
            if (ahead.onPolygon && ahead.outsideEdges == 0 && ahead.surface != 0 && ahead.surface != 14 &&
                (ahead.row != m_contact.row || ahead.polygon != m_contact.polygon)) {
                Vector3 nextNormal{ahead.frame[3], ahead.frame[4], ahead.frame[5]};
                if (1.0f - std::abs(normal.y - nextNormal.y) >= kSteepRoadNormalY || Dot(motion.velocity, nextNormal) >= 0 ||
                    normal.y <= nextNormal.y) {
                    responseFrame = BlendRoadFrames(frame, ahead.frame, 0.5f);
                } else {
                    nextNormal.y = 0;
                    (void)Normalize(nextNormal);
                    // 0x004a199b passes the predictive probe itself as the
                    // plane point, not a vertex of its road polygon.
                    (void)ResolveBodyPlane(m_position, motion, m_basis, half, lookAhead, nextNormal, m_body.mass, m_body.inverseMass,
                                           m_body.rotationInertia, false, m_speed * kTickSeconds);
                }
            }
            ResolveGroundContact(m_position, motion, m_basis, responseFrame, normal, m_alignment, clearance);
            return;
        }
        m_state.motion.localVelocity = InverseTransform(motion.velocity, m_environment.roadBasis);
        m_state.slipRatio = m_state.tires.frontSkid = m_state.tires.rearSkid = 0;
        if (Dot(motion.velocity, normal) < 0) {
            auto const &h = m_body.halfExtents;
            float const roofFrontZ = MultiplyOriginalConstant(h.z, 0.8);
            std::array<Vector3, 8> const corners{{{-h.x, -h.y, h.z},
                                                  {h.x, -h.y, h.z},
                                                  {h.x, -h.y, -h.z},
                                                  {-h.x, -h.y, -h.z},
                                                  {-h.x * 0.75f, h.y * 0.5f, roofFrontZ},
                                                  {h.x * 0.75f, h.y * 0.5f, roofFrontZ},
                                                  {h.x, h.y, -roofFrontZ},
                                                  {-h.x, h.y, -roofFrontZ}}};
            bool impact = false;
            for (unsigned i = 0; i < 8; ++i) {
                auto const offset = Transform(corners[i], m_basis);
                Vector3 const corner{m_position.x + offset.x, m_position.y + offset.y, m_position.z + offset.z};
                auto const contact = QueryRoad(corner, *m_roads, m_contact);
                Vector3 const contactNormal{contact.frame[3], contact.frame[4], contact.frame[5]};
                if (contact.onPolygon && contact.outsideEdges == 0 && contact.surface != 0 && contact.surface != 14 &&
                    Dot({corner.x - contact.point.x, corner.y - contact.point.y, corner.z - contact.point.z}, contactNormal) < 0) {
                    impact |= ResolvePointContact(m_position, motion, m_basis, corner, contact.point, contactNormal, m_body.mass,
                                                  m_body.inverseMass, m_body.rotationInertia) != 0;
                }
            }
            if (impact) {
                clearance = 0;
                if (m_alignment > 0.9) {
                    float const stiffness = MultiplyOriginalConstant(m_body.suspensionStiffness, 0.1);
                    float const damping = static_cast<float>(std::clamp(static_cast<double>(stiffness), 0.0, 0.2) + 0.5);
                    auto velocity = InverseTransform(motion.velocity, frame);
                    velocity.y *= damping;
                    motion.velocity = Transform(velocity, frame);
                    motion.angularVelocity.x *= damping;
                    motion.angularVelocity.y *= damping;
                    motion.angularVelocity.z *= damping;
                }
            }
        }
        if (Dot(motion.velocity, normal) < kContactNormalSpeedThreshold) {
            if (std::abs(motion.angularVelocity.x) < 0.6f && std::abs(motion.angularVelocity.y) < 0.6f &&
                std::abs(motion.angularVelocity.z) < 0.6f && std::abs(m_alignment) > 0.9f && clearance <= 0) {
                m_airborne = 0;
            } else if (m_alignment > 0.9f) {
                constexpr float kLandingYawSkidScale = 5.0f; // 0x0053c894
                m_state.tires.frontSkid = m_state.tires.rearSkid = motion.angularVelocity.y * kLandingYawSkidScale;
            }
        }
    }
    void Simulation::Tick(DriverInput const &input, int requestedGear, bool handbrake) {
        BeginTick(input, requestedGear, handbrake);
        ResolveRoadCollisions();
        FinishTick();
    }
    CollisionVehicle Simulation::CollisionState() const {
        return {m_position, m_basis, m_body.halfExtents, m_state.motion, m_body.mass, m_body.inverseMass, m_body.rotationInertia,
                m_airborne, 0};
    }
    void Simulation::ApplyCollisionState(CollisionVehicle const &state) {
        m_position = state.position;
        m_state.motion = state.motion;
        m_airborne = state.airborne;
    }
    void Simulation::BeginTick(DriverInput const &input, int requestedGear, bool handbrake) {
        if ((m_tick & 1) == 0) {
            m_environment.tick = static_cast<int>(std::min(m_tick, std::uint64_t{0x7fffffff}));
            UpdateContact();
            if (RaceRunning()) RoadResponse(); // 004a2830 returns before tick 512.
            m_environment.airborne = m_airborne != 0;
            for (unsigned i = 0; i < 4; ++i)
                m_environment.wheelSurfaces[i] =
                    std::min(!m_airborne && m_wheelContacts[i].onPolygon ? m_wheelContacts[i].surface : m_contact.surface, 15u);
            m_state.powertrain.requestedGear = std::clamp(requestedGear, 0, m_parameters.powertrain.gearCount - 1);
            m_state.powertrain.handbrake = handbrake;
            if (m_alignment >= 0.9f) {
                StepHandling(m_parameters, m_powertrain, m_state, m_environment, input);
            } else {
                m_state.slipRatio = m_state.tires.frontSkid = m_state.tires.rearSkid = 0;
                m_state.powertrain.rpm = m_state.powertrain.rpm > m_parameters.powertrain.minimumRPM + 500
                                             ? m_state.powertrain.rpm - 500
                                             : m_parameters.powertrain.minimumRPM;
                auto const &frame = m_contact.frame;
                DampOverturnedBody(m_state.motion, m_basis, {frame[3], frame[4], frame[5]}, m_alignment, m_clearance, m_airborne != 0);
            }
        }
    }
    void Simulation::ResolveRoadCollisions() {
        if (IsHandlingTick()) {
            auto const &row = (*m_roads)[m_contact.row];
            unsigned const flags = m_contact.onPolygon ? row.polygons[m_contact.polygon].flags : 1;
            if ((flags & 0x40) && row.obstacles)
                (void)ResolveTrackObjects(m_position, m_state.motion, m_basis, m_body.halfExtents, m_body.mass, m_body.inverseMass,
                                          m_body.rotationInertia, m_airborne != 0, m_clearance, m_speed, *row.obstacles);
            bool const roadWallsEnabled =
                m_contact.onPolygon && (((*m_roads)[m_contact.row].polygons[m_contact.polygon].flags & 0x80) != 0);
            if (roadWallsEnabled && ResolveRoadWalls(m_position, m_state.motion, m_basis, m_body.halfExtents, m_contact, *m_roads,
                                                     m_airborne != 0, m_body.mass, m_body.inverseMass, m_body.rotationInertia) != 0) {
                m_state.motion.localVelocity = InverseTransform(m_state.motion.velocity, m_environment.roadBasis);
                m_state.slipRatio = m_state.tires.frontSkid = m_state.tires.rearSkid = 0;
            }
            ConstrainRoadBounds(m_position, m_basis, m_body.halfExtents, (*m_roads)[m_contact.row]);
        }
    }
    void Simulation::FinishTick() {
        if (IsHandlingTick())
            UpdateWheelContacts();
        IntegratePosition(m_position, m_state.motion.velocity);
        if (RaceRunning()) { // 004a2e20 gates orientation, not position integration.
            IntegrateOrientation(m_basis, m_state.motion.angularVelocity, m_accumulatedTurns, m_normalizationTicks);
            UpdateRoadAlignment();
        }
        ++m_tick;
    }
} // namespace OpenNFS::NFS3
