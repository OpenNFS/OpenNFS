#include "../../src/Renderer/NFS3/FogDistance.h"
#include "../../src/Renderer/NFS4/FogDistance.h"
#include "../../src/Renderer/TrackSkyRenderer.h"
#include "../GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>

namespace OpenNFS::Tools::Render {

    int CaptureClouds(int argc, char **argv) {
        try {
            if (argc != 4 && argc != 5)
                throw std::runtime_error("Usage: RenderTool clouds settings horizon-archive [NFS3-sky-archive] output.ppm");
            auto worker = g3::LogWorker::createLogWorker();
            g3::initializeLogging(worker.get());
            OpenNFS::Tools::GraphicsContext graphics(640, 480);
            {
                auto const stem = std::filesystem::path(argv[1]).stem().string();
                LibOpenNFS::Shared::TrackConditions const conditions{stem.find('n') != std::string::npos,
                                                                     stem.find('w') != std::string::npos};
                auto sky = argc == 5 ? LibOpenNFS::Shared::LoadNFS3Sky(argv[2], argv[3], argv[1], conditions)
                                     : LibOpenNFS::Shared::LoadNFS4Sky(argv[2], argv[1], conditions);
                OpenNFS::TrackSkyRenderer renderer(sky);
                OpenNFS::FogParameters fog;
                if (argc == 5) {
                    using OpenNFS::NFS3::FogDistance;
                    auto const sample = sky.fog.base;
                    int const scale = FogDistance::SkyScale(sky.horizon.radius, sky.fog.horizonAmount);
                    if (scale != 0)
                        fog.SetRange(FogDistance::ScaledRange(sample.density, scale));
                    else {
                        FogDistance initialState;
                        if (auto const range = initialState.SetDensity(sample.density, true))
                            fog.SetRange(*range);
                    }
                    fog.colour = glm::vec3(sample.colour[0], sample.colour[1], sample.colour[2]) / 255.f;
                } else {
                    auto const sample = sky.fog.base;
                    int const scale = OpenNFS::Fog::HorizonScale(sky.horizon.radius, sky.fog.horizonAmount);
                    fog.SetRange(OpenNFS::NFS4::FogDistance::GlideRange(OpenNFS::Fog::ScaledRange(sample.density, scale)));
                    fog.colour = glm::vec3(sample.colour[0], sample.colour[1], sample.colour[2]) / 255.f;
                }
                auto const projection = glm::perspective(glm::radians(70.f), 640.f / 480, .1f, 10000.f);
                glm::vec3 direction(0, .15f, -1);
                if (sky.sunSettings.enabled) {
                    constexpr double tau = 6.283184714;
                    direction = {-float(std::cos(sky.sunSettings.theta * tau)), float(std::cos(sky.sunSettings.rho * tau)),
                                 float(std::sin(sky.sunSettings.theta * tau))};
                }
                auto const view = glm::lookAt(glm::vec3(0), direction, glm::vec3(0, 1, 0));
                std::vector<unsigned char> previous, pixels(640 * 480 * 3);
                for (int frame = 0; frame < 2; ++frame) {
                    glViewport(0, 0, 640, 480);
                    glClearColor(.15f, .25f, .4f, 1);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    glEnable(GL_CULL_FACE);
                    glDisable(GL_BLEND);
                    glDisable(GL_DEPTH_TEST);
                    glDepthMask(GL_TRUE);
                    glActiveTexture(GL_TEXTURE3);
                    glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
                    renderer.Render(projection, view, {float(frame) * 50, 0, 0}, float(frame) * 10, fog);
                    GLint active, equation;
                    GLboolean mask;
                    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
                    glGetIntegerv(GL_BLEND_EQUATION_RGB, &equation);
                    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
                    if (active != GL_TEXTURE3 || equation != GL_FUNC_REVERSE_SUBTRACT || !mask || !glIsEnabled(GL_CULL_FACE) ||
                        glIsEnabled(GL_BLEND) || glIsEnabled(GL_DEPTH_TEST))
                        throw std::runtime_error("Cloud pass changed caller state");
                    if (glGetError())
                        throw std::runtime_error("Cloud GL error");
                    glReadPixels(0, 0, 640, 480, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                    if (frame)
                        std::cout << "Sky pixels changed: " << (previous != pixels) << '\n';
                    previous = pixels;
                }
                std::ofstream output(argv[argc - 1], std::ios::binary);
                output << "P6\n640 480\n255\n";
                for (int y = 479; y >= 0; --y)
                    output.write(reinterpret_cast<char const *>(pixels.data() + y * 640 * 3), 640 * 3);
            }
            if (glGetError())
                throw std::runtime_error("Cloud cleanup GL error");

            std::cout << "Sky render and state checks passed\n";
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Render
