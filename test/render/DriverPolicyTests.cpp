#include "../../src/Race/Agents/DriverPolicy.h"
#include "../../src/Physics/PhysicsCompatibility.h"
#include "../../src/Settings.h"
#include <stdexcept>

int main() {
    using namespace OpenNFS;
    auto require = [](bool ok) { if (!ok) throw std::runtime_error("Driver/settings contract regression"); };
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
    settings.SetHudChoice(2); settings.SetHudChoice(3);
    require(!settings.raceHud && settings.hudTheme == HudTheme::HighStakes);
    settings.SetHudChoice(-1); require(settings.HudChoice() == 3);
    settings.SetHudChoice(1); require(settings.raceHud && settings.hudTheme == HudTheme::HotPursuit);
    std::vector<LibOpenNFS::TrackVRoad> road(64);
    for (unsigned i = 0; i < road.size(); ++i) road[i].position = {0,0,float(i + 1)};
    DriverObservation view;
    view.road = road; view.maximumSpeedKmh = 100; view.forward = {0,0,1}; view.clearance.fill(5);
    TrackFollowingDriver driver;
    auto decision = driver.Decide(view);
    require(decision.apply && decision.controls.accelerate && !decision.controls.brake);
    require(decision.controls.steeringAngle && *decision.controls.steeringAngle == 0);
    view.clearance[9] = .5f;
    require(driver.Decide(view).controls.brake);
    view.state = RacerState::STUCK_REVERSING; view.reverseAttempts = 1;
    decision = driver.Decide(view);
    require(decision.controls.reverse && !decision.controls.accelerate && *decision.controls.steeringAngle > 0);
    view.explicitReverseGear = true;
    decision = driver.Decide(view);
    require(decision.controls.gear == Gear::REVERSE && decision.controls.accelerate && !decision.controls.reverse);
    view.state = RacerState::RESETTING;
    require(!driver.Decide(view).apply);
}
