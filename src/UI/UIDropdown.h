#pragma once

#include <vector>
#include <string>
#include <chrono>

#include "UIElement.h"
#include "UIResource.h"

namespace OpenNFS {
    class UIDropdown final : public UIElement {
      public:
        UIDropdown(UIResource const &_resource, UIResource const &_entryResource, std::string const &_text, glm::vec4 const &_textColour, glm::vec4 const &_textHoverColour,
                 float _scale, uint32_t _layer, glm::vec2 const &_location, glm::vec2 const &_textOffset, std::vector<std::string> _entries, std::string _id = "",
                 std::string const &_fontName = "default", bool const visible = true);
        void Update(glm::vec2 const &cursorPosition, bool click) override;

        void UpdateAt(glm::vec2 const &cursor, bool click, std::chrono::steady_clock::time_point now);

        void AddEntry(std::string entry);

        int GetSelectedEntryIndex() const { return selectedEntry; }
        void SetOptions(std::vector<std::string> options, int selected);
        void Open();
        void MoveHighlight(int direction);
        void Commit();
        void ConfigurePopup(float screenWidth, float screenHeight);
        bool Contains(glm::vec2 point) const;
        int EntryAt(glm::vec2 point) const;
        glm::vec2 EntryLocation(int index) const;

        glm::vec2 size;
        glm::vec4 popupColour{0.0f, 0.0f, 0.5f, 1.0f};
        glm::vec4 popupHighlightColour{0.0f};
        glm::vec4 popupBorderColour{0.0f};
        glm::vec2 popupLocation{}; // bottom-left of the visible list
        float entryWidth{}, entryHeight{}, textScale{1};
        int maxVisibleRows{8}, visibleRows{}, firstVisible{}, highlighted{-1};
        bool focused{}, hovered{};
        glm::vec2 lastCursor{-1, -1};

        UIResource const *hoverResource{nullptr};
        bool showArrow{true};
        UIResource const &resource;
        UIResource const &entryResource;
        std::string text;
        glm::vec4 textColour;
        glm::vec4 originalTextColour;
        glm::vec4 textHoverColour;
        glm::vec2 textOffset;
        std::string fontName;
        bool isOpened = false;
        std::vector<std::string> entries;
        int selectedEntry = -1;
        bool isVisible = true;
      private:
        int m_scrollDirection{};
        std::chrono::steady_clock::time_point m_nextScroll{};
    };
} // namespace OpenNFS
