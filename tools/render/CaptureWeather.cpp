#include "../../src/Renderer/WeatherRenderer.h"
#include "../GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>

namespace OpenNFS::Tools::Render {

    int CaptureWeather(int argc, char **argv) {
        try {
            if (argc != 3 && argc != 4)
                throw std::runtime_error("Usage: RenderTool weather weather.fsh output-directory [hs] (run from build/)");
            auto worker = g3::LogWorker::createLogWorker();
            g3::initializeLogging(worker.get());
            OpenNFS::Tools::GraphicsContext graphics(640, 480);
            std::filesystem::create_directories(argv[2]);
            {
                OpenNFS::WeatherRenderer renderer;
                for (auto const type : {OpenNFS::NFS3::Precipitation::Rain, OpenNFS::NFS3::Precipitation::Snow}) {
                    using namespace OpenNFS::NFS3;
                    renderer.Load(argv[1], type);
                    WeatherSettings settings;
                    settings.type = type;
                    if (argc == 4) {
                        if (std::string(argv[3]) != "hs")
                            throw std::runtime_error("Unknown weather game");
                        settings.game = OpenNFS::WeatherEffects::ParticleGame::HighStakes;
                    }
                    WeatherSystem system(settings, {1, 2, 3, 4, 5, 6});
                    WeatherFrameInput input;
                    input.camera.basis = {1, 0, 0, 0, 1, 0, 0, 0, 1};
                    input.camera.scaleX = 320;
                    input.camera.scaleY = -320;
                    input.camera.centreX = 320;
                    input.camera.centreY = 240;
                    input.camera.maximumReciprocalDepth = 10;
                    input.camera.right = 640;
                    input.camera.bottom = 480;
                    input.projection = input.camera;
                    WeatherFrame frame;
                    for (int tick = 0; tick < 128; ++tick) {
                        input.tick = tick;
                        input.resetView = tick == 0;
                        frame = system.Frame(input);
                    }
                    glViewport(0, 0, 640, 480);
                    glClearColor(.05f, .06f, .08f, 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    std::array<unsigned char, 3> background;
                    glReadPixels(0, 0, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, background.data());
                    glEnable(GL_DEPTH_TEST);
                    glEnable(GL_CULL_FACE);
                    glDisable(GL_BLEND);
                    glDepthMask(GL_TRUE);
                    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
                    renderer.Render(frame, system.DropGeometry(0, input.camera), 640, 480);
                    GLboolean depthWrite;
                    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
                    GLint source;
                    glGetIntegerv(GL_BLEND_SRC_RGB, &source);
                    if (!glIsEnabled(GL_DEPTH_TEST) || !glIsEnabled(GL_CULL_FACE) || glIsEnabled(GL_BLEND) || !depthWrite ||
                        source != GL_SRC_ALPHA)
                        throw std::runtime_error("Weather pass leaked GL state");
                    if (glGetError() != GL_NO_ERROR)
                        throw std::runtime_error("Weather OpenGL error");
                    std::vector<unsigned char> pixels(640 * 480 * 3);
                    glReadPixels(0, 0, 640, 480, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                    unsigned changed = 0;
                    for (std::size_t i = 0; i < pixels.size(); i += 3)
                        if (pixels[i] != background[0] || pixels[i + 1] != background[1] || pixels[i + 2] != background[2])
                            ++changed;
                    if (changed < 50)
                        throw std::runtime_error("Weather produced no visible geometry");
                    std::string const name = type == Precipitation::Rain ? "rain" : "snow";
                    std::ofstream file(std::filesystem::path(argv[2]) / (name + ".ppm"), std::ios::binary);
                    file << "P6\n640 480\n255\n";
                    for (int row = 479; row >= 0; --row)
                        file.write(reinterpret_cast<char const *>(pixels.data() + row * 640 * 3), 640 * 3);
                    if (!file)
                        throw std::runtime_error("Cannot write weather frame");
                    std::cout << name << ": " << frame.particles.size() << " particles, " << changed << " visible pixels\n";
                }
            }

        } catch (std::exception const &error) {

            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Render
