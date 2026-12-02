#include "../../src/Renderer/RaceHudRenderer.h"
#include "../../src/Renderer/RearViewTarget.h"
#include "../GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <backends/imgui_impl_opengl3.h>
#include <fstream>
#include <iostream>

namespace OpenNFS::Tools::Render {

    int CaptureHUD(int argc, char **argv) {
        try {
            if (argc != 5)
                throw std::runtime_error("Usage: RenderTool hud 3|4 digital|analog 4:3|wide output.ppm");
            int const width = std::string(argv[3]) == "wide" ? 1280 : 800, height = std::string(argv[3]) == "wide" ? 720 : 600;
            OpenNFS::Tools::GraphicsContext graphics(width, height);
            ImGui::CreateContext();
            ImGui::GetIO().IniFilename = nullptr;
            ImGui::GetIO().DisplaySize = {float(width), float(height)};
            ImGui::GetIO().DeltaTime = 1.f / 60;
            ImGui_ImplOpenGL3_Init("#version 330 core");
            {
                OpenNFS::RearViewTarget mirror;
                glViewport(3, 7, 100, 120);
                glEnable(GL_SCISSOR_TEST);
                glScissor(1, 2, 3, 4);
                glDepthMask(GL_FALSE);
                auto checkState = [&] {
                    GLint viewport[4], box[4], framebuffer{}, active{};
                    GLboolean depth{};
                    glGetIntegerv(GL_VIEWPORT, viewport);
                    glGetIntegerv(GL_SCISSOR_BOX, box);
                    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
                    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
                    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth);
                    if (viewport[0] != 3 || viewport[1] != 7 || viewport[2] != 100 || viewport[3] != 120 || box[0] != 1 || box[1] != 2 ||
                        box[2] != 3 || box[3] != 4 || framebuffer || depth || active != GL_TEXTURE0 || !glIsEnabled(GL_SCISSOR_TEST))
                        throw std::runtime_error("Mirror changed caller GL state");
                };
                try {
                    mirror.Render(32, 16, [] { throw std::runtime_error("Fixture exception"); });
                } catch (std::runtime_error const &) {
                }
                checkState();
                mirror.Render(64, 32, [] {
                    glClearColor(0, 0, 1, 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(0, 0, 32, 16);
                    glClearColor(1, 0, 0, 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glActiveTexture(GL_TEXTURE3);
                });
                checkState();
                glDisable(GL_SCISSOR_TEST);
                glDepthMask(GL_TRUE);
                OpenNFS::RaceHudRenderer hud;
                ImGui_ImplOpenGL3_NewFrame();
                ImGui::NewFrame();
                OpenNFS::RaceTelemetry telemetry{65, 6500, 8000, 4, true};
                OpenNFS::RaceStanding standing{2, 4, 1, 8, 8120, 2100, 6020, 6020, false};
                if (!hud.Draw(telemetry, std::string(argv[1]) == "4" ? NFSVersion::NFS_4 : NFSVersion::NFS_3, true, standing,
                              std::string(argv[2]) == "analog", mirror.Texture()))
                    throw std::runtime_error("HUD assets failed");
                ImGui::Render();
                glViewport(0, 0, width, height);
                glClearColor(.3f, .35f, .4f, 1);
                glClear(GL_COLOR_BUFFER_BIT);
                ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("HUD GL error");
                auto const rectangle = hud.RearViewRectangle(std::string(argv[1]) == "4" ? NFSVersion::NFS_4 : NFSVersion::NFS_3, 8000);
                if (!rectangle)
                    throw std::runtime_error("Mirror rectangle missing");
                auto pixel = [&](float x, float y, int channel) {
                    int const px = int((rectangle->x + rectangle->width * x) * width);
                    int const py = height - 1 - int((rectangle->y + rectangle->height * y) * height);
                    return pixels[(py * width + px) * 3 + channel];
                };
                if (pixel(.75f, .75f, 0) < 240 || pixel(.75f, .75f, 2) > 10 || pixel(.25f, .25f, 2) < 240 || pixel(.25f, .25f, 0) > 10)
                    throw std::runtime_error("Mirror orientation or compositing failed");
                std::ofstream out(argv[4], std::ios::binary);
                out << "P6\n" << width << ' ' << height << "\n255\n";
                for (int y = height - 1; y >= 0; --y)
                    out.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
                if (!out)
                    throw std::runtime_error("HUD capture failed");
            }
            ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();

        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Render
