#pragma once

#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <stdexcept>

namespace OpenNFS::Tools {
    // Keep this alive until all GL resources created by the command are destroyed.
    class GraphicsContext {
      public:
        GraphicsContext(int width, int height, int major = 3, int minor = 3) {
            if (!glfwInit())
                throw std::runtime_error("Cannot initialize GLFW");
            try {
                glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
                glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, major);
                glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, minor);
                glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
                m_window = glfwCreateWindow(width, height, "OpenNFS graphics check", nullptr, nullptr);
                if (!m_window)
                    throw std::runtime_error("Cannot create hidden OpenGL context");
                glfwMakeContextCurrent(m_window);
                glewExperimental = GL_TRUE;
                if (glewInit() != GLEW_OK)
                    throw std::runtime_error("Cannot initialize GLEW");
                while (glGetError() != GL_NO_ERROR) {
                }
            } catch (...) {
                Close();
                throw;
            }
        }
        ~GraphicsContext() {
            Close();
        }
        GraphicsContext(GraphicsContext const &) = delete;
        GraphicsContext &operator=(GraphicsContext const &) = delete;

      private:
        void Close() {
            if (m_window)
                glfwDestroyWindow(m_window);
            m_window = nullptr;
            glfwTerminate();
        }
        GLFWwindow *m_window{};
    };
} // namespace OpenNFS::Tools
