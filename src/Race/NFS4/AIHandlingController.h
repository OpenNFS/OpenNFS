#pragma once
#include "AITargetPolicy.h"
#include "../../Physics/NFS4/NFS4AIDriving.h"

namespace OpenNFS::NFS4 {
    struct AIControllerState {
        int gearShiftTicks{};
        AILateralTarget lateral;
        AIReverseState reverse;
        AITargetState targeting;
        Vector3 targetDirection{};
        AIHeading heading;
    };
    struct AIControllerParameters {
        AIHandlingPreparation preparation;
        AIRecoveryParameters forces;
        AIDrivingContext driving;
        AIGearParameters gears;
        AIRoadTargetParameters road;
        AITargetOptions targets;
        int vehicleHeading{};
        bool stopped{};
    };
    enum class AIControllerAction { Complete, RecoverVehicle, MirrorVehicle };
    // Assemble original preparation, target/gear policy and physical response.
    // The race owns special body actions and the shared launch random stream.
    AIControllerAction StepAIController(AIControllerState &controller, VehicleHandlingState &handling,
        RoadScene const &scene, AIControllerParameters parameters, AIRoadProfile const &profile,
        Matrix3 const &bodyBasis, Matrix3 const &roadBasis, AILaunchRandom &random);
}
