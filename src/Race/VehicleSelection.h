#pragma once

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "../Camera/CarCamera.h"
#include "../Camera/FreeCamera.h"
#include "../Config.h"
#include "../Input/InputManager.h"
#include "../Physics/PhysicsManager.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/ShowroomFloor.h"

namespace OpenNFS {
    class VehicleSelection {
      public:
        VehicleSelection(std::shared_ptr<GLFWwindow> const &window, std::vector<NfsAssetList> const &installedNFS,
                         std::shared_ptr<Car> const &currentCar, bool rearView = false);

        void Update(float deltaTime, float aspectRatio, bool allowInteraction, double scroll, bool stage = false);
        [[nodiscard]] bool IsFinished() const;

      private:
        BaseCamera &_GetActiveCamera();
        void _UpdateCameras(float deltaTime);

        InputManager m_inputManager;
        CarCamera m_carCamera;
        std::shared_ptr<Car> m_currentCar;
        btTransform m_carouselTransform{};
        GlobalLight m_showroomLight;
        GlobalLight m_fillLight;
        GlobalLight m_rimLight;
        std::vector<BaseLight const *> m_showroomLights;

        CarRenderer m_carRenderer;
        ShowroomFloor m_floor;
    };
} // namespace OpenNFS
