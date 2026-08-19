#include "UIManager.h"

#include <ranges>
#include <algorithm>

#include "UIButton.h"
#include "UIDropdown.h"
#include "UIFont.h"
#include "UIImage.h"
#include "UILayoutLoader.h"
#include "UIResource.h"
#include "UIShape.h"
#include "UISlider.h"
#include "UITextField.h"

namespace OpenNFS {
    UILayoutLoader::CallbackRegistry UIManager::SetupDefaultCallbacks() {
        UILayoutLoader::CallbackRegistry callbacks;

        // Register all UI callbacks here
        callbacks["onLogoClick"] = [] { LOG(INFO) << "Clicked onfsLogo"; };
        callbacks["onBackgroundClick"] = [] { LOG(INFO) << "Clicked backgroundGrille"; };

        return callbacks;
    }

    void UIManager::Initialize(std::string const &layoutPath, UILayoutLoader::CallbackRegistry const &callbacks) {
        // Load UI layout from JSON
        LoadLayout(layoutPath, callbacks);
    }

    UIManager::UIManager() {
        Initialize("../resources/ui/menu/layout/raceOverlay.json", SetupDefaultCallbacks());
    }

    UIManager::UIManager(std::string const &layoutPath, UILayoutLoader::CallbackRegistry const &callbacks) {
        Initialize(layoutPath, callbacks);
    }

    void UIManager::LoadLayout(std::string const &path, UILayoutLoader::CallbackRegistry const &callbacks) {
        m_layoutPath = path;
        m_callbacks = callbacks;
        m_layoutWidth = Config::get().resX;
        m_layoutHeight = Config::get().resY;
        m_uiElements = UILayoutLoader(m_assets->images, m_assets->fonts).LoadLayout(path, callbacks);
        m_focus = -1;
        // Do not carry a held activation into the next screen.
        m_mouseHeld = m_enterHeld = m_escapeHeld = true;
    }

    void UIManager::SetText(std::string const &id, std::string const &text) {
        auto element = GetElementWithID(id);
        if (auto field = std::dynamic_pointer_cast<UITextField>(element)) field->text = text;
        if (auto button = std::dynamic_pointer_cast<UIButton>(element)) button->text = text;
        if (auto dropdown = std::dynamic_pointer_cast<UIDropdown>(element)) dropdown->text = text;
    }

    void UIManager::SetOptions(std::string const &id, std::vector<std::string> options, int selected) {
        if (auto dropdown = std::dynamic_pointer_cast<UIDropdown>(GetElementWithID(id)))
            dropdown->SetOptions(std::move(options), selected);
    }

    void UIManager::SetValue(std::string const &id, float value) {
        if (auto slider = std::dynamic_pointer_cast<UISlider>(GetElementWithID(id))) slider->SetValue(value);
    }

    float UIManager::GetValue(std::string const &id) {
        auto slider = std::dynamic_pointer_cast<UISlider>(GetElementWithID(id));
        return slider ? slider->value : 0.f;
    }

    int UIManager::GetSelection(std::string const &id) {
        auto dropdown = std::dynamic_pointer_cast<UIDropdown>(GetElementWithID(id));
        return dropdown ? dropdown->selectedEntry : -1;
    }

    bool UIManager::HasOpenDropdown() const {
        return std::any_of(m_uiElements.begin(), m_uiElements.end(), [](auto const &element) {
            auto dropdown = std::dynamic_pointer_cast<UIDropdown>(element);
            return dropdown && dropdown->visible && dropdown->enabled && dropdown->isOpened;
        });
    }

    void UIManager::SetImage(std::string const &id, std::string const &resource) {
        auto image = std::dynamic_pointer_cast<UIImage>(GetElementWithID(id));
        auto it = m_assets->images.find(resource);
        if (image) {
            image->visible = it != m_assets->images.end();
            if (image->visible) image->resource = it->second;
        }
    }

    void UIManager::SetEnabled(std::string const &id, bool enabled) {
        if (auto element = GetElementWithID(id)) element->enabled = enabled;
    }

    void UIManager::ResizeToWindow() {
        auto *window = glfwGetCurrentContext();
        if (!window) return;
        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        if (width <= 0 || height <= 0 || (width == m_layoutWidth && height == m_layoutHeight)) return;
        Config::get().resX = width;
        Config::get().resY = height;
        glViewport(0, 0, width, height);
        auto oldElements = std::move(m_uiElements);
        int const focus = m_focus;
        // Recompute geometry while retaining selection labels and control state.
        m_uiElements = UILayoutLoader(m_assets->images, m_assets->fonts).LoadLayout(m_layoutPath, m_callbacks);
        m_layoutWidth = width; m_layoutHeight = height;
        m_focus = focus;
        for (auto const &old : oldElements) {
            if (old->id.empty()) continue;
            auto current = GetElementWithID(old->id);
            if (!current || current->type != old->type) continue;
            current->visible = old->visible;
            current->enabled = old->enabled;
            if (auto label = std::dynamic_pointer_cast<UITextField>(old)) SetText(old->id, label->text);
            if (auto button = std::dynamic_pointer_cast<UIButton>(old)) {
                SetText(old->id, button->text);
                std::static_pointer_cast<UIButton>(current)->backgroundColour = button->backgroundColour;
                std::static_pointer_cast<UIButton>(current)->selected = button->selected;
            }
            if (auto image = std::dynamic_pointer_cast<UIImage>(old))
                std::static_pointer_cast<UIImage>(current)->resource = image->resource;
            if (auto shape = std::dynamic_pointer_cast<UIShape>(old))
                std::static_pointer_cast<UIShape>(current)->samples = shape->samples;
            if (auto slider = std::dynamic_pointer_cast<UISlider>(old)) SetValue(old->id, slider->value);
            if (auto dropdown = std::dynamic_pointer_cast<UIDropdown>(old)) {
                auto target = std::static_pointer_cast<UIDropdown>(current);
                target->entries = dropdown->entries;
                target->text = dropdown->text;
                target->selectedEntry = dropdown->selectedEntry;
                target->isVisible = dropdown->isVisible;
            }
        }
    }

    void UIManager::HandleInput(InputManager const &inputManager) {
        ResizeToWindow();
        bool const click = inputManager.mouseLeft && !m_mouseHeld;
        m_mouseHeld = inputManager.mouseLeft;
        auto *window = glfwGetCurrentContext();
        auto pressed = [window](int key) { return window && glfwGetKey(window, key) == GLFW_PRESS; };
        bool const left = pressed(GLFW_KEY_LEFT), right = pressed(GLFW_KEY_RIGHT);
        bool const leftEdge = left && !m_leftHeld, rightEdge = right && !m_rightHeld;
        m_leftHeld = left; m_rightHeld = right;
        bool const up = pressed(GLFW_KEY_UP);
        bool const down = pressed(GLFW_KEY_DOWN) || pressed(GLFW_KEY_TAB);
        bool const enter = pressed(GLFW_KEY_ENTER) || pressed(GLFW_KEY_SPACE);
        bool const escape = inputManager.escape;
        bool const upEdge = up && !m_upHeld, downEdge = down && !m_downHeld;
        bool const enterEdge = enter && !m_enterHeld, escapeEdge = escape && !m_escapeHeld;
        bool const scrollEdge = inputManager.scrollEvent != m_scrollEvent;
        m_scrollEvent = inputManager.scrollEvent;
        m_upHeld = up; m_downHeld = down; m_enterHeld = enter; m_escapeHeld = escape;
        m_backRequested = false;
        glm::vec2 const cursor{
            inputManager.uiCursorX * Config::get().resX / std::max(1u, Config::get().windowSizeX),
            inputManager.uiCursorY * Config::get().resY / std::max(1u, Config::get().windowSizeY)};
        std::vector<UIElement *> controls;
        UIDropdown *open = nullptr;
        for (auto const &element : m_uiElements) {
            bool control = false;
            if (auto *slider = dynamic_cast<UISlider *>(element.get())) {
                slider->focused = false;
                if (!inputManager.mouseLeft) slider->dragging = false;
                control = true;
            }
            if (auto *button = dynamic_cast<UIButton *>(element.get())) { button->focused = false; control = true; }
            if (auto *dropdown = dynamic_cast<UIDropdown *>(element.get())) {
                dropdown->focused = false;
                dropdown->ConfigurePopup(Config::get().resX, Config::get().resY);
                if (!dropdown->visible || !dropdown->enabled || !dropdown->isVisible) dropdown->isOpened = false;
                if (dropdown->isOpened) open = dropdown;
                control = dropdown->isVisible;
            }
            if (control && element->visible && element->enabled && element->tabOrder >= 0) controls.push_back(element.get());
        }
        std::stable_sort(controls.begin(), controls.end(), [](auto a, auto b) { return a->tabOrder < b->tabOrder; });
        if (!inputManager.mouseLeft) m_popupDragHeld = false;
        if (open && click) m_popupDragHeld = true;
        m_popupCaptured = open != nullptr || m_popupDragHeld;
        if (open) {
            // A cascade owns the whole input event, including an outside click or Escape.
            // Closing it must never activate the control or 3D preview underneath.
            open->focused = true;
            if (escapeEdge) open->isOpened = false;
            else if (enterEdge) open->Commit();
            else if (upEdge || downEdge || scrollEdge)
                open->MoveHighlight(upEdge || (scrollEdge && inputManager.scrollDelta > 0) ? -1 : 1);
            else open->Update(cursor, click);
            return;
        }
        m_backRequested = escapeEdge;
        if (!controls.empty()) {
            if (downEdge || upEdge) {
                int const count = static_cast<int>(controls.size());
                m_focus = m_focus < 0 ? (upEdge ? count - 1 : 0) : (m_focus + (upEdge ? count - 1 : 1)) % count;
            }
            if (m_focus >= static_cast<int>(controls.size())) m_focus = 0;
            if (m_focus >= 0) {
                auto *control = controls[m_focus];
                if (auto *slider = dynamic_cast<UISlider *>(control)) {
                    slider->focused = true;
                    if (leftEdge || rightEdge) slider->SetValue(slider->value + (rightEdge ? 0.05f : -0.05f), true);
                }
                if (auto *button = dynamic_cast<UIButton *>(control)) {
                    button->focused = true;
                    if (enterEdge) button->Activate();
                }
                if (auto *dropdown = dynamic_cast<UIDropdown *>(control)) {
                    dropdown->focused = true;
                    if (enterEdge) { dropdown->Open(); m_popupCaptured = true; return; }
                }
            }
        }
        bool consumed = false;
        for (auto it = m_uiElements.rbegin(); it != m_uiElements.rend(); ++it) {
            auto const &element = *it;
            if (!element->visible) continue;
            bool hit = false;
            if (auto slider = std::dynamic_pointer_cast<UISlider>(element)) hit = slider->Contains(cursor);
            if (auto button = std::dynamic_pointer_cast<UIButton>(element)) hit = button->Contains(cursor);
            if (auto dropdown = std::dynamic_pointer_cast<UIDropdown>(element)) hit = dropdown->Contains(cursor);
            element->Update(cursor, click && !consumed);
            if (hit && click && !consumed) {
                auto focused = std::find(controls.begin(), controls.end(), element.get());
                if (focused != controls.end()) m_focus = static_cast<int>(focused - controls.begin());
            }
            consumed |= hit;
        }
        m_popupCaptured = HasOpenDropdown() || m_popupDragHeld;
    }

    void UIManager::Render(uint32_t firstLayer, uint32_t lastLayer) {
        // UI is composited in painter order and must not inherit the 3D depth buffer.
        GLboolean const depth = glIsEnabled(GL_DEPTH_TEST);
        GLboolean const blend = glIsEnabled(GL_BLEND);
        GLboolean depthMask;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        m_uiRenderer.BeginRenderPass();
        for (auto const &element : m_uiElements) {
            if (!element->visible || element->layer < firstLayer || element->layer > lastLayer) continue;
            switch (element->type) {
            case UIElementType::Slider: m_uiRenderer.RenderSlider(static_cast<UISlider *>(element.get())); break;
            case UIElementType::Button: m_uiRenderer.RenderButton(static_cast<UIButton *>(element.get())); break;
            case UIElementType::Dropdown: m_uiRenderer.RenderDropdown(static_cast<UIDropdown *>(element.get())); break;
            case UIElementType::TextField: m_uiRenderer.RenderTextField(static_cast<UITextField *>(element.get())); break;
            case UIElementType::Image: m_uiRenderer.RenderImage(static_cast<UIImage *>(element.get())); break;
            case UIElementType::Shape: m_uiRenderer.RenderShape(static_cast<UIShape *>(element.get())); break;
            }
        }
        // Popups are always composited after their page and 3D preview.
        for (auto const &element : m_uiElements) {
            if (element->visible && element->layer >= firstLayer && element->layer <= lastLayer)
                if (auto dropdown = std::dynamic_pointer_cast<UIDropdown>(element)) m_uiRenderer.RenderDropdownPopup(dropdown.get());
        }
        m_uiRenderer.EndRenderPass();
        glDepthMask(depthMask);
        if (depth) glEnable(GL_DEPTH_TEST);
        if (!blend) glDisable(GL_BLEND);
    }

    void UIManager::Update(InputManager const &inputManager) {
        HandleInput(inputManager);
        Render();
    }
    std::shared_ptr<UIElement> UIManager::GetElementWithID(std::string _id) {
        for (auto element : m_uiElements) {
            if (element.get()->id == _id) {
                return element;
            }
        }
        return nullptr;
    }
} // namespace OpenNFS
