#include "../../src/Race/NFS4/OpponentSelection.h"
#include <array>
#include <iostream>

int main() {
    using namespace OpenNFS::NFS4;
    auto require=[](bool value) { if (!value) throw std::runtime_error("Opponent policy regression"); };
    try {
        OpponentEligibility race{0,0,3,-1,-1};
        require(EligibleOpponent({0,0,2},race));
        require(!EligibleOpponent({0,0,OpponentFlags::Police},race));
        require(!EligibleOpponent({0,0,OpponentFlags::Traffic},race));
        require(!EligibleOpponent({0,0,OpponentFlags::Bonus},race));
        require(EligibleOpponent({3,0,OpponentFlags::Bonus},race));
        require(EligibleOpponent({0,0,OpponentFlags::Downloaded},race));
        race.gameMode=3;
        require(!EligibleOpponent({3,0,OpponentFlags::Convertible},race));
        std::array<std::uint8_t,7> uses{};
        for (unsigned round=0;round<20;++round) {
            for (unsigned i=0;i<uses.size();++i) (void)SelectOpponent(uses,42);
            require(std::ranges::all_of(uses,[&](auto count) { return count==round+1; }));
        }
        uses.fill(255);
        require(SelectOpponent(uses,8)==1 && uses[1]==0);
        bool emptyRejected=false;
        try { SelectOpponent({},0); } catch (std::invalid_argument const &) { emptyRejected=true; }
        require(emptyRejected);
        std::cout << "Opponent eligibility and balanced variety passed\n";
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
