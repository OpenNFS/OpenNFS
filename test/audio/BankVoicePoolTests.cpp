#include "../../src/Audio/NFS4/BankVoicePool.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <iostream>

int main() {
    try {
        using namespace OpenNFS;
        using namespace OpenNFS::NFS4;
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        auto empty = [](BankVoicePool const &pool) {
            return std::none_of(pool.Slots().begin(), pool.Slots().end(), [](auto const &slot) { return slot.status != 0; });
        };
        LoadedSoundBank assets;
        assets.slots.resize(3);
        auto loop = [] { return BankSample{PcmSample({22050, 1, 2}, {16384, -16384}, 0, 2), {}, {}}; };
        assets.slots[0].variants.push_back({loop(), {}});
        assets.slots[0].ranges.push_back({});
        assets.slots[1].variants.push_back({loop(), {}});
        assets.slots[1].variants.push_back({{PcmSample({22050, 1, 1}, {16384}), {}, {}}, {}});
        assets.slots[1].ranges.resize(2);
        assets.slots[2].variants.push_back({loop(), {}});
        assets.slots[2].variants.push_back({loop(), {{5, 0}}}); // No eligible slots for the second layer.
        assets.slots[2].ranges.resize(2);
        BankVoicePool pool;
        pool.Bind(3, assets);
        MusicRandom random;
        BankVoiceStart request;
        request.bank = 3;
        std::array<int, 33> handles;
        for (auto &handle : handles) {
            handle = pool.Start(request, random);
            require(handle >= 0, "Pool failed to replace a voice under pressure");
        }
        require(!pool.Valid(handles[0]) && pool.Valid(handles[32]), "Replacement did not invalidate the old generation");
        for (auto handle : handles) pool.Stop(handle);
        require(empty(pool), "Immediate stops leaked slots after replacement");
        int const sustained = pool.Start(request, random);
        pool.Release(sustained);
        pool.SetVolume(sustained, 127); // Repeating the current level cancels the fade too.
        for (unsigned tick = 0; tick < 8; ++tick) pool.Tick();
        require(pool.Valid(sustained), "Explicit volume update did not cancel release");
        pool.Stop(sustained);
        request.slot = 1;
        int const group = pool.Start(request, random);
        std::array<float, 16> output{};
        pool.Mix(output, 22050, 1);
        require(pool.Valid(group) && pool.Slots()[unsigned(group) & 31].status == 2,
                "Completed group tail did not retain its handle");
        pool.Release(group);
        for (unsigned tick = 0; tick < 6; ++tick) pool.Tick();
        require(!pool.Valid(group) && empty(pool), "Grouped release failed to free retained tail");
        request.slot = 2;
        require(pool.Start(request, random) == -9 && empty(pool), "Partial layered start did not roll back");
        std::cout << "Bank pool replacement, generation, fade cancellation, grouped completion and rollback passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
