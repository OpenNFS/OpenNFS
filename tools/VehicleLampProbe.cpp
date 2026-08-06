#include "../src/Renderer/VehicleLampRenderer.h"
#include <GLFW/glfw3.h>
#include <array>
#include <iostream>
#include <stdexcept>

int main() {
    GLFWwindow *window{};
    try {
        if (!glfwInit()) throw std::runtime_error("GLFW unavailable");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        window = glfwCreateWindow(64, 64, "Lamp verification", nullptr, nullptr);
        if (!window) throw std::runtime_error("Hidden GL context unavailable");
        glfwMakeContextCurrent(window);
        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK) throw std::runtime_error("GLEW unavailable");
        while (glGetError() != GL_NO_ERROR) {}
        {
            OpenNFS::VehicleLampRenderer renderer;
            glViewport(0, 0, 64, 64);
            glClearColor(0, 0, 0, 0);
            glDisable(GL_BLEND);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            auto sample = [&](float brightness, double depth, bool fogged) {
                glClearDepth(depth);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                OpenNFS::FogParameters fog;
                fog.enabled = fogged;
                fog.table.fill(1.f);
                renderer.Draw(glm::mat4(1), glm::mat4(1), {0, 0, 0}, {brightness, 0, 0}, .5f, fog);
                std::array<unsigned char, 4> pixel{};
                glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
                GLboolean depthWrite;
                glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
                if (glIsEnabled(GL_BLEND) || glIsEnabled(GL_DEPTH_TEST) || !depthWrite)
                    throw std::runtime_error("Lamp pass leaked GL state");
                return pixel;
            };
            auto const tail = sample(.25f, 1, false);
            auto const brake = sample(1.f, 1, false);
            auto const hidden = sample(1.f, .25, false);
            auto const fogged = sample(1.f, 1, true);
            if (tail[0] < 20 || brake[0] <= tail[0] * 3 || brake[1] != 0 || hidden[0] || fogged[0])
                throw std::runtime_error("Lamp brightness, depth or fog check failed");
            if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Lamp GL error");
            std::cout << "Tail=" << int(tail[0]) << " brake=" << int(brake[0])
                      << "; occlusion, fog and state restoration passed\n";
        }
        glfwDestroyWindow(window);
        glfwTerminate();
    } catch (std::exception const &error) {
        if (window) glfwDestroyWindow(window);
        glfwTerminate();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
