#include <LibOpenNFS.h>
#include <cstdlib>
#include <filesystem>
#include <string>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <iostream>
#endif

#include "Config.h"
#include "GameState/GameStateManager.h"
#include "GameState/MainMenuState.h"
#include "GameState/RaceLoadState.h"
#include "GameState/RaceState.h"
#include "GameState/TrackSelectionState.h"
#include "GameState/VehicleSelectionState.h"
#include "Renderer/Renderer.h"
#include "Util/Logger.h"
#include "UI/UIAssets.h"
#include "Audio/AudioOutput.h"

using namespace std::filesystem;
using namespace OpenNFS;

#ifdef __APPLE__
namespace {
    void SetBundleWorkingDirectory() {
        uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        std::vector<char> executable(size);
        if (_NSGetExecutablePath(executable.data(), &size) != 0)
            throw std::runtime_error("Cannot locate the application bundle");
        auto const contents = canonical(executable.data()).parent_path().parent_path();
        auto const resources = contents / "Resources";
        if (!exists(contents / "Info.plist") || !is_directory(resources / "shaders")) return;

        auto const home = std::getenv("HOME");
        if (!home) throw std::runtime_error("HOME is not set");
        path const data = path(home) / "Library/Application Support/OpenNFS";
        create_directories(data / "runtime");
        create_directories(data / "resources");
        // Refresh links after the app moves or updates; keep installed game data outside the bundle.
        auto link = [](path const &source, path const &destination) {
            if (is_symlink(destination)) {
                if (read_symlink(destination) == source) return;
                remove(destination);
            }
            if (!exists(destination)) create_directory_symlink(source, destination);
        };
        link(resources / "shaders", data / "shaders");
        for (auto const directory : {"asset", "misc", "ui"})
            link(resources / "resources" / directory, data / "resources" / directory);
        current_path(data / "runtime");
    }
}
#endif

class OpenNFSEngine {
  public:
    explicit OpenNFSEngine(std::shared_ptr<Logger> const &onfs_logger) : logger(onfs_logger) {
        if (Config::get().renameAssets) {
            OpenNFS::Utils::RenameAssetsToLowercase();
        }
        InitDirectories();
        installedNFS = OpenNFS::Utils::PopulateAssets();

        run();
    }

    void run() const {
        LOG(INFO) << "OpenNFS Version " << ONFS_VERSION;

        std::shared_ptr<GLFWwindow> const window{Renderer::InitOpenGL("OpenNFS v" + ONFS_VERSION)};

        {
            auto const uiAssets = UIAssets::Acquire();
            // Create game context shared between all states
            GameContext context{
                .window = window,
                .logger = logger,
                .installedNFS = installedNFS,
                .loadedAssets = {get_enum(Config::get().carTag), Config::get().car, get_enum(Config::get().trackTag), Config::get().track}};

            CHECK_F(context.loadedAssets.trackTag != NFSVersion::UNKNOWN, "Unknown track type!");
            context.classicMenu = Config::get().classicMenu;
            context.menuMusic = std::make_shared<MenuMusic>(RESOURCE_PATH, Config::get().audio.excludedMenuSongs);
            AudioOutput::SetEffectsVolume(Config::get().audio.effectsVolume);

            // Create and register game states
            GameStateManager stateManager;
            stateManager.RegisterState(GameState::MainMenu, std::make_unique<MainMenuState>(context));
            stateManager.RegisterState(GameState::Race, std::make_unique<RaceState>(context));
            stateManager.RegisterState(GameState::RaceLoad, std::make_unique<RaceLoadState>(context));
            stateManager.RegisterState(GameState::TrackSelection, std::make_unique<TrackSelectionState>(context));
            stateManager.RegisterState(GameState::VehicleSelection, std::make_unique<VehicleSelectionState>(context));

            // Start with main menu (if explicitly opted in with arg)
            stateManager.TransitionTo(Config::get().ui ? GameState::MainMenu : GameState::Race);

            // Main game loop
            double lastTime = glfwGetTime();
            std::string lastMusicError;
            float preferencesSeconds = 0;

            while (!stateManager.ShouldExit() && !glfwWindowShouldClose(window.get())) {
                // Calculate delta time
                double const currentTime = glfwGetTime();
                auto const deltaTime = static_cast<float>(currentTime - lastTime);
                lastTime = currentTime;

                Renderer::NewFrame();

                // Update current state
                stateManager.Update(deltaTime);
                auto const state = stateManager.GetCurrentState();
                context.menuMusic->Update(state == GameState::MainMenu || state == GameState::VehicleSelection ||
                                          state == GameState::TrackSelection, Config::get().audio.musicVolume <= 0,
                                          static_cast<float>(Config::get().audio.musicVolume));
                if (context.menuMusic->Error() != lastMusicError) {
                    lastMusicError = context.menuMusic->Error();
                    if (!lastMusicError.empty()) LOG(WARNING) << "Menu music: " << lastMusicError;
                }

                Renderer::EndFrame();

                // One shared save path also covers changes from pause/debug UI.
                // Polling is cheap: unchanged snapshots never touch the filesystem.
                if (ImGui::GetIO().WantSaveIniSettings) {
                    Config::get().debugWindowLayout = ImGui::SaveIniSettingsToMemory();
                    ImGui::GetIO().WantSaveIniSettings = false;
                }
                preferencesSeconds += deltaTime;
                if (preferencesSeconds >= .5f) {
                    Config::get().SavePreferences();
                    preferencesSeconds = 0;
                }

                // Swap buffers
                glfwSwapBuffers(window.get());
                glfwPollEvents();
            }
            LOG(INFO) << "Exiting OpenNFS";
            Config::get().debugWindowLayout = ImGui::SaveIniSettingsToMemory();
            Config::get().SavePreferences();

        } // Destroy states and shared UI assets while the GL context is current.

        Renderer::Shutdown();
    }

  private:
    std::shared_ptr<Logger> logger;
    std::vector<NfsAssetList> installedNFS{};

    static void InitDirectories() {
        if (!(exists(OpenNFS::CAR_PATH))) {
            create_directories(OpenNFS::CAR_PATH);
        }
        if (!(exists(OpenNFS::TRACK_PATH))) {
            create_directories(OpenNFS::TRACK_PATH);
        }
    }
};

int main(int const argc, char **argv) {
#ifdef __APPLE__
    try {
        SetBundleWorkingDirectory();
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
#endif
    // Init the logger first, as used everywhere in ONFS
    auto const logger{std::make_shared<Logger>()};
    Config::get().LoadPreferences();
    Config::get().InitFromCommandLine(argc, argv);

    // Pass through our g3log streams as callbacks to LibOpenNFS. This looks strange, but we define a lambda that
    // returns a std::function (the callback itself) to avoid duplicating broadly identical declarations for each log
    // level
    auto makeLogCallback{[=](auto &g3LogLevel) -> std::function<void(char const *, int, char const *, std::string)> {
        return [g3LogLevel](char const *file, int const line, char const *func, std::string const &logMessage) {
            LogCapture(file, line, func, g3LogLevel).stream() << logMessage;
        };
    }};

    // Map G3log levels to LibOpenNFS levels
    LibOpenNFS::RegisterLogCallback(LibOpenNFS::LogLevel::INFO, makeLogCallback(INFO));
    LibOpenNFS::RegisterLogCallback(LibOpenNFS::LogLevel::WARNING, makeLogCallback(WARNING));
    LibOpenNFS::RegisterLogCallback(LibOpenNFS::LogLevel::DEBUG, makeLogCallback(DEBUG));

    try {
        OpenNFSEngine game(logger);
    } catch (std::runtime_error const &e) {
        LOG(WARNING) << e.what();
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
