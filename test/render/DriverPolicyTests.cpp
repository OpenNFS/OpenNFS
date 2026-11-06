#include "../../src/Physics/PhysicsCompatibility.h"
#include "../../src/Race/Agents/DriverPolicy.h"
#include "../../src/Race/Agents/RecoveryController.h"
#include "../../src/Settings.h"
#include <stdexcept>

int main() {
    using namespace OpenNFS;
    auto require = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Driver/settings contract regression");
    };
    require(CheckPhysicsCompatibility(PhysicsModel::BULLET, NFSVersion::NFS_2, NFSVersion::NFS_4).supported);
    require(!CheckPhysicsCompatibility(PhysicsModel::NFS3_PC, NFSVersion::NFS_3, NFSVersion::NFS_4).supported);
    require(CheckPhysicsCompatibility(PhysicsModel::NFS4_PC, NFSVersion::NFS_4, NFSVersion::NFS_4).supported);
    DisplaySettings settings;
    RaceSetup race;
    race.ResolvePhysics(NFSVersion::NFS_3, NFSVersion::NFS_3);
    require(race.physicsModel == PhysicsModel::NFS3_PC);
    race.ResolvePhysics(NFSVersion::NFS_4, NFSVersion::NFS_4);
    require(race.physicsModel == PhysicsModel::NFS4_PC);
    race.ResolvePhysics(NFSVersion::NFS_3, NFSVersion::NFS_4);
    require(race.physicsModel == PhysicsModel::BULLET);
    race.ResolvePhysics(NFSVersion::NFS_3, NFSVersion::NFS_3);
    require(race.physicsModel == PhysicsModel::NFS3_PC);
    race.preferOriginalPhysics = false;
    race.ResolvePhysics(NFSVersion::NFS_4, NFSVersion::NFS_4);
    require(race.physicsModel == PhysicsModel::BULLET);
    settings.SetHudChoice(2);
    settings.SetHudChoice(3);
    require(!settings.raceHud && settings.hudTheme == HudTheme::HighStakes);
    settings.SetHudChoice(-1);
    require(settings.HudChoice() == 3);
    settings.SetHudChoice(1);
    require(settings.raceHud && settings.hudTheme == HudTheme::HotPursuit);
    std::vector<LibOpenNFS::TrackVRoad> road(64);
    for (unsigned i = 0; i < road.size(); ++i)
        road[i].position = {0, 0, float(i + 1)};
    DriverObservation view;
    view.road = road;
    view.maximumSpeedKmh = 100;
    view.forward = {0, 0, 1};
    view.clearance.fill(5);
    TrackFollowingDriver driver;
    auto decision = driver.Decide(view);
    require(decision.apply && decision.controls.accelerate && !decision.controls.brake);
    require(decision.controls.steeringAngle && *decision.controls.steeringAngle == 0);
    view.clearance[9] = .5f;
    require(driver.Decide(view).controls.brake);
    view.state = RacerState::STUCK_REVERSING;
    view.reverseAttempts = 1;
    decision = driver.Decide(view);
    require(decision.controls.reverse && !decision.controls.accelerate && *decision.controls.steeringAngle > 0);
    view.explicitReverseGear = true;
    decision = driver.Decide(view);
    require(decision.controls.gear == Gear::REVERSE && decision.controls.accelerate && !decision.controls.reverse);
    view.state = RacerState::RESETTING;
    require(!driver.Decide(view).apply);

    // Identical centre lines with different row densities produce identical
    // targets and steering. Row counts are not a physical distance.
    view.state = RacerState::TRACK_FOLLOWING;
    view.clearance.fill(5);
    view.position = {2, 0, 5};
    view.speedKmh = 30;
    view.roadRow = 4;
    auto const dense = driver.Decide(view);
    std::vector<LibOpenNFS::TrackVRoad> sparse(16);
    for (unsigned i = 0; i < sparse.size(); ++i)
        sparse[i].position = {0, 0, float(1 + 4 * i)};
    view.road = sparse;
    view.roadRow = 1;
    auto const coarse = driver.Decide(view);
    require(glm::distance(dense.targetPosition, coarse.targetPosition) < .001f);
    require(std::abs(*dense.controls.steeringAngle - *coarse.controls.steeringAngle) < .001f);
    require(*coarse.controls.steeringAngle < 0); // Return toward the centre.
    // An asset may provide a driving path offset from its collision reference
    // line. The controller must follow that path without knowing the format.
    for (auto &point : sparse)
        point.drivingLineOffset = {2, 0, 0};
    auto const shifted = driver.Decide(view);
    require(std::abs(shifted.targetPosition.x - 2.f) < .001f && std::abs(*shifted.controls.steeringAngle) < .001f);

    std::vector<LibOpenNFS::TrackVRoad> bend(80);
    for (unsigned i = 0; i < bend.size(); ++i) {
        float const angle = float(i) * glm::two_pi<float>() / float(bend.size());
        bend[i].position = {10 * (1 - std::cos(angle)), 0, 10 * std::sin(angle)};
    }
    view.road = bend;
    view.roadRow = 0;
    view.position = {0, 0, 0};
    view.speedKmh = 60;
    require(driver.Decide(view).controls.brake);
    view.road = {};
    require(!driver.Decide(view).apply);
    for (auto &row : bend)
        row.position = {0, 0, 0};
    view.road = bend;
    require(std::isfinite(*driver.Decide(view).controls.steeringAngle));

    for (unsigned hz : {30u, 64u, 144u}) {
        RecoveryController recovery;
        float const dt = 1.f / hz;
        for (unsigned tick = 0; tick < 2 * hz; ++tick)
            recovery.Update({}, 0, 1, dt);
        require(recovery.State() == RacerState::TRACK_FOLLOWING);
        for (unsigned tick = 0; tick < hz + 2; ++tick)
            recovery.Update({}, 0, 1, dt);
        require(recovery.State() == RacerState::STUCK_REVERSING && recovery.Attempts() == 1);
        for (unsigned tick = 0; tick < 2 * hz; ++tick)
            recovery.Update({}, -3, 1, dt);
        require(recovery.State() == RacerState::TRACK_FOLLOWING);
        for (unsigned tick = 0; tick < 20 * hz && recovery.State() != RacerState::RESETTING; ++tick)
            recovery.Update({}, 0, 1, dt);
        require(recovery.State() == RacerState::RESETTING);
        recovery.Reset({});
        for (unsigned tick = 0; tick < 2 * hz + 2; ++tick)
            recovery.Update({}, 0, -1, dt);
        require(recovery.State() == RacerState::RESETTING);
        recovery.Reset({});
        for (unsigned tick = 0; tick < 10 * hz; ++tick)
            recovery.Update({float(tick) * dt * 10, 0, 0}, 36, 1, dt);
        require(recovery.State() == RacerState::TRACK_FOLLOWING && recovery.Attempts() == 0);
    }
}
