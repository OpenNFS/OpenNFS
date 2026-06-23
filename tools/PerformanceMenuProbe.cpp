#include "../src/Menu/RaceLoadingScreen.h"
#include "../src/Menu/VehiclePerformance.h"
#include "../src/UI/UIManager.h"
#include "../src/UI/UIShape.h"
#include <GLFW/glfw3.h>
#include <NFS3/NFS3Loader.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>

int main(int argc, char **argv) {
    GLFWwindow *window = nullptr;
    try {
        if (argc != 3 && argc != 4)
            throw std::runtime_error(
                "Usage: PerformanceMenuProbe modern|compact|classic output.ppm [NFS3-car-path], or loading output.ppm [stage]");
        auto worker = g3::LogWorker::createLogWorker();
        g3::initializeLogging(worker.get());
        if (!glfwInit())
            throw std::runtime_error("GLFW failed");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        bool const classic = std::string(argv[1]) == "classic";
        bool const compact = std::string(argv[1]) == "compact";
        int const width = classic || compact ? 1280 : 1600, height = classic ? 960 : compact ? 720 : 900;
        window = glfwCreateWindow(width, height, "Performance layout verification", nullptr, nullptr);
        if (!window)
            throw std::runtime_error("Hidden context failed");
        glfwMakeContextCurrent(window);
        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK)
            throw std::runtime_error("GLEW failed");
        while (glGetError() != GL_NO_ERROR) {
        }
        OpenNFS::Config::get().resX = width;
        OpenNFS::Config::get().resY = height;
        {
            if (std::string(argv[1]) == "loading") {
                OpenNFS::RaceLoadingScreen screen(NFSVersion::NFS_3, "trk000");
                glViewport(0, 0, width, height);
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                screen.Render(argc == 4 ? static_cast<unsigned>(std::stoul(argv[3])) : 0);
                if (auto error = glGetError(); error != GL_NO_ERROR)
                    throw std::runtime_error("Loading screen draw error: " + std::to_string(error));
            } else {
                OpenNFS::UIManager ui(std::string("../resources/ui/menu/layout/") + (classic ? "classic/" : "") + "vehicleSelection.json",
                                      {});
                LibOpenNFS::Car car(LibOpenNFS::Car::MetaData(), NFSVersion::NFS_3, "fixture");
                car.physicsData.torqueCurve = {0,   80,  110, 150, 180, 200, 230, 250, 260, 270, 280,
                                               285, 280, 275, 265, 250, 225, 200, 170, 140, 100};
                if (argc == 4)
                    car = LibOpenNFS::NFS3::Loader::LoadCar(argv[3], "performance-probe-car");
                auto const data = OpenNFS::DescribePerformance(car, true);
                ui.SetText("carName", "Performance preview");
                for (auto const &element : ui.m_uiElements)
                    if (element->id.starts_with("performance") || element->id.starts_with("torque"))
                        element->visible = true;
                for (size_t i = 0; i < data.lines.size(); ++i)
                    ui.SetText("performanceRow" + std::to_string(i), data.lines[i]);
                ui.SetText("torqueTitle", "TORQUE CURVE (relative to peak)");
                ui.SetText("torqueAxis", data.torqueAxis);
                std::static_pointer_cast<OpenNFS::UIShape>(ui.GetElementWithID("torqueGraph"))->samples = data.torque;
                glViewport(0, 0, width, height);
                glEnable(GL_BLEND);
                glEnable(GL_DEPTH_TEST);
                glClearColor(.08f, .09f, .1f, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                ui.Render();
            }
            std::vector<unsigned char> pixels(width * height * 3);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            if (auto error = glGetError(); error != GL_NO_ERROR)
                throw std::runtime_error("UI OpenGL error: " + std::to_string(error));
            std::ofstream out(argv[2], std::ios::binary);
            out << "P6\n" << width << ' ' << height << "\n255\n";
            for (int y = height - 1; y >= 0; --y)
                out.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
            if (!out)
                throw std::runtime_error("Capture write failed");
        }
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
