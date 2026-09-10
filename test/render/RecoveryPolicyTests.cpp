#include "../../src/Race/Agents/RecoveryPolicy.h"
#include <stdexcept>

int main() {
    using namespace OpenNFS;
    auto require = [](bool value) { if (!value) throw std::runtime_error("Recovery policy regression"); };
    require(!MovedBackwardsOnLoop(99, 0, 100));
    require(!MovedBackwardsOnLoop(98, 1, 100));
    require(MovedBackwardsOnLoop(0, 99, 100));
    require(MovedBackwardsOnLoop(20, 19, 100));
    require(!MovedBackwardsOnLoop(20, 21, 100));
    require(!MovedBackwardsOnLoop(20, 20, 100));
    require(!MovedBackwardsOnLoop(0, 0, 0));
    // A blocked car gets four reverse attempts, then a reset. Remaining blocked
    // must not hide that terminal recovery branch.
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        require(ChooseRecovery(false, true, 59, attempt, 60, 4) == RecoveryAction::Follow);
        require(ChooseRecovery(false, true, 60, attempt, 60, 4) == RecoveryAction::Reverse);
    }
    require(ChooseRecovery(false, true, 60, 4, 60, 4) == RecoveryAction::Reset);
    require(ChooseRecovery(true, true, 0, 0, 60, 4) == RecoveryAction::Reset);
    require(ChooseRecovery(false, false, 0, 0, 60, 4) == RecoveryAction::Follow);
}
