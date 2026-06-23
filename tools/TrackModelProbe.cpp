#include "../src/Menu/TrackModelPreview.h"
#include <GLFW/glfw3.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>
int main(int argc, char **argv) {
    GLFWwindow *window = nullptr;
    try {
        if (argc != 5)
            throw std::runtime_error("Usage: TrackModelProbe 3|4 track output.ppm rotation-steps");
        auto worker = g3::LogWorker::createLogWorker();
        g3::initializeLogging(worker.get());
        if (!glfwInit())
            throw std::runtime_error("GLFW failed");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        window = glfwCreateWindow(512, 512, "Track model verification", nullptr, nullptr);
        if (!window)
            throw std::runtime_error("Hidden context failed");
        glfwMakeContextCurrent(window);
        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK)
            throw std::runtime_error("GLEW failed");
        while (glGetError() != GL_NO_ERROR) {
        }
        {
            OpenNFS::TrackModelPreview model;
            if (!model.Load(std::string(argv[1]) == "3" ? NFSVersion::NFS_3 : NFSVersion::NFS_4, argv[2]))
                throw std::runtime_error("Missing track model");
            glViewport(7, 9, 311, 277);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glEnable(GL_CULL_FACE);
            glEnable(GL_SCISSOR_TEST);
            glScissor(0, 0, 1, 1);
            glActiveTexture(GL_TEXTURE3);
            auto image = model.Render(0);
            for (int i = 0; i < std::stoi(argv[4]); ++i)
                image = model.Render(.1f);
            GLint viewport[4], activeTexture;
            GLboolean depthMask;
            glGetIntegerv(GL_VIEWPORT, viewport);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
            if (viewport[0] != 7 || viewport[1] != 9 || viewport[2] != 311 || viewport[3] != 277 ||
                activeTexture != GL_TEXTURE3 || depthMask || glIsEnabled(GL_DEPTH_TEST) ||
                !glIsEnabled(GL_BLEND) || !glIsEnabled(GL_CULL_FACE) || !glIsEnabled(GL_SCISSOR_TEST))
                throw std::runtime_error("Preview changed caller render state");
            std::vector<unsigned char> pixels(image.width * image.height * 4);
            glBindTexture(GL_TEXTURE_2D, image.textureID);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            size_t covered = 0;
            for (size_t i = 3; i < pixels.size(); i += 4)
                covered += pixels[i] != 0;
            if (!covered)
                throw std::runtime_error("No visible model pixels");
            std::ofstream output(argv[3], std::ios::binary);
            output << "P6\n" << image.width << ' ' << image.height << "\n255\n";
            for (size_t i = 0; i < pixels.size(); i += 4)
                output.write(reinterpret_cast<char const *>(pixels.data() + i), 3);
            if (!output)
                throw std::runtime_error("Capture write failed");
            std::cout << "triangles=" << model.TriangleCount() << " covered=" << covered << '\n';
        }
        if (auto error = glGetError(); error != GL_NO_ERROR)
            throw std::runtime_error("Preview GL error: " + std::to_string(error));
        glfwDestroyWindow(window);
        glfwTerminate();
    } catch (std::exception const &error) {
        if (window)
            glfwDestroyWindow(window);
        glfwTerminate();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
