#include "../../src/Audio/NFS4/MusicSelection.h"
#include "../../src/Race/NFS4/WheelMarkTrail.h"
#include "../../src/Renderer/SkidMarkRenderer.h"
#include "../GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>

namespace OpenNFS::Tools::Render {

    int CaptureSkids(int argc, char **argv) {
        try {
            if (argc != 3 && argc != 4)
                throw std::runtime_error("Usage: RenderTool skids sfx.fsh output.ppm [--nfs3]");
            bool const nfs3 = argc == 4 && std::string(argv[3]) == "--nfs3";
            auto worker = g3::LogWorker::createLogWorker();
            g3::initializeLogging(worker.get());
            OpenNFS::Tools::GraphicsContext graphics(512, 512);
            {
                OpenNFS::SkidMarkRenderer renderer;
                renderer.LoadOriginalTextures(argv[1], !nfs3);
                std::vector<OpenNFS::NFS4::SkidMarks::BlockMarks> blocks(1);
                OpenNFS::NFS4::MusicRandom random;
                for (unsigned lane = 0; lane < 3; ++lane) {
                    OpenNFS::NFS4::WheelMarkTrail trail;
                    for (int tick = 1; tick <= 9; ++tick) {
                        auto mark = trail.Update(
                            tick, true, true, {float(lane) * 1.5f - 1.5f, 0, float(tick) * .5f - 2.5f}, {0, 1, 0},
                            lane == 2 && !nfs3 ? OpenNFS::NFS4::WheelMarkType::Ground : OpenNFS::NFS4::WheelMarkType::Rubber, {1, .18f});
                        if (mark)
                            blocks[0].Add(*mark, {}, random);
                    }
                }
                glViewport(0, 0, 512, 512);
                glClearColor(.7f, .7f, .7f, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glEnable(GL_DEPTH_TEST);
                glEnable(GL_CULL_FACE);
                glDisable(GL_BLEND);
                GLuint callerArray;
                glGenTextures(1, &callerArray);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D_ARRAY, callerArray);
                glDepthMask(GL_TRUE);
                glActiveTexture(GL_TEXTURE3);
                glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
                renderer.RenderOriginal(glm::ortho(-3.f, 3.f, -3.f, 3.f, .1f, 20.f),
                                        glm::lookAt(glm::vec3(0, 10, 0), glm::vec3(0), glm::vec3(0, 0, -1)), blocks);
                GLint active, equation;
                GLboolean depth;
                glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
                glGetBooleanv(GL_DEPTH_WRITEMASK, &depth);
                glGetIntegerv(GL_BLEND_EQUATION_RGB, &equation);
                if (active != GL_TEXTURE3 || equation != GL_FUNC_REVERSE_SUBTRACT || !depth || !glIsEnabled(GL_CULL_FACE) ||
                    glIsEnabled(GL_BLEND))
                    throw std::runtime_error("Skid pass changed caller state");
                GLint restoredArray;
                glActiveTexture(GL_TEXTURE1);
                glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &restoredArray);
                if (static_cast<GLuint>(restoredArray) != callerArray)
                    throw std::runtime_error("Skid pass changed caller texture array");
                glActiveTexture(GL_TEXTURE3);
                glDeleteTextures(1, &callerArray);
                if (glGetError())
                    throw std::runtime_error("Skid pass GL error");
                std::vector<unsigned char> pixels(512 * 512 * 3);
                glReadPixels(0, 0, 512, 512, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                std::size_t covered = 0;
                for (std::size_t i = 0; i < pixels.size(); i += 3)
                    covered += pixels[i] < 170;
                if (covered < 1000)
                    throw std::runtime_error("Skid textures produced insufficient pixels");
                std::ofstream output(argv[2], std::ios::binary);
                output << "P6\n512 512\n255\n";
                output.write(reinterpret_cast<char const *>(pixels.data()), pixels.size());
                if (!output)
                    throw std::runtime_error("Capture failed");
                std::cout << "marks=" << blocks[0].count << " covered_pixels=" << covered << " GL_errors=0\n";
            }
            if (glGetError())
                throw std::runtime_error("Skid destruction GL error");

            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Render
