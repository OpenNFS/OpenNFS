#include "InputManager.h"

#include "../Config.h"

namespace OpenNFS {
    InputManager::InputManager(std::shared_ptr<GLFWwindow> const &window) : m_window(window) {
        glfwSetWindowUserPointer(m_window.get(), this);
        glfwSetScrollCallback(m_window.get(), ScrollCallback);
    }

    void InputManager::Scan(bool allowDrivingCapture) {
        accelerate = glfwGetKey(m_window.get(), GLFW_KEY_W) == GLFW_PRESS;
        reverse = glfwGetKey(m_window.get(), GLFW_KEY_R) == GLFW_PRESS;
        brakes = glfwGetKey(m_window.get(), GLFW_KEY_S) == GLFW_PRESS;
        handbrakes = glfwGetKey(m_window.get(), GLFW_KEY_SPACE) == GLFW_PRESS;
        right = glfwGetKey(m_window.get(), GLFW_KEY_D) == GLFW_PRESS;
        left = glfwGetKey(m_window.get(), GLFW_KEY_A) == GLFW_PRESS;
        bool const lightsKeyCurrent = glfwGetKey(m_window.get(), GLFW_KEY_L) == GLFW_PRESS;
        // Rising edge detection
        lights = lightsKeyCurrent && !m_lightsKeyPrev;
        m_lightsKeyPrev = lightsKeyCurrent;
        bool const mapKey = glfwGetKey(m_window.get(), GLFW_KEY_TAB) == GLFW_PRESS;
        cycleMap = mapKey && !m_mapKeyPrev && !ImGui::GetIO().WantCaptureKeyboard;
        m_mapKeyPrev = mapKey;
        bool const cameraKey = glfwGetKey(m_window.get(), GLFW_KEY_C) == GLFW_PRESS;
        cycleCamera = cameraKey && !m_cameraKeyPrev && allowDrivingCapture && !ImGui::GetIO().WantCaptureKeyboard;
        m_cameraKeyPrev = cameraKey;
        bool const zoomIn = glfwGetKey(m_window.get(), GLFW_KEY_KP_ADD) == GLFW_PRESS;
        bool const zoomOut = glfwGetKey(m_window.get(), GLFW_KEY_KP_SUBTRACT) == GLFW_PRESS;
        mapZoom = ImGui::GetIO().WantCaptureKeyboard ? 0 : int(zoomIn && !m_mapZoomInPrev) - int(zoomOut && !m_mapZoomOutPrev);
        m_mapZoomInPrev = zoomIn;
        m_mapZoomOutPrev = zoomOut;
        bool const shiftUpCurrent = glfwGetKey(m_window.get(), GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS;
        shiftUp = shiftUpCurrent && !m_shiftUpKeyPrev;
        m_shiftUpKeyPrev = shiftUpCurrent;
        bool const shiftDownCurrent = glfwGetKey(m_window.get(), GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS;
        shiftDown = shiftDownCurrent && !m_shiftDownKeyPrev;
        m_shiftDownKeyPrev = shiftDownCurrent;
        reset = glfwGetKey(m_window.get(), GLFW_KEY_BACKSPACE) == GLFW_PRESS;
        escape = glfwGetKey(m_window.get(), GLFW_KEY_ESCAPE) == GLFW_PRESS;
        camSpeedUp = glfwGetKey(m_window.get(), GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;

        cameraForwards = accelerate;
        cameraBackwards = brakes;
        cameraLeft = left;
        cameraRight = right;

        // Calculate mouse delta
        double currentX, currentY;
        glfwGetCursorPos(m_window.get(), &currentX, &currentY);
        mouseDeltaX = currentX - cursorX;
        mouseDeltaY = currentY - cursorY;
        cursorX = currentX;
        cursorY = currentY;
        mouseLeft = (glfwGetMouseButton(m_window.get(), GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
        mouseRight = (glfwGetMouseButton(m_window.get(), GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
        scrollY *= kScrollAttenuation;

        // Cursor Y needs to be inverted
        uiCursorX = cursorX;
        uiCursorY = (Config::get().windowSizeY) - cursorY;

        // Detect a click on the 3D Window by detecting a click that isn't on ImGui
        if (!allowDrivingCapture) {
            m_windowStatus = UI;
            glfwSetInputMode(m_window.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        } else if (mouseLeft && !ImGui::GetIO().WantCaptureMouse) {
            m_windowStatus = GAME;
            glfwSetInputMode(m_window.get(), GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
        } else if (escape) {
            m_windowStatus = UI;
            glfwSetInputMode(m_window.get(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }
    }

    void InputManager::SetDrivingCapture(bool captured) {
        m_windowStatus = captured ? GAME : UI;
        glfwSetInputMode(m_window.get(), GLFW_CURSOR, captured ? GLFW_CURSOR_HIDDEN : GLFW_CURSOR_NORMAL);
        mouseDeltaX = mouseDeltaY = 0;
    }

    void InputManager::ResetCursorPosition() const {
        glfwSetCursorPos(m_window.get(), Config::get().windowSizeX / 2, Config::get().windowSizeY / 2);
    }

    WindowStatus InputManager::GetWindowStatus() const {
        return m_windowStatus;
    }

    void InputManager::ScrollCallback(GLFWwindow *window, double xoffset, double yoffset) {
        auto *inputManager = static_cast<InputManager *>(glfwGetWindowUserPointer(window));
        if (inputManager) {
            inputManager->scrollY = yoffset;
            inputManager->scrollDelta = yoffset;
            ++inputManager->scrollEvent;
        }
    }
} // namespace OpenNFS
