#include "AIRaceSimulation.h"

namespace OpenNFS::NFS4 {
    AIRaceSimulation::AIRaceSimulation(AIRaceProfile forward, AIRaceProfile reverse, AILaunchRandom random)
        : m_forward(std::move(forward)), m_reverse(std::move(reverse)), m_launchRandom(random) {}

    std::size_t AIRaceSimulation::Register(SimulationVehicle &vehicle, std::optional<AIControllerParameters> handling,
                                          AIRaceDecisionParameters decision) {
        for (auto const &driver : m_drivers)
            if (driver.vehicle == &vehicle) throw std::invalid_argument("NFS4 race vehicle registered twice");
        auto const index = m_drivers.size();
        m_drivers.push_back({&vehicle,std::move(handling),{},std::move(decision)});
        m_snapshot.emplace_back();
        m_orderVehicles.emplace_back();
        m_roadOrder.push_back(unsigned(index));
        m_progressOrder.push_back(unsigned(index));
        return index;
    }

    std::size_t AIRaceSimulation::Index(SimulationVehicle const &vehicle) const {
        for (std::size_t i=0; i<m_drivers.size(); ++i)
            if (m_drivers[i].vehicle == &vehicle) return i;
        throw std::invalid_argument("Unregistered NFS4 race vehicle");
    }

    SimulationCallbacks AIRaceSimulation::Callbacks() {
        SimulationCallbacks callbacks;
        callbacks.prepareDrivers = [this](auto vehicles, auto const &road, auto const &context) { Prepare(vehicles,road,context); };
        callbacks.driver = [this](auto const &vehicle, auto const &context) { return Drive(vehicle,context); };
        callbacks.handling = [this](auto &vehicle, auto const &road, auto const &context, auto &handling) {
            return Handle(vehicle,road,context,handling);
        };
        return callbacks;
    }

    void AIRaceSimulation::Prepare(std::span<SimulationVehicle *const> vehicles, RoadScene const &road,
                                   SimulationContext const &context) {
        if (vehicles.size() != m_drivers.size()) throw std::invalid_argument("NFS4 race/simulation registration mismatch");
        for (std::size_t i=0; i<vehicles.size(); ++i)
            if (vehicles[i] != m_drivers[i].vehicle) throw std::invalid_argument("NFS4 race/simulation order mismatch");
        auto const &profile = Profile(context.reversedRace);
        if (!profile.disabled && (profile.offsets.size()!=road.rows.size() || profile.lanes.size()!=road.rows.size() ||
                                  profile.speeds.size()!=(road.rows.size()+1)/2))
            throw std::invalid_argument("NFS4 AI profile must cover the complete road");
        m_road = &road;
        for (std::size_t i=0; i<vehicles.size(); ++i) {
            auto &driver = m_drivers[i];
            auto const &vehicle = *vehicles[i];
            auto const &state = vehicle.state;
            UpdateAIDriverCaches(driver.caches,vehicle,road,context.reversedRace,state.collisionStep.active);
            auto &snapshot = m_snapshot[i];
            snapshot.traffic.row = state.preparedRoad.contact.row;
            // Shared priority 8 refreshes the centre only. Driver priority 21
            // refreshes its footprint edges, visible to subsequent drivers.
            snapshot.traffic.lanes.center = driver.caches.lane;
            snapshot.traffic.active = state.collisionStep.active;
            snapshot.traffic.priority = driver.priority;
            snapshot.signedSpeed = driver.caches.physical.signedRoadSpeed;
            snapshot.absoluteSpeed = driver.caches.physical.roadSpeed;
            snapshot.halfLength = state.collision.body.half.z;
            snapshot.typeTwo = driver.typeTwo;
            snapshot.playerVehicle = vehicle.parameters.road.playerVehicle;
            m_orderVehicles[i].roadRow = int(snapshot.traffic.row);
            m_orderVehicles[i].progress = state.raceProgress.totalRowsTravelled;
        }
        UpdateRaceVehicleOrder(m_orderVehicles,m_roadOrder,m_progressOrder,context.reversedRace);
    }

    DriverCommand AIRaceSimulation::Drive(SimulationVehicle const &vehicle, SimulationContext const &context) {
        auto const index = Index(vehicle);
        auto &driver = m_drivers[index];
        if (!driver.handling || !vehicle.state.collisionStep.active) return vehicle.command;
        if (!m_road) throw std::logic_error("NFS4 race decisions require a prepared world snapshot");
        auto &p = driver.decision;
        auto const &cache = driver.caches;
        auto const &body = vehicle.state.collision.body;
        auto const &profile = Profile(context.reversedRace);
        p.lane.self = index;
        p.lane.lateralOffset = cache.physical.lateralOffset;
        p.lane.radius = cache.laneRadius;
        p.lane.halfWidth = body.half.x;
        p.lane.roadSpeed = cache.physical.roadSpeed;
        p.lane.mass = body.mass;
        p.lane.inverseMass = body.inverseMass;
        p.lane.reversedRace = context.reversedRace;
        p.lane.reversing = driver.controller.reverse.reversing;
        p.lane.playerVehicle = vehicle.parameters.road.playerVehicle;
        p.lane.desiredSpeed = driver.handling->forces.driving.desiredSpeed;
        p.progress = vehicle.state.raceProgress.totalRowsTravelled;
        p.roadOrderIndex = m_orderVehicles[index].roadOrderIndex;
        p.speed.raceTick = context.tick;
        p.speed.performanceSpeed = driver.handling->forces.driving.acceleration.maximumSpeed;
        p.speed.surface = vehicle.state.preparedRoad.surface;
        p.speed.weather = unsigned(vehicle.state.preparedRoad.weather);
        p.speed.blendSurfaceGrip = cache.physical.blendSurfaceGrip;
        p.speed.profileSpeed = profile.disabled ? 64.f : float(profile.speeds.at(m_snapshot[index].traffic.row/2));
        p.profileFollowing = driver.handling->targets.followProfile;
        p.remoteVehicle = driver.handling->preparation.remote;
        p.previousSpeedMultiplier = driver.handling->forces.driving.acceleration.speedMultiplier;
        auto const result = decide(*m_road,profile.Road(),p,m_snapshot,placedHazards,movingHazards,physicalObstacles);
        m_snapshot[index].traffic.lanes = result.lane.footprint;
        ApplyAIRaceDecision(result,driver.controller,*driver.handling);
        driver.handling->road.track = p.lane.track;
        driver.handling->forces.driving.oppositeDirection = p.lane.oppositeDirection;
        return vehicle.command;
    }

    bool AIRaceSimulation::Handle(SimulationVehicle &vehicle, RoadScene const &road, SimulationContext const &context,
                                  VehicleHandlingState &handling) {
        auto const index = Index(vehicle);
        auto &driver = m_drivers[index];
        if (!driver.handling) return false;
        auto &parameters = *driver.handling;
        auto refresh = [&](AIControllerParameters &p) {
            RefreshAIPhysicalInputs(p,vehicle,context,driver.caches.physical);
            // Collision IDs include a null sentinel; the AI generator uses the
            // zero-based registration index instead.
            p.forces.vehicleIndex = unsigned(index);
        };
        refresh(parameters);
        SimulationVehicle const *target = nullptr;
        if (driver.decision.followTarget) {
            auto const &followed = m_drivers.at(*driver.decision.followTarget);
            target = followed.vehicle;
            parameters.targets.targetPosition = target->state.collision.body.position;
            parameters.targets.targetVelocity = target->state.collision.body.velocity;
            parameters.targets.targetOffset = followed.caches.physical.lateralOffset;
        }
        auto recover = [&](AIControllerParameters &p) {
            std::vector<RecoveryOccupant> occupants;
            for (auto const &other : m_drivers) {
                auto const &state = other.vehicle->state;
                occupants.push_back({state.preparedRoad.contact.row,state.lane,state.collisionStep.active,other.vehicle==&vehicle});
            }
            auto conditions = driver.recovery;
            conditions.stopped = p.stopped;
            (void)RecoverAISimulation(vehicle,road,context,conditions,occupants);
            refresh(p);
        };
        auto const action = StepAIController(driver.controller,handling,road,parameters,Profile(context.reversedRace).Road(),
            vehicle.state.collision.body.basis,vehicle.state.preparedRoad.frame.basis,m_launchRandom,recover);
        if (action == AIControllerAction::MirrorVehicle) MirrorSimulation(vehicle.state,target ? &target->state : nullptr);
        return true;
    }
}
