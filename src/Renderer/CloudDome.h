#pragma once

#include "../Audio/NFS4/MusicSelection.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <glm/vec3.hpp>
#include <glm/vec2.hpp>
#include "../../lib/LibOpenNFS/Shared/HRZ/TrackClouds.h"

namespace OpenNFS::Clouds {
    using Game = LibOpenNFS::Shared::CloudFormat;
    using CloudDomeSettings = LibOpenNFS::Shared::TrackClouds;

    // Original 004c95a0: a fixed grid with in-place, ordered smoothing.
    // Keeping generation separate from drawing allows both original and enhanced skies.
    struct CloudDome {
        static constexpr int Side = 13;
        static constexpr int SmoothingPasses = 20;
        static constexpr float GridSpacing = 450;
        static constexpr float GridOrigin = -3000;
        std::array<glm::vec3, Side * Side> positions{};
        std::array<glm::vec2, Side * Side> textureCoordinates{};
        std::array<std::uint32_t, Side * Side> colours{};

        static CloudDome Generate(CloudDomeSettings settings, NFS4::MusicRandom &random,
                                  Game game=Game::HighStakes, bool fixedAlpha=false) {
            settings.brightness = std::min(settings.brightness, 255u);
            settings.variance = std::min(settings.variance, settings.brightness);
            CloudDome result;
            std::array<float, Side * Side> light{};
            constexpr double OriginalTurnRadians = 6.283184714;
            for (int z=0; z<Side; ++z) for (int x=0; x<Side; ++x) {
                int const i=x*Side+z;
                auto &p=result.positions[i];
                p={GridOrigin+x*GridSpacing, 0, GridOrigin+z*GridSpacing};
                result.textureCoordinates[i]={x*settings.uScale,z*settings.vScale};
                light[i]=static_cast<float>(settings.brightness - (settings.variance ? random.Next()%settings.variance : 0));
                float const radius=std::sqrt(p.x*p.x+p.z*p.z);
                float const phase=radius*.25f*static_cast<float>(1.0/3000.0);
                p.y=static_cast<float>(std::cos(double(phase)*OriginalTurnRadians)*settings.height+settings.offset);
            }
            for (auto &value : light) {
                float const centred=(value-128.f)/128.f;
                value=(std::copysign(std::sqrt(std::abs(centred)),centred)+1.f)*.5f*255.f;
            }
            for (int pass=0; pass<SmoothingPasses; ++pass)
                for (int z=0; z<Side; ++z) for (int x=0; x<Side; ++x) {
                    int const i=x*Side+z;
                    float sum=0, count=0;
                    for (int dz=-2; dz<=2; ++dz) for (int dx=-2; dx<=2; ++dx) {
                        if ((!dx && !dz) || x+dx<0 || x+dx>=Side || z+dz<0 || z+dz>=Side) continue;
                        float const neighbour=light[(x+dx)*Side+z+dz];
                        float const weight=std::abs(neighbour-128.f)/128.f;
                        // NFS3 keeps the difference on the x87 stack through both
                        // multiplications; HS first stores the squared weight.
                        if (game==Game::NFS3) sum+=((neighbour-light[i])*weight)*weight;
                        else sum+=(neighbour-light[i])*(weight*weight);
                        count+=1.f;
                    }
                    float const change=sum/count;
                    if (std::abs(change)!=0) light[i]=std::clamp(light[i]+change*.5f,0.f,float(settings.brightness));
                }
            for (int i=0; i<Side*Side; ++i) {
                // 00546c28 temporarily selects truncation before FISTP.
                auto const shade=static_cast<std::uint32_t>(light[i]);
                result.colours[i]=shade*0x01010101u;
                if (game==Game::NFS3 && fixedAlpha)
                    result.colours[i]=(result.colours[i]&0x00ffffffu)|((settings.brightness-settings.variance/2)<<24);
                result.positions[i].y-=(settings.height*.5f*settings.nimbus)*(light[i]*(1.f/255.f));
            }
            return result;
        }
    };
}
