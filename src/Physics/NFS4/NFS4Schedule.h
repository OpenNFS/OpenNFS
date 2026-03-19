#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace OpenNFS::NFS4 {
    enum class UpdateRate { Handling32Hz, Motion64Hz };

    // Original registration priorities at 0x00445560. Equal priorities retain
    // registration order, including road/handling and position/orientation pairs.
    inline constexpr int kRoadPreparationPriority=6;
    inline constexpr int kDriverControlPriority=21;
    inline constexpr int kVehiclePhysicsPriority=30;

    class PhysicsSchedule {
    public:
        using Callback=std::function<void(std::uint32_t)>;

        // Register between ticks. Callbacks may select player, AI or scripted
        // behavior without coupling the scheduler to a particular car class.
        void Add(UpdateRate rate, int priority, Callback callback) {
            auto &queue=rate==UpdateRate::Handling32Hz ? handling : motion;
            auto const place=std::upper_bound(queue.begin(),queue.end(),priority,
                [](int value,Entry const &entry) { return value<entry.priority; });
            queue.insert(place,Entry{priority,std::move(callback)});
        }

        // 0x0051bbe0 queue dispatch: 32 Hz first on even ticks, then 64 Hz.
        // Race-start/countdown bookkeeping surrounds these queues in the caller.
        void RunTick(std::uint32_t tick) const {
            if ((tick&1u)==0) Run(handling,tick);
            Run(motion,tick);
        }

        void Clear() { handling.clear(); motion.clear(); }

    private:
        struct Entry { int priority; Callback callback; };
        static void Run(std::vector<Entry> const &queue,std::uint32_t tick) {
            for (auto const &entry:queue) if (entry.callback) entry.callback(tick);
        }
        std::vector<Entry> handling, motion;
    };
}
