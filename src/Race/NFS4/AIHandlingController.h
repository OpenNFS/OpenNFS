#pragma once
#include "AITargetPolicy.h"
#include "../../Physics/NFS4/NFS4AIDriving.h"
#include <functional>

namespace OpenNFS::NFS4 {
    struct AIRaceDecision;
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
    // Transfer policy outputs at driver priority. Lateral smoothing and reverse
    // timers remain handling state and advance only in StepAIController.
    void ApplyAIRaceDecision(AIRaceDecision const &decision, AIControllerState &controller,
                             AIControllerParameters &parameters);
    // Called at target selection, before force evaluation. The race applies or
    // rejects placement here and refreshes physical inputs in parameters. Body
    // and road basis references must refer to the live vehicle if placement can
    // change them. Heading for this step retains the pre-reset value, as in NFS4.
    using AIRecoveryHandler = std::function<void(AIControllerParameters &)>;
    // Assemble original preparation, target/gear policy and physical response.
    // The race owns special body actions and the shared launch random stream.
    AIControllerAction StepAIController(AIControllerState &controller, VehicleHandlingState &handling,
        RoadScene const &scene, AIControllerParameters parameters, AIRoadProfile const &profile,
        Matrix3 const &bodyBasis, Matrix3 const &roadBasis, AILaunchRandom &random,
        AIRecoveryHandler const &recover = {});
}
