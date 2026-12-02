#pragma once

#include "../../src/Config.h"
#include "../../src/Util/Logger.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <memory>
#include <string>

namespace OpenNFS::Tools {
    struct SceneOptions {
        NFSVersion version{}, carVersion{};
        std::string trackName, carName, roadRow, output, mode;
        bool night{}, explicitCarVersion{};
        bool Bullet() const {
            return mode == "bullet";
        }
        bool TextureAnimation() const {
            return mode == "textures";
        }
        bool SurfaceParticles() const {
            return mode == "particle-surfaces";
        }
        bool Particles() const {
            return SurfaceParticles() || mode == "particles";
        }
        static SceneOptions Parse(int argc, char **argv);
    };

    struct SceneContext {
        static constexpr int Width = 1280, Height = 720;
        SceneOptions options;
        std::shared_ptr<Logger> logger;
        std::shared_ptr<GLFWwindow> window;

        explicit SceneContext(SceneOptions options);
        ~SceneContext();
        SceneContext(SceneContext const &) = delete;
        SceneContext &operator=(SceneContext const &) = delete;

      private:
        void Close();
        bool m_glfw{}, m_imgui{}, m_implot{}, m_glfwBackend{}, m_glBackend{};
    };
} // namespace OpenNFS::Tools
