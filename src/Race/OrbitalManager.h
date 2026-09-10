#pragma once

#include "../Camera/BaseCamera.h"
#include "../Scene/GlobalLight.h"
#include <Shared/HRZ/TrackSky.h>

namespace OpenNFS {
    class OrbitalManager {
      public:
        explicit OrbitalManager();
        void Configure(LibOpenNFS::Shared::TrackSky const *sky, bool night, bool weather);
        void Update(BaseCamera const &camera) const;
        [[nodiscard]] GlobalLight *GetActiveGlobalLight() const;

        static constexpr float SKYDOME_RADIUS{200.f};
      private:
        std::unique_ptr<GlobalLight> m_sun;
    };
} // namespace OpenNFS
