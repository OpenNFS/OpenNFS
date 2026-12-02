#include "../../src/GameState/TrackSelectionState.h"
#include "../../src/Loaders/CarLoader.h"
#include "../../src/Menu/MenuCatalog.h"
#include "../../src/Race/VehicleSelection.h"
#include "../../src/Renderer/Renderer.h"
#include "Scenarios.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

namespace OpenNFS::Tools {
    bool RunMenuScenario(SceneContext const &context) {
        auto const &options = context.options;
        auto const &window = context.window;
        auto const &logger = context.logger;
        auto const version = options.version, carVersion = options.carVersion;
        constexpr int width = SceneContext::Width, height = SceneContext::Height;

        if (!options.mode.empty() && options.mode.starts_with("car-select")) {
            auto car = CarLoader::LoadCar(carVersion, options.carName.c_str());
            if (!car->assetData.metadata.colours.empty())
                car->SetColour(car->assetData.metadata.colours.front());
            if (options.mode == "car-select-no-bias")
                car->assetData.metadata.wheelDepthBiasMetres = 0;
            if (options.mode == "car-select-wheels")
                car->carBodyModel.enabled = false;
            VehicleSelection selection(window, {}, car);
            for (int frame = 0; frame < 2; ++frame) {
                Renderer::NewFrame();
                glClearColor(.15f, .18f, .22f, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                if (options.mode == "car-select-cull") {
                    glEnable(GL_CULL_FACE);
                    glCullFace(GL_BACK);
                } else
                    glDisable(GL_CULL_FACE);
                selection.Update(frame == 0 ? std::stof(options.roadRow.c_str()) : 0.f, float(width) / height, false, 0);
                Renderer::EndFrame();
            }
            std::vector<unsigned char> pixels(width * height * 3);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            std::ofstream output(options.output + ".ppm", std::ios::binary);
            output << "P6\n" << width << ' ' << height << "\n255\n";
            for (int row = height - 1; row >= 0; --row)
                output.write(reinterpret_cast<char const *>(pixels.data() + row * width * 3), width * 3);
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Car selection GL error");
            return true;
        }
        if (!options.mode.empty() && options.mode == "track-select") {
            GameContext context;
            context.window = window;
            context.logger = logger;
            NfsAssetList installed;
            installed.tag = version;
            installed.tracks = {options.trackName.c_str()};
            context.installedNFS = {installed};
            context.loadedAssets.trackTag = version;
            context.loadedAssets.track = options.trackName.c_str();
            auto const name = TrackMenuValue(version, options.trackName.c_str(), "name", options.trackName.c_str());
            std::cout << "Track selection: " << name << '\n';
            if (version != NFSVersion::NFS_4 && name == options.trackName.c_str())
                throw std::runtime_error("Track name missing");
            for (bool classic : {false, true}) {
                context.classicMenu = classic;
                TrackSelectionState selection(context);
                selection.OnEnter();
                for (int frame = 0; frame < 10; ++frame) {
                    Renderer::NewFrame();
                    selection.OnUpdate(.1f);
                    Renderer::EndFrame();
                }
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Selection preview GL error");
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                std::ofstream output(options.output + (classic ? "-classic.ppm" : "-modern.ppm"), std::ios::binary);
                output << "P6\n" << width << ' ' << height << "\n255\n";
                for (int row = height - 1; row >= 0; --row)
                    output.write(reinterpret_cast<char const *>(pixels.data() + row * width * 3), width * 3);
                selection.OnExit();
            }
            return true;
        }

        return false;
    }
} // namespace OpenNFS::Tools
