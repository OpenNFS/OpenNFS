#include "../../lib/LibOpenNFS/NFS3/CameraSelection.h"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace LibOpenNFS::NFS3;
    try {
        auto require = [](bool ok) { if (!ok) throw std::runtime_error("Incorrect original CAN selection"); };
        require(SelectRaceIntro() == TrackIntroSlot);
        require(CameraSlotSuffixes[SelectRaceIntro()] == "00a.can");
        for (unsigned race = 0; race < 4; ++race)
            for (unsigned session = 0; session < 6; ++session) {
                require(SelectRaceIntro({race, session, true, 0}) == ReverseAttachedIntroSlot);
                require(SelectRaceIntro({race, session, false, 0x20}) == ForwardAttachedIntroSlot);
                require(SelectRaceIntro({race, session, true, 0x20}) == ForwardAttachedIntroSlot);
                auto const forward = SelectRaceIntro({race, session, false, 0});
                require(forward == (race == 0 && session != 4 ? TrackIntroSlot : ForwardAttachedIntroSlot));
                require(SelectRaceIntro({race, session, false, 0xdf}) == forward);
            }
        require(CameraSlotSuffixes[ForwardAttachedIntroSlot] == "04.can");
        require(CameraSlotSuffixes[ReverseAttachedIntroSlot] == "05.can");
        std::cout << "Original CAN context selection passed\n";
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
