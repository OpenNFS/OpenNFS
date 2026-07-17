#include "../../src/Renderer/NFS4/HorizonProjection.h"
#include "../../src/Renderer/CloudDome.h"
#include "../../src/Renderer/SunGeometry.h"
#include "../../src/Renderer/FogRegions.h"
#include "../../src/Renderer/NFS3/FogDistance.h"
#include "../../src/Renderer/NFS4/FogDistance.h"
#include "../../src/Renderer/NFS4/FogMode.h"
#include "../../src/Renderer/NFS4/WeatherShelter.h"
#include "../../src/Renderer/GlideFog.h"
#include <initializer_list>
#include "../../src/Renderer/NFS3/WeatherDrops.h"
#include "../../src/Renderer/NFS3/WeatherDraw.h"
#include "../../src/Renderer/NFS3/WeatherShelter.h"
#include "../../src/Renderer/NFS3/WeatherGeometry.h"
#include "../../src/Renderer/NFS3/WeatherProjection.h"
#include "../../src/Util/NFS3FixedTrig.h"
#include "../../src/Renderer/NFS3/WeatherParticles.h"
#include "../../src/Util/NFS3Random.h"
#include "../../src/Renderer/NFS3/WeatherDensity.h"
#include "../../lib/LibOpenNFS/Shared/HRZ/TrackLighting.h"

#ifdef _WIN32
#define SKY_EXPORT extern "C" __declspec(dllexport)
#else
#define SKY_EXPORT extern "C"
#endif

SKY_EXPORT void glideFog(float density, unsigned char *output) {
    auto const table=OpenNFS::GlideFog::Generate(density);
    std::copy(table.begin(),table.end(),output);
}

SKY_EXPORT bool cloudFogHS(int mode, bool supported, bool trackFog) {
    using namespace OpenNFS::NFS4;
    return CloudFogEnabled(EffectiveFogMode(static_cast<FogMode>(mode),supported),trackFog);
}

SKY_EXPORT bool weatherShelterHS(float const *camera, float const *roads, unsigned char const *flags,
                               int row, int count, bool reverse, bool polygonCovered) {
    using namespace OpenNFS::NFS4;
    auto vector=[](float const *p) { return WeatherVector{p[0],p[1],p[2]}; };
    int const selected=WeatherShelterRow(vector(camera+3),vector(roads+row*9+3),row,count,reverse);
    return WeatherSheltered(vector(camera),vector(roads+selected*9),vector(roads+selected*9+6),
                            flags[selected*2],flags[selected*2+1],polygonCovered);
}

SKY_EXPORT void skyFog(int density,float radius,float horizonAmount,int *output) {
    output[0]=OpenNFS::NFS3::FogDistance::SkyScale(radius,horizonAmount);
    output[1]=OpenNFS::NFS3::FogDistance::ScaledRange(density,output[0]);
}

SKY_EXPORT void fogDistance(int const *densities, int const *enabled, unsigned count, int *output) {
    OpenNFS::NFS3::FogDistance fog;
    for (unsigned i=0;i<count;++i) {
        auto const range=fog.SetDensity(densities[i],enabled[i]!=0);
        *output++=range.has_value();
        *output++=range.value_or(0);
        *output++=fog.Density();
    }
}

static void EvaluateRegions(int slice,int const *data,unsigned count,int *output,OpenNFS::Fog::ZeroDensityRegions policy) {
    using namespace OpenNFS::Fog;
    auto sample=[](int const *p) { return FogSample{{static_cast<std::uint8_t>(p[0]),
        static_cast<std::uint8_t>(p[1]),static_cast<std::uint8_t>(p[2])},p[3]}; };
    auto const fallback=sample(data); data+=4;
    std::vector<FogRegion> regions;
    for (unsigned i=0;i<count;++i,data+=15)
        regions.push_back({sample(data),sample(data+4),sample(data+8),data[12],data[13],data[14]});
    auto const result=EvaluateFogRegions(slice,fallback,regions,policy);
    for (unsigned i=0;i<3;++i) output[i]=result.colour[i];
    output[3]=result.density;
}

SKY_EXPORT void fogRegions(int slice,int const *data,unsigned count,int *output) {
    EvaluateRegions(slice,data,count,output,OpenNFS::Fog::ZeroDensityRegions::Include);
}

SKY_EXPORT void fogRegionsHS(int slice,int const *data,unsigned count,int *output) {
    EvaluateRegions(slice,data,count,output,OpenNFS::Fog::ZeroDensityRegions::Ignore);
}

SKY_EXPORT int fogRangeHS(int density) { return OpenNFS::NFS4::FogDistance::WorldRange(density); }

SKY_EXPORT void glideFogHS(int command,unsigned char *output) {
    int const range=OpenNFS::NFS4::FogDistance::GlideRange(command);
    auto const table=range ? OpenNFS::GlideFog::Generate(1.f/float(range)) : OpenNFS::GlideFog::Table{};
    std::copy(table.begin(),table.end(),output);
}

SKY_EXPORT bool sunQuad(float const *input,float *output,bool rotates) {
    auto const quad=OpenNFS::MakeSunQuad({input[0],input[1],input[2]},
        {input[3],input[4],input[5]},input[6],rotates);
    if (!quad) return false;
    for (unsigned i=0;i<4;++i) for (unsigned axis=0;axis<3;++axis) output[i*3+axis]=(*quad)[i][axis];
    return true;
}

SKY_EXPORT void cloudDome(unsigned brightness, unsigned variance, float const *settings, unsigned *seed,
                          float *positions, float *uv, unsigned *colours) {
    OpenNFS::NFS4::MusicRandom random;
    std::copy_n(seed,6,random.state.begin());
    auto const dome=OpenNFS::Clouds::CloudDome::Generate(
        {brightness,variance,settings[0],settings[1],settings[2],settings[3],settings[4]},random);
    for (unsigned i=0;i<dome.positions.size();++i) {
        for (unsigned axis=0;axis<3;++axis) {
            positions[i*3+axis]=dome.positions[i][axis];
            uv[i*3+axis]=axis<2 ? dome.textureCoordinates[i][axis] : 0;
        }
        colours[i]=dome.colours[i];
    }
    std::copy(random.state.begin(),random.state.end(),seed);
}

SKY_EXPORT void cloudDomeNFS3(unsigned brightness, unsigned variance, float const *settings, unsigned *seed,
                              float *positions, unsigned *colours, bool fixedAlpha) {
    OpenNFS::NFS4::MusicRandom random;
    std::copy_n(seed,6,random.state.begin());
    auto const dome=OpenNFS::Clouds::CloudDome::Generate(
        {brightness,variance,settings[0],settings[1],settings[2],1,1},random,OpenNFS::Clouds::Game::NFS3,fixedAlpha);
    for (unsigned i=0;i<dome.positions.size();++i) {
        for (unsigned axis=0;axis<3;++axis) positions[i*3+axis]=dome.positions[i][axis];
        colours[i]=dome.colours[i];
    }
    std::copy(random.state.begin(),random.state.end(),seed);
}

SKY_EXPORT bool weatherShelter(float const *camera, int const *centre, signed char const *directions,
                              unsigned char const *flags, int row, int count, bool reverse) {
    using namespace OpenNFS::NFS3;
    auto const query=QueryWeatherShelter({camera[0],camera[1],camera[2]},{camera[3],camera[4],camera[5]},
        {centre[0],centre[1],centre[2]}, {directions[0],directions[1],directions[2]},
        {directions[3],directions[4],directions[5]},row,count,reverse);
    return WeatherSheltered(flags[query.row],query.rightSide);
}

SKY_EXPORT void resetWeatherView(bool snow, bool sheltered, unsigned view, float const *camera, unsigned *state, float *output) {
    using namespace OpenNFS::NFS3;
    Random random({state[0],state[1],state[2],state[3],state[4],state[5]});
    WeatherParticles particles;
    particles.Initialize(snow ? Precipitation::Snow : Precipitation::Rain, random);
    particles.ResetView(view, {camera[0],camera[1],camera[2]}, sheltered, random);
    for (unsigned v=0;v<2;++v) for (auto const &position : particles.Field(v).positions) {
        *output++=position.x; *output++=position.y; *output++=position.z;
    }
    for (unsigned i=0;i<6;++i) state[i]=random.GetState()[i];
}

SKY_EXPORT unsigned weatherDraw(bool snow, bool disabled, bool split, unsigned view, float *data,
                               unsigned *state, float *output) {
    using namespace OpenNFS::NFS3;
    Random random({state[0],state[1],state[2],state[3],state[4],state[5]});
    WeatherProjection camera;
    camera.basis={1,0,0,0,1,0,0,0,1};
    camera.maximumReciprocalDepth=10; camera.right=640; camera.bottom=480;
    WeatherDrops drops;
    WeatherPoint position{data[0],data[1],data[2]};
    ParticleHistory history{data[3],data[4],data[5]!=0,data[6]!=0};
    ProjectedWeatherPoint projected{data[7],data[8],data[9],data[10],static_cast<std::uint8_t>(data[11])};
    auto const result=DrawWeatherParticle(snow ? Precipitation::Snow : Precipitation::Rain,view,position,history,
        projected,{data[12],data[13],data[14]},camera,drops,disabled,split,random);
    data[0]=position.x; data[1]=position.y; data[2]=position.z;
    data[3]=history.screenX; data[4]=history.screenY; data[5]=history.sheltered; data[6]=history.projected;
    for (auto const &v : result.vertices) {
        *output++=v.x; *output++=v.y; *output++=v.depth; *output++=v.reciprocalDepth; *output++=v.clip;
    }
    auto const &drop=drops.Drops(view)[0];
    *output++=drop.x; *output++=drop.y; *output++=static_cast<float>(drop.remainingUpdates);
    *output++=drop.size; *output++=drop.phase;
    *output++=result.sound.has_value();
    *output++=result.sound ? result.sound->sample : 0;
    *output++=result.sound ? result.sound->volume : 0;
    *output++=result.sound ? result.sound->pan : 0;
    for (unsigned i=0;i<6;++i) state[i]=random.GetState()[i];
    return result.vertexCount;
}

SKY_EXPORT unsigned weatherDropQuad(bool snow, float const *data, float *output) {
    using namespace OpenNFS::NFS3;
    WeatherProjection view;
    view.scaleX=320; view.scaleY=240; view.centreX=320; view.centreY=240;
    view.maximumReciprocalDepth=10; view.right=640; view.bottom=480;
    auto const result=DropQuad({data[0],data[1],static_cast<int>(data[2]),data[3],data[4]},
                              snow ? Precipitation::Snow : Precipitation::Rain,view);
    for (auto const &v : result.vertices) {
        *output++=v.x; *output++=v.y; *output++=v.depth; *output++=v.reciprocalDepth; *output++=v.clip;
    }
    return result.colour;
}

SKY_EXPORT void projectHorizon(float const *input, float *output) {
    auto const projection=OpenNFS::NFS4::ProjectHorizon(
        {input[0],input[1],input[2]},input[3],input[4],input[5],input[6]);
    unsigned i=0;
    for (auto const point : {projection.bottom,projection.top,projection.next})
        for (unsigned axis=0; axis<3; ++axis) output[i++]=point[axis];
    output[9]=projection.phase;
}

SKY_EXPORT unsigned ambientColour(unsigned colour, int red, int green, int blue) {
    return LibOpenNFS::Shared::ApplyNFS4Ambient(colour, {{red, green, blue}});
}

SKY_EXPORT unsigned nfs3AmbientColour(unsigned colour, int red, int green, int blue) {
    return LibOpenNFS::Shared::ApplyNFS3Ambient(colour, {{red, green, blue}});
}

SKY_EXPORT int weatherCycle(int const *durations, int *startTick, int tick, int maximum) {
    OpenNFS::NFS3::WeatherCycle cycle({durations[0], durations[1], durations[2], durations[3]}, *startTick);
    int const result = cycle.Density(maximum, tick);
    *startTick = cycle.StartTick();
    return result;
}
SKY_EXPORT int weatherSection(int maximum, int slice, int start, int end, int fade, int offset, int roadSlices) {
    return OpenNFS::NFS3::WeatherSectionDensity(maximum, slice, start, end, fade, offset, roadSlices);
}

SKY_EXPORT unsigned nfs3Random(unsigned *state) {
    OpenNFS::NFS3::Random random({state[0], state[1], state[2], state[3], state[4], state[5]});
    unsigned const result = random.Next();
    for (unsigned i = 0; i < 6; ++i) state[i] = random.GetState()[i];
    return result;
}

SKY_EXPORT void initializeWeatherParticles(int type, unsigned *state, float *positions, float *history) {
    OpenNFS::NFS3::Random random({state[0], state[1], state[2], state[3], state[4], state[5]});
    OpenNFS::NFS3::WeatherParticles particles;
    particles.Initialize(static_cast<OpenNFS::NFS3::Precipitation>(type), random);
    for (unsigned view = 0; view < particles.ViewCount; ++view) {
        auto const &field = particles.Field(view);
        for (unsigned i = 0; i < field.Capacity; ++i) {
            *positions++ = field.positions[i].x;
            *positions++ = field.positions[i].y;
            *positions++ = field.positions[i].z;
            *history++ = field.history[i].screenX;
            *history++ = field.history[i].screenY;
            *history++ = field.history[i].sheltered;
            *history++ = field.history[i].projected;
        }
    }
    for (unsigned i = 0; i < 6; ++i) state[i] = random.GetState()[i];
}

namespace {
    struct WeatherProbe {
        OpenNFS::NFS3::Random random;
        OpenNFS::NFS3::WeatherParticles particles;
        explicit WeatherProbe(unsigned const *state, int type = 1, OpenNFS::WeatherEffects::ParticleGame game=OpenNFS::WeatherEffects::ParticleGame::NFS3)
            : random({state[0], state[1], state[2], state[3], state[4], state[5]}), particles(game) {
            particles.Initialize(static_cast<OpenNFS::NFS3::Precipitation>(type), random);
        }
    };
}
SKY_EXPORT void destroyWeatherParticles(void *handle) { delete static_cast<WeatherProbe *>(handle); }
SKY_EXPORT void advanceWeatherParticles(void *handle, unsigned view, int tick, float const *camera, unsigned density, bool sheltered) {
    auto &probe = *static_cast<WeatherProbe *>(handle);
    probe.particles.Advance(view, tick, {camera[0], camera[1], camera[2]}, density, sheltered, probe.random);
}
SKY_EXPORT void readWeatherParticles(void *handle, float *positions, float *history, unsigned *state, int *clocks) {
    auto const &probe = *static_cast<WeatherProbe *>(handle);
    for (unsigned view = 0; view < probe.particles.ViewCount; ++view) {
        auto const &field = probe.particles.Field(view);
        clocks[view] = probe.particles.LastUpdate(view);
        for (unsigned i = 0; i < field.Capacity; ++i) {
            *positions++ = field.positions[i].x;
            *positions++ = field.positions[i].y;
            *positions++ = field.positions[i].z;
            *history++ = field.history[i].screenX;
            *history++ = field.history[i].screenY;
            *history++ = field.history[i].sheltered;
            *history++ = field.history[i].projected;
        }
    }
    for (unsigned i = 0; i < 6; ++i) state[i] = probe.random.GetState()[i];
}

SKY_EXPORT int fixedSine(unsigned angle) { return OpenNFS::NFS3::FixedSine(angle); }
SKY_EXPORT int fixedCosine(unsigned angle) { return OpenNFS::NFS3::FixedCosine(angle); }

SKY_EXPORT void *createWeatherParticlesHS(unsigned const *state, int type) {
    return new WeatherProbe(state,type,OpenNFS::WeatherEffects::ParticleGame::HighStakes);
}

SKY_EXPORT void *createWeatherParticles(unsigned const *state, int type) { return new WeatherProbe(state, type); }

SKY_EXPORT void projectWeather(float const *point, float const *parameters, float *output) {
    OpenNFS::NFS3::WeatherProjection view;
    for (unsigned i = 0; i < 9; ++i) view.basis[i] = parameters[i];
    view.translation = {parameters[9],parameters[10],parameters[11]};
    view.scaleX=parameters[12]; view.scaleY=parameters[13]; view.centreX=parameters[14]; view.centreY=parameters[15];
    view.maximumReciprocalDepth=parameters[16]; view.left=parameters[17]; view.right=parameters[18];
    view.top=parameters[19]; view.bottom=parameters[20];
    auto const projected=OpenNFS::NFS3::ProjectWeatherPoint({point[0],point[1],point[2]},view);
    output[0]=projected.x; output[1]=projected.y; output[2]=projected.depth;
    output[3]=projected.reciprocalDepth; output[4]=projected.clip;
}

SKY_EXPORT void weatherGeometry(bool snow, float const *point, float *history, float *output) {
    OpenNFS::NFS3::WeatherProjection view;
    view.maximumReciprocalDepth=10; view.left=0; view.right=640; view.top=0; view.bottom=480;
    OpenNFS::NFS3::ProjectedWeatherPoint current{point[0],point[1],point[2],point[3],0};
    OpenNFS::NFS3::ParticleHistory previous{history[0],history[1],false,history[2]!=0};
    auto write = [&](auto const &vertices) {
        for (auto const &v : vertices) {
            *output++=v.x; *output++=v.y; *output++=v.depth; *output++=v.reciprocalDepth; *output++=v.clip;
        }
    };
    if (snow) write(OpenNFS::NFS3::SnowQuad(current,view));
    else write(OpenNFS::NFS3::RainTriangle(current,previous,view));
    history[0]=previous.screenX; history[1]=previous.screenY; history[2]=previous.projected;
}

SKY_EXPORT bool spawnWeatherDrop(bool snow, bool disabled, unsigned view, float const *point, float const *transform,
                                int const *lifetimes, unsigned *state, float *output) {
    OpenNFS::NFS3::WeatherDrops drops;
    auto &pool = drops.Drops(view);
    for (unsigned i=0; i<pool.size(); ++i) pool[i].remainingUpdates=lifetimes[i];
    OpenNFS::NFS3::Random random({state[0],state[1],state[2],state[3],state[4],state[5]});
    OpenNFS::NFS3::WeatherProjection camera;
    for (unsigned i=0; i<9; ++i) camera.basis[i]=transform[i];
    camera.translation={transform[9],transform[10],transform[11]};
    bool const result=drops.Spawn(view,snow ? OpenNFS::NFS3::Precipitation::Snow : OpenNFS::NFS3::Precipitation::Rain,
                                 {point[0],point[1],point[2]},camera,disabled,random);
    for (auto const &drop : pool) {
        *output++=drop.x; *output++=drop.y; *output++=static_cast<float>(drop.remainingUpdates);
        *output++=drop.size; *output++=drop.phase;
    }
    for (unsigned i=0; i<6; ++i) state[i]=random.GetState()[i];
    return result;
}
