#include <unordered_set>
#include "../Camera/RearView.h"
#include "Renderer.h"

#include "../Race/Agents/RacerAgent.h"
#include "../Race/OrbitalManager.h"
#include "../Race/SkidMarkSystem.h"
#include <backends/imgui_impl_opengl3.h>
#include <implot.h>
#include <Shared/HRZ/TrackSky.h>
#include "../Physics/NFS3/NFS3RoadGeometry.h"
#include "NFS3/WeatherShelter.h"
#include "FogRegions.h"
#include "NFS4/FogDistance.h"
#include "NFS4/FogMode.h"
#include "NFS4/WeatherShelter.h"

namespace OpenNFS {
    Renderer::Renderer(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &onfsLogger,
                       std::vector<NfsAssetList> installedNFS, std::shared_ptr<Track> const &currentTrack,
                       std::shared_ptr<BulletDebugDrawer> const &debugDrawer)
        : m_window(window), m_logger(onfsLogger), m_nfsAssetList(std::move(installedNFS)), m_track(currentTrack),
          m_skyRenderer(currentTrack->Assets().sky), m_debugRenderer(debugDrawer) {
        LOG(DEBUG) << "Renderer Initialised";
        if (currentTrack->Assets().sky) m_carRenderer.SetEnvironmentMap(currentTrack->Assets().sky->reflection);
        if (currentTrack->Assets().nfsVersion == NFSVersion::NFS_4) {
            try {
                m_skidMarkRenderer.LoadOriginalTextures(std::filesystem::path(currentTrack->Assets().basePath).parent_path().parent_path() / "gameart/sfx.fsh");
            } catch (std::exception const &error) { LOG(WARNING) << "Skid textures unavailable: " << error.what(); }
        }
        if (currentTrack->Assets().nfsVersion == NFSVersion::NFS_3) {
            try {
                m_skidMarkRenderer.LoadOriginalTextures(std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/render/pc/sfx.fsh", false);
            } catch (std::exception const &error) { LOG(WARNING) << "Skid textures unavailable: " << error.what(); }
        }
        bool const highStakes=currentTrack->Assets().nfsVersion==NFSVersion::NFS_4;
        if ((currentTrack->Assets().nfsVersion == NFSVersion::NFS_3 || highStakes) && currentTrack->Assets().conditions.weather && currentTrack->Assets().sky &&
            currentTrack->Assets().sky->weather.type != LibOpenNFS::Shared::TrackPrecipitation::None) {
            auto const &source = currentTrack->Assets().sky->weather;
            NFS3::WeatherSettings settings;
            settings.game=highStakes ? WeatherEffects::ParticleGame::HighStakes : WeatherEffects::ParticleGame::NFS3;
            settings.densityPercent=source.densityPercent;
            settings.type = source.type == LibOpenNFS::Shared::TrackPrecipitation::Snow ? NFS3::Precipitation::Snow : NFS3::Precipitation::Rain;
            settings.cycleDurations = {source.stayTimeOn,source.fadeTimeOff,source.stayTimeOff,source.fadeTimeOn};
            settings.startSlice=source.startSlice; settings.endSlice=source.endSlice; settings.fadeSlices=source.fade;
            settings.roadSlices=static_cast<int>(currentTrack->Assets().virtualRoad.size());
            try {
                m_weatherRenderer.Load(std::filesystem::path(RESOURCE_PATH) /
                    (highStakes ? "NFS_4/data/gameart/weather.fsh" : "NFS_3/gamedata/render/pc/weather.fsh"), settings.type);
                // Isolated deterministic presentation stream; original shared
                // race-wide RNG ownership has not yet been integrated.
                m_weather=std::make_unique<NFS3::WeatherSystem>(settings,
                    NFS3::Random::State{4063039062u,2284922601u,3324304687u,117621916u,2654289789u,1876900708u});
            } catch (std::exception const &error) { LOG(WARNING) << "Weather unavailable: " << error.what(); }
        }
    }

    void Renderer::_RenderWeather(BaseCamera const &camera, float elapsed) {
        m_weatherSounds.clear();
        m_rainIntensity=0;
        if (!m_weather) return;
        GLint viewport[4]; glGetIntegerv(GL_VIEWPORT,viewport);
        float const width=static_cast<float>(viewport[2]), height=static_cast<float>(viewport[3]);
        if (width <= 0 || height <= 0) return;
        NFS3::WeatherFrameInput input;
        input.tick=static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<double>(elapsed)*64.0));
        input.cameraPosition={-camera.position.x,camera.position.y,camera.position.z};
        auto &projection=input.camera;
        // OpenNFS reflects original world X and looks down camera -Z. The
        // recovered projection uses positive depth and top-down screen Y.
        for (unsigned axis=0;axis<3;++axis) {
            float const reflect=axis==0 ? -1.f : 1.f;
            projection.basis[axis*3]=camera.viewMatrix[axis][0]*reflect;
            projection.basis[axis*3+1]=camera.viewMatrix[axis][1]*reflect;
            projection.basis[axis*3+2]=-camera.viewMatrix[axis][2]*reflect;
        }
        projection.translation={camera.viewMatrix[3][0],camera.viewMatrix[3][1],-camera.viewMatrix[3][2]};
        projection.scaleX=camera.projectionMatrix[0][0]*width*.5f;
        projection.scaleY=-camera.projectionMatrix[1][1]*height*.5f;
        projection.centreX=width*.5f; projection.centreY=height*.5f;
        projection.maximumReciprocalDepth=10.f; projection.right=width; projection.bottom=height;
        input.projection=projection;
        input.resetView=m_weatherFirstFrame || glm::length(camera.position-m_weatherCamera)>25.f;
        m_weatherFirstFrame=false; m_weatherCamera=camera.position;
        if (m_track->Assets().nfsVersion == NFSVersion::NFS_3 && m_cameraRoadSlice>=0) {
            auto const &roads=m_track->Assets().environmentRoad;
            glm::vec3 const originalPosition(input.cameraPosition.x,input.cameraPosition.y,input.cameraPosition.z);
            input.roadSlice=m_cameraRoadSlice;
            auto const &road=roads[input.roadSlice];
            glm::vec3 direction=glm::transpose(glm::mat3(camera.viewMatrix))*glm::vec3(0,0,-1);
            direction.x=-direction.x;
            if (roads.size()>=3) {
                auto const shelter=NFS3::QueryWeatherShelter({originalPosition.x,originalPosition.y,originalPosition.z},
                    {direction.x,direction.y,direction.z},road.fixedPosition,
                    road.quantizedRight,road.quantizedForward,
                    input.roadSlice,static_cast<int>(roads.size()),false);
                input.sheltered=(shelter.rightSide ? roads[shelter.row].rightCovered : roads[shelter.row].leftCovered);
            }
        }
        if (m_track->Assets().nfsVersion == NFSVersion::NFS_4 && m_cameraRoadSlice>=0) {
            auto const &roads=m_track->Assets().environmentRoad;
            input.roadSlice=m_cameraRoadSlice;
            if (roads.size()>=3) {
                auto vector=[](glm::vec3 const &v) { return NFS4::WeatherVector{v.x,v.y,v.z}; };
                glm::vec3 direction=glm::transpose(glm::mat3(camera.viewMatrix))*glm::vec3(0,0,-1);
                direction.x=-direction.x;
                int const selected=NFS4::WeatherShelterRow(vector(direction),vector(roads[input.roadSlice].forward),
                    input.roadSlice,static_cast<int>(roads.size()),false);
                auto const &road=roads[selected];
                auto const leftCover = road.leftCovered ? 2 : 0;
                auto const rightCover = road.rightCovered ? 2 : 0;
                input.sheltered=NFS4::WeatherSheltered({input.cameraPosition.x,input.cameraPosition.y,input.cameraPosition.z},
                    vector(road.position),vector(road.right),leftCover,rightCover,
                    m_cameraPolygonCovered);
            }
        }
        auto const frame=m_weather->Frame(input);
        m_weatherSounds=frame.sounds;
        m_rainIntensity=frame.rainIntensityPercent;
        m_weatherRenderer.Render(frame,m_weather->DropGeometry(0,projection),width,height);
    }

    void Renderer::_UpdateFog(BaseCamera const &camera, bool renderSky, int highStakesFogMode,
                              std::optional<CameraTrackContact> cameraContact) {
        m_cameraRoadSlice=-1;
        m_cameraPolygonCovered=false;
        bool const highStakes=m_track->Assets().nfsVersion==NFSVersion::NFS_4;
        auto const mode=NFS4::EffectiveFogMode(static_cast<NFS4::FogMode>(highStakesFogMode),true);
        if ((!highStakes && m_track->Assets().nfsVersion!=NFSVersion::NFS_3) || !m_track->Assets().sky) {
            m_fog.enabled=false;
            m_skyFog.enabled=false;
            return;
        }
        int slice=-1;
        if (highStakes && cameraContact && cameraContact->roadRow>=0 &&
            static_cast<std::size_t>(cameraContact->roadRow)<m_track->Assets().environmentRoad.size()) {
            slice=cameraContact->roadRow;
            m_cameraPolygonCovered=cameraContact->coveredPolygon;
        }
        if (slice<0 && !m_track->Assets().environmentRoad.empty()) {
            glm::vec3 const position(-camera.position.x,camera.position.y,camera.position.z);
            float nearest=std::numeric_limits<float>::max();
            // Free cameras do not expose the original cached road slice yet.
            // Use the same geometric adapter as weather until that is available.
            auto consider=[&](std::size_t i,glm::vec3 const &reference) {
                auto const offset=position-reference;
                float const distance=glm::dot(offset,offset);
                if (distance<nearest) { nearest=distance; slice=static_cast<int>(i); }
            };
            auto const &roads=m_track->Assets().environmentRoad;
            for (std::size_t i=0;i<roads.size();++i) consider(i,roads[i].position);
        }
        auto const &settings=m_track->Assets().sky->fog;
        m_cameraRoadSlice=slice;
        if (highStakes && mode==NFS4::FogMode::Disabled) {
            m_fog.enabled=false; m_skyFog.enabled=false;
            return;
        }
        auto const sample=Fog::EvaluateFogRegions(slice,settings.base,settings.regions,
            highStakes ? Fog::ZeroDensityRegions::Ignore : Fog::ZeroDensityRegions::Include);
        if (highStakes) m_fog.SetRange(NFS4::FogDistance::WorldRange(sample.density));
        else if (auto const range=m_fogDistance.SetDensity(sample.density,true)) m_fog.SetRange(*range);
        m_fog.colour=glm::vec3(sample.colour[0],sample.colour[1],sample.colour[2])/255.f;
        int const skyScale=Fog::HorizonScale(m_track->Assets().sky->horizon.radius,settings.horizonAmount);
        int const skyRange=Fog::ScaledRange(sample.density,skyScale);
        // Glide's zero-range command disables fog without replacing its table.
        // Fog-enabled sky polygons re-enable that retained world table.
        if (highStakes) m_skyFog.SetRange(NFS4::FogDistance::GlideRange(skyRange));
        else if (skyRange==0) m_skyFog=m_fog;
        else m_skyFog.SetRange(skyRange);
        m_skyFog.colour=m_fog.colour;
        m_skyFog.clouds=!highStakes || NFS4::CloudFogEnabled(mode,true);
        // The original post-sky restore skips a zero density, leaving the
        // sky's table installed for the following world draws in that case.
        if (!highStakes && renderSky && sample.density==0) m_fog=m_skyFog;
    }

    std::shared_ptr<GLFWwindow> Renderer::InitOpenGL(std::string const &windowName) {
        // Initialise GLFW
        CHECK_F(glfwInit() == GLFW_TRUE, "GLFW Init failed.\n");
        glfwSetErrorCallback(&Renderer::GlfwError);

        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // Appease the OSX Gods

        if (Config::get().resX == RESOLUTION_NOT_SET || Config::get().resY == RESOLUTION_NOT_SET) {
            // Get current screen resolution and use that
            GLFWmonitor *monitor = glfwGetPrimaryMonitor();
            int monitorWidth, monitorHeight;
            glfwGetMonitorWorkarea(monitor, nullptr, nullptr, &monitorWidth, &monitorHeight);

            Config::get().resX = static_cast<uint32_t>(monitorWidth);
            Config::get().resY = static_cast<uint32_t>(monitorHeight);
        }
        auto window =
            std::shared_ptr<GLFWwindow>(glfwCreateWindow(Config::get().resX, Config::get().resY, windowName.c_str(), nullptr, nullptr),
                                        [](GLFWwindow *) { glfwTerminate(); });
        if (window == nullptr) {
            LOG(WARNING) << "Failed to create a GLFW window";
            glfwTerminate();
        }
        glfwMakeContextCurrent(window.get());
        glfwSetWindowSizeCallback(window.get(), WindowSizeCallback);

        // Initialize GLEW
        glewExperimental = GL_TRUE; // Needed for core profile
        if (glewInit() != GLEW_OK) {
            LOG(WARNING) << "Failed to initialize GLEW";
            getchar();
            glfwTerminate();
        }

        // Ensure we can capture the escape key being pressed below
        glfwSetInputMode(window.get(), GLFW_STICKY_KEYS, GL_TRUE);
        // Dark blue background
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        // Enable depth test
        glEnable(GL_DEPTH_TEST);
        // Accept fragment if it closer to the camera than the former one
        glDepthFunc(GL_LESS);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        GLint nTextureUnits, nMaxTextureLayers;
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &nTextureUnits);
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &nMaxTextureLayers);

        LOG(DEBUG) << "Max Texture Units: " << nTextureUnits;
        LOG(DEBUG) << "Max Array Texture Layers: " << nMaxTextureLayers;
        LOG(DEBUG) << "OpenGL Initialisation successful";

        glfwGetWindowSize(window.get(), reinterpret_cast<int *>(&Config::get().windowSizeX),
                          reinterpret_cast<int *>(&Config::get().windowSizeY));
        LOG(DEBUG) << "Window Size: " << Config::get().windowSizeX << "x" << Config::get().windowSizeY;

        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        auto const &savedLayout = Config::get().debugWindowLayout;
        if (!savedLayout.empty()) ImGui::LoadIniSettingsFromMemory(savedLayout.data(), savedLayout.size());
        ImPlot::CreateContext();
        ImGui_ImplGlfw_InitForOpenGL(window.get(), true);
        std::string const glVersion = "#version " + ONFS_GL_VERSION;
        ImGui_ImplOpenGL3_Init(glVersion.c_str());
        ImGui::StyleColorsDark();

        LOG(DEBUG) << "IMGUI Initialisation successful";

        return window;
    }

    bool Renderer::Render(float const totalTime, float const deltaTime, BaseCamera const &activeCamera, HermiteCamera const &hermiteCamera,
                          GlobalLight const *activeLight, ParamData &userParams, AssetData &loadedAssets,
                          std::vector<std::shared_ptr<CarAgent>> const &racers, std::optional<Entity *> const targetedEntity,
                          SkidMarkSystem const *skidMarkSystem, std::optional<RaceStanding> const &standing,
                          NFS3::RaceStartFrame const *startFrame, std::optional<CameraTrackContact> cameraContact,
                          std::span<RaceFieldEntry const> field, VehicleParticles const *particles) {
        bool newAssetSelected = false;
        m_numRacers = racers.size();
        _UpdateFog(activeCamera,userParams.drawSkydome,userParams.highStakesFogMode,cameraContact);

        // Perform frustum culling to get visible entities, from perspective of active camera
        _FrustumCull(activeCamera, activeLight, racers[0], userParams);
        for (auto const &racer : racers) {
            if (racer->vehicle->leftTailLight.active) {
                m_visibleSet.lights.push_back(&racer->vehicle->leftTailLight);
                m_visibleSet.lights.push_back(&racer->vehicle->rightTailLight);
            }
        }
        // Keep sun/moon in slot zero; limited shader slots go to nearby lights.
        std::stable_sort(m_visibleSet.lights.begin() + 1, m_visibleSet.lights.end(), [&](auto a, auto b) {
            auto const da = a->position - activeCamera.position, db = b->position - activeCamera.position;
            return glm::dot(da, da) < glm::dot(db, db);
        });
        auto const &[visibleEntities, visibleLights] = m_visibleSet;

        if (userParams.drawHermiteFrustum) {
            m_debugRenderer.DrawFrustum(hermiteCamera);
        }

        if (userParams.drawTrackAABB) {
            m_debugRenderer.DrawTrackCollision(m_track);
        }

        if (userParams.drawVroad) {
            m_debugRenderer.DrawVroad(m_track);
        }

        if (userParams.drawRaycast) {
            for (auto const &racer : racers) {
                m_debugRenderer.DrawVehicleRaycasts(racer->vehicle);
            }
        }

        if (userParams.drawCAN) {
            m_debugRenderer.DrawCameraAnimation(m_track);
        }

        // Render the environment (CSM shadow pass)
        std::vector<std::shared_ptr<Entity>> shadowCasters;
        std::unordered_set<Entity const *> shadowCasterSet;
        for (auto const &matrix : activeLight->cascadeData.lightSpaceMatrices) {
            Frustum lightFrustum;
            lightFrustum.Update(matrix);
            m_track->cullTree.visitOverlaps(lightFrustum, m_cullStack, [&](auto const &collision) {
                auto entity = std::dynamic_pointer_cast<Entity>(collision);
                if (entity && entity->Type() != EntityType::LIGHT && shadowCasterSet.insert(entity.get()).second)
                    shadowCasters.push_back(std::move(entity));
            });
        }
        m_shadowMapRenderer.Render(activeLight, activeCamera, m_track->textureArrayID, shadowCasters, racers);
        if (userParams.drawSkydome) {
            m_skyRenderer.Render(activeCamera, activeLight, totalTime, userParams.weatherMixFactor,m_skyFog);
        }

        // Night assets already carry their authored ambient colours. Do not
        // brighten them with the presentation sun's daytime brightness floor.
        float const ambientFactor = m_track->Assets().conditions.night ? 0.f :
            std::max(0.f, activeLight->position.y / (OrbitalManager::SKYDOME_RADIUS) * 0.5f);
        m_trackRenderer.Render(racers, activeCamera, m_track->textureArrayID, visibleEntities, visibleLights, userParams,
                               m_shadowMapRenderer.GetTextureArrayID(), ambientFactor,m_fog);
        m_trackRenderer.RenderLights(activeCamera, visibleLights);

        // Render skid marks after track, before cars (correct depth ordering for decals)
        if (userParams.drawSkidMarks && skidMarkSystem) {
            m_skidMarkRenderer.Render(activeCamera, skidMarkSystem->GetAllTrails(),
                                       skidMarkSystem->GetLifetime(), skidMarkSystem->GetFadeStart(),m_fog);
            m_skidMarkRenderer.RenderOriginal(activeCamera, skidMarkSystem->OriginalBlocks(),m_fog);
        }

        m_debugRenderer.Render(activeCamera);

        // Render the Car and racers with CSM shadows
        for (auto &racer : racers) {
            m_carRenderer.Render(racer->vehicle, activeCamera, visibleLights, m_shadowMapRenderer.GetTextureArrayID(),false,m_fog);
        }
        m_trackRenderer.RenderAdditive(activeCamera, m_track->textureArrayID, visibleEntities, m_fog);
        if (particles) m_particleRenderer.Render(activeCamera, *particles, m_fog);
        if (userParams.drawMinimap) {
            m_miniMapRenderer.Render(m_track, racers, Config::get().windowSizeX, Config::get().windowSizeY);
        }


        if (userParams.drawAIState) {
            for (auto const &racer : racers) {
                if (racer->Type() == AI) {
                    m_debugRenderer.DrawVehicleAI(std::dynamic_pointer_cast<RacerAgent>(racer), activeCamera);
                }
            }
        }

        _RenderWeather(activeCamera,totalTime);
        if (startFrame) {
            if (m_track->Assets().nfsVersion == NFSVersion::NFS_4)
                m_gfxTextRenderer.DrawStartLights(startFrame->tick, startFrame->signal);
            else m_gfxTextRenderer.DrawCountdown(startFrame->tick, startFrame->signal, startFrame->colour);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F1)) Config::get().display.debugOverlay = !Config::get().display.debugOverlay;
        if (Config::get().display.raceHud && !racers.empty()) {
            auto const theme = Config::get().display.hudTheme;
            auto const version = theme == Config::HudTheme::HighStakes ? NFSVersion::NFS_4 :
                theme == Config::HudTheme::HotPursuit ? NFSVersion::NFS_3 :
                loadedAssets.carTag == NFSVersion::NFS_4 ? NFSVersion::NFS_4 : NFSVersion::NFS_3;
            auto const telemetry = ReadRaceTelemetry(*racers.front()->vehicle);
            GLuint mirrorTexture{};
            if (Config::get().display.rearViewMirror) {
                if (auto rectangle = m_raceHudRenderer.RearViewRectangle(version, telemetry.redlineRpm)) {
                    mirrorTexture = _RenderRearView(activeCamera, activeLight, userParams, racers, *rectangle, totalTime, skidMarkSystem, particles);
                }
            }
            m_raceHudRenderer.Draw(telemetry, version, Config::get().display.metricHud, standing, Config::get().display.analogHud, mirrorTexture);
            m_raceHudRenderer.DrawField(field);
        }

        if (!Config::get().display.debugOverlay) return newAssetSelected;
        if (this->_DrawMenuBar(loadedAssets)) {
            newAssetSelected = true;
        }

        if (targetedEntity.has_value()) {
            _DrawMetadata(targetedEntity.value());
        }

        // Render the Debug UI
        this->_DrawDebugUI(userParams, deltaTime, activeCamera);


        return newAssetSelected;
    }

    GLuint Renderer::_RenderRearView(BaseCamera const &activeCamera, GlobalLight const *activeLight, ParamData const &userParams,
                                     std::vector<std::shared_ptr<CarAgent>> const &racers, HudRectangle const &rectangle,
                                     float totalTime, SkidMarkSystem const *skidMarkSystem, VehicleParticles const *particles) {
        if (ImGui::GetIO().DisplaySize.x <= 0 || ImGui::GetIO().DisplaySize.y <= 0 || rectangle.width <= 0 || rectangle.height <= 0) return 0;
        float const ambientFactor = m_track->Assets().conditions.night ? 0.f :
            std::max(0.f, activeLight->position.y / OrbitalManager::SKYDOME_RADIUS * .5f);
        auto const display = ImGui::GetIO().DisplaySize;
        float const aspect = rectangle.width * display.x / (rectangle.height * display.y);
        int const width = std::clamp(int(rectangle.width * display.x), 128, 768);
        int const height = std::clamp(int(width / aspect), 32, 512);
        auto const &car = *racers.front()->vehicle;
        btVector3 minimum, maximum;
        car.GetVehicleRigidBody()->getCollisionShape()->getAabb(btTransform::getIdentity(), minimum, maximum);
        auto const orientation = car.carBodyModel.orientation;
        auto const origin = car.carBodyModel.position - orientation * car.carBodyModel.initialPosition;
        auto const view = MakeRearView(origin, orientation, maximum.y(), float(width) / height);
        BaseCamera mirror = activeCamera;
        mirror.position = view.position; mirror.viewMatrix = view.view; mirror.projectionMatrix = view.projection;
        mirror.UpdateFrustum();
        auto &rearVisible = m_rearVisibleSet;
        _FrustumCull(mirror, activeLight, racers.front(), userParams, &rearVisible);
        for (auto const &racer : racers) {
            if (racer->vehicle->leftTailLight.active) {
                rearVisible.lights.push_back(&racer->vehicle->leftTailLight);
                rearVisible.lights.push_back(&racer->vehicle->rightTailLight);
            }
        }
        std::stable_sort(rearVisible.lights.begin() + 1, rearVisible.lights.end(), [&](auto a, auto b) {
            auto const da = a->position - mirror.position, db = b->position - mirror.position;
            return glm::dot(da, da) < glm::dot(db, db);
        });
        m_rearView.Render(width, height, [&] {
            if (userParams.drawSkydome)
                m_skyRenderer.Render(mirror, activeLight, totalTime, userParams.weatherMixFactor, m_skyFog);
            m_trackRenderer.Render(racers, mirror, m_track->textureArrayID, rearVisible.entities, rearVisible.lights,
                                   userParams, m_shadowMapRenderer.GetTextureArrayID(), ambientFactor, m_fog);
            m_trackRenderer.RenderLights(mirror, rearVisible.lights);
            if (userParams.drawSkidMarks && skidMarkSystem) {
                m_skidMarkRenderer.Render(mirror, skidMarkSystem->GetAllTrails(), skidMarkSystem->GetLifetime(),
                                           skidMarkSystem->GetFadeStart(), m_fog);
                m_skidMarkRenderer.RenderOriginal(mirror, skidMarkSystem->OriginalBlocks(), m_fog);
            }
            // The mirror is mounted on the player; do not draw its own body across the view.
            for (size_t i = 1; i < racers.size(); ++i)
                m_carRenderer.Render(racers[i]->vehicle, mirror, rearVisible.lights,
                                     m_shadowMapRenderer.GetTextureArrayID(), false, m_fog);
            m_trackRenderer.RenderAdditive(mirror, m_track->textureArrayID, rearVisible.entities, m_fog);
            if (particles) m_particleRenderer.Render(mirror, *particles, m_fog);
        });
        return m_rearView.Texture();
    }

    uint32_t Renderer::GetCameraTargetVehicleID() const {
        return m_cameraTargetVehicleID;
    }

    void Renderer::NewFrame() {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
    }

    void Renderer::EndFrame() {
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }

    void Renderer::_FrustumCull(BaseCamera const &camera, GlobalLight const *globalLight,
                               std::shared_ptr<CarAgent> const &racer, ParamData const &userParams, VisibleSet *output) {
        auto &visibleSet = output ? *output : m_visibleSet;
        visibleSet.entities.clear();
        visibleSet.lights.clear();
        // The sun/moon should always contribute
        visibleSet.lights.push_back(globalLight);

        if (userParams.useFrustumCull) {
            // Perform frustum culling on the current camera, on local trackblocks
            m_track->cullTree.visitOverlaps(camera.viewFrustum, m_cullStack, [&](auto const &collision) {
                auto entity{std::dynamic_pointer_cast<Entity>(collision)};
                if (entity->Type() == EntityType::LIGHT) {
                    visibleSet.lights.emplace_back(entity->AsLight());
                } else {
                    visibleSet.entities.emplace_back(std::move(entity));
                }
            });
        } else {
            std::vector<uint32_t> const localTrackBlockIDs{_GetLocalTrackBlockIDs(m_track, camera)};
            for (auto const &localTrackBlockID : localTrackBlockIDs) {
                auto const &entities = m_track->perTrackblockEntities.at(localTrackBlockID);
                visibleSet.entities.insert(visibleSet.entities.end(), entities.begin(), entities.end());
            }
        }
    }

    std::vector<uint32_t> Renderer::_GetLocalTrackBlockIDs(std::shared_ptr<Track> const &track, BaseCamera const &camera) {
        std::vector<uint32_t> activeTrackBlockIds;
        uint32_t nearestBlockID = 0;

        float lowestDistance = FLT_MAX;

        // Get the closest track block to camera position
        for (auto &trackblock : track->Assets().trackBlocks) {
            if (float const distance = glm::distance(camera.position, trackblock.position); distance < lowestDistance) {
                nearestBlockID = trackblock.id;
                lowestDistance = distance;
            }
        }

        TrackBlock const &nearestTrackBlock{track->Assets().trackBlocks[nearestBlockID]};
        // Use the provided neighbour data to work out which blocks to render if there is any
        if (!nearestTrackBlock.neighbourIds.empty()) {
            activeTrackBlockIds = nearestTrackBlock.neighbourIds;
        } else {
            constexpr int32_t kBlockDistance{15};
            // Use a draw distance value to return closestBlock +- kBlockDrawDistance inclusive blocks
            for (int32_t trackblockIdx{static_cast<int32_t>(nearestBlockID) - kBlockDistance};
                 trackblockIdx < nearestBlockID + kBlockDistance; ++trackblockIdx) {
                uint32_t activeBlock = trackblockIdx < 0 ? (static_cast<uint32_t>(track->Assets().trackBlocks.size()) + trackblockIdx)
                                                         : (trackblockIdx % static_cast<uint32_t>(track->Assets().trackBlocks.size()));
                activeTrackBlockIds.emplace_back(activeBlock);
            }
        }

        return activeTrackBlockIds;
    }

    void Renderer::_DrawMetadata(Entity const *targetEntity) {
        ImGui::Begin("Engine Entity");
        ImGui::Text("%s", magic_enum::enum_name(targetEntity->Type()).data());
        ImGui::Text("ID: %d", targetEntity->ID());
        ImGui::Separator();

        // Traverse the loader structures and print pretty with IMGUI
        switch (targetEntity->Type()) {
        case EntityType::LIGHT: {
            auto const targetBaseLight = targetEntity->AsLight();
            ImVec4 lightColour(targetBaseLight->colour.x, targetBaseLight->colour.y, targetBaseLight->colour.z, targetBaseLight->colour.w);
            ImVec4 lightAttenuation(targetBaseLight->attenuation.x, targetBaseLight->attenuation.y, targetBaseLight->attenuation.z, 0.0f);
            // Colour, type, attenuation, position and NFS unknowns
            ImGui::ColorEdit4("Light Colour", reinterpret_cast<float *>(&lightColour)); // Edit 3 floats representing a colour
            targetBaseLight->colour = glm::vec4(lightColour.x, lightColour.y, lightColour.z, lightColour.w);
            ImGui::SliderFloat3("Attenuation (A, B, C)", reinterpret_cast<float *>(&lightAttenuation), 0, 10.0f);
            targetBaseLight->attenuation = glm::vec3(lightAttenuation.x, lightAttenuation.y, lightAttenuation.z);
            ImGui::Text("x: %f y: %f z: %f ", targetBaseLight->position.x, targetBaseLight->position.y, targetBaseLight->position.z);
            ImGui::Separator();
            ImGui::Text("NFS Data");
            ImGui::Text("Type: %hhu", targetBaseLight->type);
        } break;
        default:
            break;
        }
        ImGui::Text("Object Flags: %d", targetEntity->RawFlags());
        ImGui::Text("Collidable: %s", targetEntity->Collidable() ? "Yes" : "No");
        ImGui::Text("Dynamic: %s", targetEntity->Dynamic() ? "Yes" : "No");
        ImGui::End();
    }

    void Renderer::_DrawDebugUI(ParamData &userParams, float const deltaTime, BaseCamera const &camera) {
        // Update deltatime history for smoothed FPS display
        m_deltaTimeHistory[m_deltaTimeHistoryIndex] = deltaTime;
        m_deltaTimeHistoryIndex = (m_deltaTimeHistoryIndex + 1) % kDeltaTimeHistorySize;

        // Calculate smoothed average
        float smoothedDeltaTime = 0.0f;
        for (float const dt : m_deltaTimeHistory) {
            smoothedDeltaTime += dt;
        }
        smoothedDeltaTime /= static_cast<float>(kDeltaTimeHistorySize);

        static bool showShadowMaps = false, showLog = false;
        ImGui::SetNextWindowSize(ImVec2(420, 600), ImGuiCond_FirstUseEver);
        bool const expanded = ImGui::Begin("OpenNFS tools", &Config::get().display.debugOverlay);
        if (!expanded) { ImGui::End(); return; }
        ImGui::TextUnformatted("F1: toggle tools | Esc: release driving cursor");
        ImGui::Text("%.2f ms/frame | %.1f FPS", smoothedDeltaTime * 1000,
                    smoothedDeltaTime > 0 ? 1.f / smoothedDeltaTime : 0.f);
        ImGui::Checkbox("Show log", &showLog);
        ImGui::SameLine();
        ImGui::Checkbox("Show shadow maps", &showShadowMaps);
        if (showLog) m_logger->onScreenLog.Draw("ONFS Log");
        // Draw Shadow Map
#ifndef __APPLE__
        if (showShadowMaps) {
            ImGui::Begin("Shadow Map Cascades");
            ImGui::Image(m_shadowMapRenderer.GetTextureViewID(m_dbgVizShadowMapCascadeID), ImVec2(256, 256), ImVec2(0, 0), ImVec2(1, -1));
            if (ImGui::Button("<")) {
                --m_dbgVizShadowMapCascadeID;
            }
            ImGui::SameLine();
            ImGui::Text("Cascade ID: %u", m_dbgVizShadowMapCascadeID);
            ImGui::SameLine();
            if (ImGui::Button(">")) {
                ++m_dbgVizShadowMapCascadeID;
            }
            m_dbgVizShadowMapCascadeID %= CSM_NUM_CASCADES;
            ImGui::End();
        }
#endif
        // Runtime controls
        // Draw UI (Tactically)
        ImGui::SeparatorText("Simulation and camera");
        ImGui::TextUnformatted("Lighting follows the selected day/night and weather assets.");
        ImGui::SliderFloat("Weather Mix Factor", &userParams.weatherMixFactor, 0.5f, 1.f);
        ImGui::Checkbox("Frustum Cull", &userParams.useFrustumCull);
        ImGui::Checkbox("Bullet Debug View", &userParams.physicsDebugView);
        ImGui::Checkbox("Classic Graphics", &userParams.useClassicGraphics);
        ImGui::Checkbox("Track camera flythrough", &userParams.attachCamToHermite);
        ImGui::Checkbox("Car Cam", &userParams.attachCamToCar);
        ImGui::Text("X %f Y %f Z %f", camera.position.x, camera.position.y, camera.position.z);
        ImGui::SeparatorText("Diagnostics and rendering");
        ImGui::Checkbox("Draw Herm Frustum", &userParams.drawHermiteFrustum);
        ImGui::Checkbox("Draw Track AABBs", &userParams.drawTrackAABB);
        ImGui::Checkbox("Raycast Viz", &userParams.drawRaycast);
        ImGui::Checkbox("AI Sim", &userParams.simulateCars);
        ImGui::Checkbox("Draw AI State ", &userParams.drawAIState);
        ImGui::Checkbox("Vroad Viz", &userParams.drawVroad);
        ImGui::Checkbox("CAN Debug", &userParams.drawCAN);
        ImGui::Checkbox("Draw Skydome", &userParams.drawSkydome);
        if (m_track->Assets().nfsVersion==NFSVersion::NFS_4)
            ImGui::Combo("High Stakes fog", &userParams.highStakesFogMode, "Off\0Full\0Exclude clouds\0");
        ImGui::Checkbox("Draw Minimap", &userParams.drawMinimap);
        ImGui::Checkbox("Draw Skid Marks", &userParams.drawSkidMarks);
        ImGui::Text("Camera Target");
        ImGui::SameLine();
        if (ImGui::Button("<")) {
            --m_cameraTargetVehicleID;
        }
        ImGui::SameLine();
        ImGui::Text("Vehicle ID: %u", m_cameraTargetVehicleID);
        ImGui::SameLine();
        if (ImGui::Button(">")) {
            ++m_cameraTargetVehicleID;
        }
        m_cameraTargetVehicleID %= m_numRacers;
        ImGui::NewLine();
        ImGui::SliderFloat("Track Specular Damper", &userParams.trackSpecDamper, 0, 100);
        ImGui::SliderFloat("Track Specular Reflectivity", &userParams.trackSpecReflectivity, 0, 10);
        ImGui::End();
    }

    bool Renderer::_DrawMenuBar(AssetData &loadedAssets) const {
        bool assetChange = false;
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("HUD")) {
                ImGui::Checkbox("Show race HUD", &Config::get().display.raceHud);
                ImGui::Checkbox("Speed in km/h", &Config::get().display.metricHud);
                ImGui::TextUnformatted("F1: show / hide debug controls");
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Track")) {
                for (auto &installedNFS : m_nfsAssetList) {
                    if (ImGui::BeginMenu(magic_enum::enum_name(installedNFS.tag).data())) {
                        for (auto &track : installedNFS.tracks) {
                            if (ImGui::MenuItem(track.c_str())) {
                                loadedAssets.trackTag = installedNFS.tag;
                                loadedAssets.track = track;
                                assetChange = true;
                            }
                        }
                        ImGui::EndMenu();
                    }
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Car")) {
                for (auto &installedNFS : m_nfsAssetList) {
                    if (ImGui::BeginMenu(magic_enum::enum_name(installedNFS.tag).data())) {
                        for (auto &car : installedNFS.cars) {
                            if (ImGui::MenuItem(car.c_str())) {
                                loadedAssets.carTag = installedNFS.tag;
                                loadedAssets.car = car;
                                loadedAssets.colour = -1;
                                assetChange = true;
                            }
                        }
                        ImGui::EndMenu();
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
        return assetChange;
    }



    void Renderer::Shutdown() {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImPlot::DestroyContext();
        ImGui::DestroyContext();
        glfwTerminate();
    }
} // namespace OpenNFS
