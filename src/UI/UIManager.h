#pragma once

#include <map>
#include <string>

#include "../Input/InputManager.h"
#include "../Renderer/UIRenderer.h"
#include "UIElement.h"
#include "UIAssets.h"
#include "UIFont.h"
#include "UILayoutLoader.h"
#include "UIResource.h"

namespace OpenNFS {
    class UIManager {
      public:
        UIManager();
        // Constructor that accepts custom callbacks and layout path
        UIManager(std::string const &layoutPath, UILayoutLoader::CallbackRegistry const &callbacks);
        ~UIManager() = default;
        void Update(InputManager const &inputManager);
        void HandleInput(InputManager const &inputManager);
        void Render(uint32_t firstLayer = 0, uint32_t lastLayer = 200);
        void LoadLayout(std::string const &path, UILayoutLoader::CallbackRegistry const &callbacks);
        void SetText(std::string const &id, std::string const &text);
        void SetImage(std::string const &id, std::string const &resource);
        void SetEnabled(std::string const &id, bool enabled);
        void SetOptions(std::string const &id, std::vector<std::string> options, int selected);
        void SetValue(std::string const &id, float value);
        float GetValue(std::string const &id);
        int GetSelection(std::string const &id);
        bool HasOpenDropdown() const;
        bool CapturedInput() const { return m_popupCaptured; }
        bool BackRequested() const { return m_backRequested; }
        void ResizeToWindow();

        std::vector<std::shared_ptr<UIElement>> m_uiElements;

        std::shared_ptr<UIElement> GetElementWithID(std::string _id);

      private:
        std::shared_ptr<UIAssets const> m_assets{UIAssets::Acquire()};
        UIRenderer m_uiRenderer{m_assets->atlases};
        bool m_popupCaptured{false};
        bool m_popupDragHeld{false};
        uint64_t m_scrollEvent{};
        bool m_mouseHeld{true};
        bool m_upHeld{true}, m_downHeld{true}, m_enterHeld{true}, m_escapeHeld{true};
        bool m_leftHeld{true}, m_rightHeld{true};
        bool m_backRequested{false};
        int m_focus{-1};
        std::string m_layoutPath;
        UILayoutLoader::CallbackRegistry m_callbacks;
        uint32_t m_layoutWidth{}, m_layoutHeight{};

        // Setup default callbacks for UI elements (used by default constructor)
        static UILayoutLoader::CallbackRegistry SetupDefaultCallbacks();

        // Common initialization logic
        void Initialize(std::string const &layoutPath, UILayoutLoader::CallbackRegistry const &callbacks);
    };
} // namespace OpenNFS
