#include "VehicleSelection.h"
#include <limits>

namespace OpenNFS {
    VehicleSelection::VehicleSelection(std::shared_ptr<GLFWwindow> const &window, std::vector<NfsAssetList> const &installedNFS,
                                       std::shared_ptr<Car> const &currentCar, bool rearView)
        : m_inputManager(window), m_carCamera(m_inputManager), m_currentCar(currentCar), m_showroomLight({}, {5.0f, 8.0f, 5.0f}),
          m_fillLight({}, {-5.0f, 3.0f, 2.0f}), m_rimLight({}, {0.0f, 5.0f, -6.0f}) {

        // A slow turntable leaves the original model easy to inspect.
        m_carCamera.EnableCarouselMode(2.5f, 7.5f, rearView ? 35.f : 145.f);
        m_showroomLight.colour = glm::vec4(1.4f, 1.4f, 1.4f, 1.0f);
        m_fillLight.colour = glm::vec4(0.45f, 0.48f, 0.55f, 1.0f);
        m_rimLight.colour = glm::vec4(0.7f, 0.7f, 0.75f, 1.0f);
        m_showroomLight.attenuation = m_fillLight.attenuation = m_rimLight.attenuation = glm::vec3(1, 0, 0);
        m_showroomLight.ChangeTarget(m_currentCar->carBodyModel.position);
        m_showroomLights = {&m_showroomLight, &m_fillLight, &m_rimLight};
        m_carouselTransform.setOrigin(btVector3(0, 0, 0));
        m_carouselTransform.setRotation(btQuaternion(0, 0, 0, 1));
    }

    void VehicleSelection::_UpdateCameras(float const deltaTime) {
        m_carCamera.FollowCar(m_currentCar, deltaTime);
    }

    BaseCamera &VehicleSelection::_GetActiveCamera() {
        return m_carCamera;
    }

    void VehicleSelection::Update(float const deltaTime, float const aspectRatio, bool const allowInteraction, double const scroll, bool const stage) {
        m_inputManager.Scan(false);
        m_inputManager.scrollY = scroll;
        // Menu clicks must not spin or zoom the car.
        if (!allowInteraction) {
            m_inputManager.mouseLeft = m_inputManager.mouseRight = false;
            m_inputManager.scrollY = 0;
        }

        // Update Cameras
        this->_UpdateCameras(deltaTime);
        m_carCamera.projectionMatrix = glm::perspective(glm::radians(30.0f), aspectRatio, 0.01f, 4000.0f);
        if (stage) {
            // Leave the left third for controls without cropping the stage into a panel.
            float const framing = std::min(0.64f, aspectRatio * 0.34f);
            m_carCamera.projectionMatrix[0][0] *= framing;
            m_carCamera.projectionMatrix[1][1] *= framing;
            m_carCamera.projectionMatrix[2][0] = -0.34f;
            m_carCamera.projectionMatrix[2][1] = 0.08f;
        }

        // Set the active camera dependent upon user input and update Frustum
        auto const &activeCamera{this->_GetActiveCamera()};


        m_currentCar->UpdateMeshesToTransform(m_carouselTransform, true);
        if (stage) {
            float floor = std::numeric_limits<float>::max();
            glm::vec3 lo(floor), hi(-floor);
            for (auto model : {&m_currentCar->leftFrontWheelModel, &m_currentCar->rightFrontWheelModel,
                               &m_currentCar->leftRearWheelModel, &m_currentCar->rightRearWheelModel})
                for (auto const &vertex : model->m_vertices) {
                    glm::vec3 const position = model->ModelMatrix * glm::vec4(vertex, 1);
                    lo = glm::min(lo, position); hi = glm::max(hi, position);
                    floor = std::min(floor, position.y);
                }
            if (floor == std::numeric_limits<float>::max()) { floor = -0.3f; lo = {-1, floor, -2}; hi = {1, 1, 2}; }
            auto const center = (lo + hi) * 0.5f;
            auto const extent = glm::max((hi - lo) * 0.65f, glm::vec3(0.1f));
            m_floor.Render(activeCamera, floor, {center.x, center.z, extent.x, extent.z});
        }
        m_carRenderer.Render(m_currentCar, activeCamera, m_showroomLights, 0, true);
    }

    bool VehicleSelection::IsFinished() const {
        return false;
    }
} // namespace OpenNFS
