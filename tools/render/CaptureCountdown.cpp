#include "../../src/Renderer/GfxTextRenderer.h"
#include "../GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>

namespace OpenNFS::Tools::Render {

    int CaptureCountdown(int argc, char **argv) {
        try {
            if (argc != 2)
                throw std::runtime_error("Usage: RenderTool countdown output-directory (run from build/)");
            auto worker = g3::LogWorker::createLogWorker();
            g3::initializeLogging(worker.get());
            OpenNFS::Tools::GraphicsContext graphics(640, 480);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            ImGui::CreateContext();
            ImGui::GetIO().DisplaySize = {640, 480};
            std::filesystem::create_directories(argv[1]);
            {
                OpenNFS::GfxTextRenderer renderer;
                for (int tick : {321, 340, 385, 449, 512}) {
                    glViewport(0, 0, 640, 480);
                    glClearColor(.05f, .06f, .08f, 1.f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    std::array<unsigned char, 3> background;
                    glReadPixels(0, 0, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, background.data());
                    OpenNFS::NFS3::RaceStartState state;
                    auto const signal = OpenNFS::NFS3::StepRaceStart(state, tick);
                    if (!signal)
                        throw std::runtime_error("Missing test signal");
                    glDisable(GL_DEPTH_TEST);
                    glEnable(GL_CULL_FACE);
                    glEnable(GL_BLEND);
                    glDepthMask(GL_FALSE);
                    renderer.DrawCountdown(tick, signal->signal, signal->colour);
                    GLboolean depthMask;
                    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
                    if (glIsEnabled(GL_DEPTH_TEST) || !glIsEnabled(GL_CULL_FACE) || !glIsEnabled(GL_BLEND) || depthMask)
                        throw std::runtime_error("Countdown renderer leaked GL state");
                    glDepthMask(GL_TRUE);
                    if (glGetError() != GL_NO_ERROR)
                        throw std::runtime_error("Countdown OpenGL error");
                    std::vector<unsigned char> pixels(640 * 480 * 3);
                    glReadPixels(0, 0, 640, 480, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                    unsigned changed = 0;
                    for (std::size_t i = 0; i < pixels.size(); i += 3)
                        if (pixels[i] != background[0] || pixels[i + 1] != background[1] || pixels[i + 2] != background[2])
                            ++changed;
                    if (changed < 50)
                        throw std::runtime_error("Countdown produced no visible geometry");
                    auto const path = std::filesystem::path(argv[1]) / (std::to_string(tick) + ".ppm");
                    std::ofstream file(path, std::ios::binary);
                    file << "P6\n640 480\n255\n";
                    for (int row = 479; row >= 0; --row)
                        file.write(reinterpret_cast<char const *>(pixels.data() + row * 640 * 3), 640 * 3);
                    if (!file)
                        throw std::runtime_error("Cannot write rendered frame");
                    std::cout << "Tick " << tick << ": " << changed << " rendered pixels\n";
                }
            }
            ImGui::DestroyContext();

        } catch (std::exception const &error) {

            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Render
