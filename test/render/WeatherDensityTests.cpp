#include "../../src/Renderer/NFS3/WeatherDensity.h"
#include "../../src/Renderer/NFS3/WeatherParticles.h"
#include "../../src/Renderer/NFS3/WeatherProjection.h"
#include "../../src/Renderer/NFS3/WeatherGeometry.h"
#include "../../src/Renderer/NFS3/WeatherDrops.h"
#include "../../src/Renderer/NFS3/WeatherDraw.h"
#include "../../src/Renderer/NFS3/WeatherSystem.h"
#include "../../src/Renderer/NFS3/WeatherShelter.h"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::NFS3;
    try {
        auto require = [](bool value, char const *message) { if (!value) throw std::runtime_error(message); };
        WeatherProjection view{{1,0,0,0,1,0,0,0,1}, {}, 320,-240,320,240,10,0,640,0,480};
        auto const centre = ProjectWeatherPoint({0,0,2}, view);
        require(centre.x == 320 && centre.y == 240 && centre.depth == 2 && centre.reciprocalDepth == .5f && centre.clip == 0,
                "perspective centre and reciprocal depth");
        require(ProjectWeatherPoint({-2,0,2}, view).clip == 0 && ProjectWeatherPoint({-3,0,2}, view).clip == 1,
                "left clip boundary is inclusive");
        require(ProjectWeatherPoint({0,0,-2}, view).clip == 16, "behind-camera rejection");
        auto const unitDepth = ProjectWeatherPoint({0,0,1}, view);
        require(unitDepth.depth == 1.f/65535.f && unitDepth.clip == 16, "original depth-one special case");
        ParticleHistory trail;
        auto const firstTriangle = RainTriangle({100,100,10,.1f,0}, trail, view);
        require(firstTriangle[0].x == 100 && firstTriangle[1].x == 100 && firstTriangle[2].x == 102,
                "first rain sample initializes history without a long trail");
        auto const nextTriangle = RainTriangle({110,120,10,.1f,0}, trail, view);
        require(nextTriangle[0].x == 105 && nextTriangle[0].y == 110 && trail.screenX == 105 && trail.screenY == 110,
                "rain trail averages previous and current screen positions");
        auto const snow = SnowQuad({100,100,10,.1f,0}, view);
        require(snow[0].x == 100 && snow[1].x == 106 && snow[2].y == 106 && snow[3].x == 100,
                "snow quad has original top-left anchor and depth-scaled size");
        require(SnowQuad({100,100,20,.05f,0}, view)[1].x == 101, "distant snow retains one pixel size");
        WeatherCycle cycle({64, 64, 64, 64}, 100);
        require(cycle.Density(800, 163) == 800, "on interval");
        require(cycle.Density(800, 196) == 400, "fade out");
        require(cycle.Density(800, 228) == 0, "off boundary");
        require(cycle.Density(800, 324) == 400, "fade in");
        require(cycle.Density(800, 400) == 800 && cycle.StartTick() == 400, "late observation resets cycle to current tick");
        require(cycle.Density(800, 463) == 800, "new cycle retains full on interval");
        WeatherCycle continuous({0, 0, 0, 0});
        require(continuous.Density(800, 1000000) == 800 && continuous.StartTick() == 0, "zero timing stays on");
        require(WeatherSectionDensity(800, 100, 0, 0, 0, 0, 1000) == 800, "equal endpoints enable whole track");
        require(WeatherSectionDensity(800, 105, 100, 200, 10, 0, 1000) == 400, "section fade in");
        require(WeatherSectionDensity(800, 195, 100, 200, 10, 0, 1000) == 400, "section fade out");
        require(WeatherSectionDensity(800, 50, 900, 100, 10, 0, 1000) == 800, "section crosses lap seam");
        require(WeatherSectionDensity(800, 500, 900, 100, 10, 0, 1000) == 0, "outside wrapped section");
        Random random({1, 2, 3, 4, 5, 6});
        WeatherParticles particles;
        auto const initial = random.GetState();
        particles.Initialize(Precipitation::None, random);
        require(particles.MaximumDensity() == 0 && random.GetState() == initial, "dry weather consumes no random draws");
        for (auto type : {Precipitation::Rain, Precipitation::Snow}) {
            particles.Initialize(type, random);
            require(particles.MaximumDensity() == (type == Precipitation::Rain ? 400 : 800), "original active particle counts");
            auto const bounds = particles.Bounds();
            for (unsigned view = 0; view < particles.ViewCount; ++view) {
                auto const &field = particles.Field(view);
                for (unsigned i = 0; i < field.Capacity; ++i) {
                    auto const &p = field.positions[i];
                    require(p.x >= -bounds.halfWidth && p.x < bounds.halfWidth &&
                            p.z >= -bounds.halfWidth && p.z < bounds.halfWidth &&
                            p.y >= bounds.bottom && p.y < bounds.top, "all 800 particles initialize within each view's bounds");
                    auto const &h = field.history[i];
                    require(h.screenX == -1 && h.screenY == -1 && !h.sheltered && !h.projected,
                            "initialization clears projection history");
                }
            }
        }
        particles.Initialize(Precipitation::Rain, random, 10);
        auto const first = particles.Field(0).positions[0];
        auto const unused = particles.Field(0).positions[400];
        auto const secondView = particles.Field(1).positions[0];
        auto const beforeMovement = random.GetState();
        particles.Advance(0, 11, {}, 400, false, random);
        require(particles.LastUpdate(0) == 10 && particles.Field(0).positions[0].y == first.y,
                "one elapsed tick does not move rain");
        particles.Advance(0, 30, {}, 0, false, random);
        require(particles.LastUpdate(0) == 30 && particles.Field(0).positions[0].y == first.y - 1.1999969482421875f,
                "delayed zero-density update still translates configured particles exactly once");
        require(particles.Field(0).positions[400].y == unused.y && particles.Field(1).positions[0].y == secondView.y,
                "rain moves only its configured maximum in the selected view");
        require(random.GetState() == beforeMovement, "zero density skips respawn random draws");
        WeatherDrops drops;
        auto const beforeDisabled = random.GetState();
        require(!drops.Spawn(0, Precipitation::Rain, {1,2,10}, view, true, random) && random.GetState() == beforeDisabled,
                "disabled screen drops consume no random draws");
        require(drops.Spawn(0, Precipitation::Rain, {1,2,10}, view, false, random), "first free drop slot is allocated");
        auto const drop = drops.Drops(0)[0];
        require(drop.remainingUpdates >= 13 && drop.remainingUpdates <= 16 && drop.size >= .1f && drop.size <= .2f,
                "original rain drop lifetime and size range");
        drops.Advance(0);
        require(drops.Drops(0)[0].remainingUpdates == drop.remainingUpdates - 1 && drops.Drops(1)[0].remainingUpdates == 0,
                "drop aging belongs to the selected view");
        for (auto &occupied : drops.Drops(0)) occupied.remainingUpdates = 1;
        auto const beforeFull = random.GetState();
        require(!drops.Spawn(0, Precipitation::Snow, {}, view, false, random) && random.GetState() == beforeFull,
                "full drop pool rejects allocation without consuming randomness");
        drops.Advance(0);
        require(drops.Spawn(0, Precipitation::Snow, {}, view, false, random), "expired slots can be reused");
        WeatherPoint impactPosition{1, 2, 1};
        ParticleHistory impactHistory;
        WeatherDrops impactDrops;
        auto const impact = DrawWeatherParticle(Precipitation::Rain, 0, impactPosition, impactHistory,
            {320,240,1,1,0}, {}, view, impactDrops, false, true, random);
        require(impact.vertexCount == 0 && impact.sound && impact.sound->pan == 0x3fff &&
                impact.sound->sample < 4 && impact.sound->volume >= 90 && impact.sound->volume < 120,
                "near rain creates a screen drop and split-screen impact sound");
        require(impactPosition.y == 15 && !impactHistory.projected,
                "impact respawns rain at the field top and clears its trail");
        impactHistory.sheltered = true;
        auto const beforeShelter = random.GetState();
        auto const hidden = DrawWeatherParticle(Precipitation::Rain, 0, impactPosition, impactHistory,
            {320,240,1,1,0}, {}, view, impactDrops, false, false, random);
        require(!hidden.vertexCount && !hidden.sound && random.GetState() == beforeShelter,
                "sheltered particles produce neither geometry nor sound nor random draws");
        WeatherSettings settings;
        settings.type = Precipitation::Rain;
        auto hsSettings=settings;
        hsSettings.game=OpenNFS::WeatherEffects::ParticleGame::HighStakes;
        WeatherSystem fullHS(hsSettings,{1,2,3,4,5,6});
        hsSettings.densityPercent=25;
        WeatherSystem sparseHS(hsSettings,{1,2,3,4,5,6});
        WeatherFrameInput hsFrame;
        hsFrame.tick=2;
        hsFrame.cameraPosition={1000,1000,1000}; // Force edge respawn before drawing.
        require(fullHS.Frame(hsFrame).density==400 && sparseHS.Frame(hsFrame).density==100,
                "HS drawing density applies the track percentage");
        require(fullHS.RandomState()==sparseHS.RandomState(),"HS percentage must not reduce movement or respawn RNG consumption");
        for (unsigned i=0;i<800;++i) {
            auto const &a=fullHS.Particles().Field(0).positions[i];
            auto const &b=sparseHS.Particles().Field(0).positions[i];
            require(a.x==b.x && a.y==b.y && a.z==b.z,"HS percentage leaves particle simulation unchanged");
        }
        WeatherSystem system(settings, {1,2,3,4,5,6});
        WeatherFrameInput frame;
        frame.camera = view;
        frame.projection = view;
        frame.cameraPosition = {100, 20, 200};
        frame.resetView = true;
        frame.dropsDisabled = true;
        frame.quality = 2;
        auto const initialFrame = system.Frame(frame);
        require(initialFrame.density == 100 && initialFrame.rainIntensityPercent == 25,
                "frame controller applies quality before rain ambience density");
        auto const untouched = system.Particles().Field(1).positions[0];
        frame.resetView = false;
        frame.tick = 2;
        auto const advancedFrame = system.Frame(frame);
        require(system.Particles().LastUpdate(0) == 2 && system.Particles().LastUpdate(1) == 0 &&
                system.Particles().Field(1).positions[0].x == untouched.x,
                "frame controller updates only its selected view");
        auto const beforeInactive = system.RandomState();
        frame.enabled = false;
        frame.tick = 100;
        require(system.Frame(frame).density == 0 && system.RandomState() == beforeInactive &&
                system.Particles().LastUpdate(0) == 2, "disabled view does not advance weather");
        auto const shelter=QueryWeatherShelter({1,0,0},{0,0,1},{0,0,0},{127,0,0},{0,0,127},7,8,false);
        require(shelter.row==1 && shelter.rightSide, "weather shelter looks two rows ahead across the lap seam");
        auto const reversedShelter=QueryWeatherShelter({0,0,0},{0,0,1},{0,0,0},{127,0,0},{0,0,127},0,8,true);
        require(reversedShelter.row==6 && !reversedShelter.rightSide, "reverse shelter looks backward and centre belongs to left side");
        require(WeatherSheltered(0x20,true) && WeatherSheltered(0x02,false), "missing side flags fall back to the opposite side");
        require(!WeatherSheltered(0x21,true) && !WeatherSheltered(0x12,false), "present uncovered side overrides covered opposite side");
        std::cout << "Original NFS3 precipitation density tests passed\n";
    } catch (std::exception const &e) { std::cerr << e.what() << '\n'; return 1; }
}
