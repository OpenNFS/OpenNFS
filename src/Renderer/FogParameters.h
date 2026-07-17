#pragma once
#include "GlideFog.h"
#include <glm/vec3.hpp>

namespace OpenNFS {
    struct FogParameters {
        bool enabled{};
        bool clouds{true};
        glm::vec3 colour{};
        std::array<float, GlideFog::TableSize> table{};
        int range{};

        void SetRange(int newRange) {
            // A zero range is the original Glide driver's fog-disable command.
            if (newRange<=0) { range=newRange; enabled=false; return; }
            if (enabled && range==newRange) return;
            range=newRange;
            auto const bytes = GlideFog::Generate(1.f / float(range));
            for (unsigned i=0;i<table.size();++i) table[i]=bytes[i]/255.f;
            enabled=true;
        }
    };
}
