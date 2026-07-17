#pragma once

namespace OpenNFS::NFS4 {
    enum class FogMode { Disabled, Full, ExcludeClouds };

    // 00442760 gates the saved mode on the selected driver's FogSupport.
    inline FogMode EffectiveFogMode(FogMode selected, bool driverSupportsFog) {
        return driverSupportsFog ? selected : FogMode::Disabled;
    }

    // 004ce1a0 excludes clouds in mode 2 even when the track requests fog.
    inline bool CloudFogEnabled(FogMode mode, bool trackCloudFog) {
        return trackCloudFog && mode!=FogMode::Disabled && mode!=FogMode::ExcludeClouds;
    }
}
