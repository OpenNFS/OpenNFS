#include "UIDropdown.h"
#include <algorithm>

namespace OpenNFS {
    UIDropdown::UIDropdown(UIResource const &button, UIResource const &entry, std::string const &label,
                           glm::vec4 const &colour, glm::vec4 const &hoverColour, float scale, uint32_t layer,
                           glm::vec2 const &location, glm::vec2 const &offset, std::vector<std::string> options,
                           std::string id, std::string const &font, bool visible)
        : UIElement(UIElementType::Dropdown, scale, layer, location, id), size(button.width, button.height),
          entryWidth(entry.width), entryHeight(entry.height), resource(button), entryResource(entry), text(label),
          textColour(colour), originalTextColour(colour), textHoverColour(hoverColour), textOffset(offset), fontName(font),
          isVisible(visible) {
        SetOptions(std::move(options), -1);
    }

    void UIDropdown::SetOptions(std::vector<std::string> options, int selected) {
        entries = std::move(options);
        selectedEntry = selected >= 0 && selected < static_cast<int>(entries.size()) ? selected : -1;
        highlighted = selectedEntry;
        firstVisible = 0;
        isOpened = false;
    }

    bool UIDropdown::Contains(glm::vec2 point) const {
        return visible && isVisible && enabled && point.x >= location.x && point.x < location.x + size.x * scale &&
               point.y >= location.y && point.y < location.y + size.y * scale;
    }

    void UIDropdown::ConfigurePopup(float screenWidth, float screenHeight) {
        float const rowHeight = std::max(1.0f, entryHeight * scale);
        visibleRows = std::min({static_cast<int>(entries.size()), std::max(1, maxVisibleRows),
                               std::max(1, static_cast<int>(screenHeight / rowHeight))});
        float const width = entryWidth * scale;
        float const height = visibleRows * rowHeight;
        // NFS3-style cascade to the right; keep it within the framebuffer at either edge.
        popupLocation.x = std::clamp(location.x + size.x * scale, 0.0f, std::max(0.0f, screenWidth - width));
        popupLocation.y = std::clamp(location.y + size.y * scale - height, 0.0f, std::max(0.0f, screenHeight - height));
        firstVisible = std::clamp(firstVisible, 0, std::max(0, static_cast<int>(entries.size()) - visibleRows));
    }

    glm::vec2 UIDropdown::EntryLocation(int index) const {
        return popupLocation + glm::vec2(0, (visibleRows - 1 - (index - firstVisible)) * entryHeight * scale);
    }

    int UIDropdown::EntryAt(glm::vec2 point) const {
        if (!isOpened || point.x < popupLocation.x || point.x >= popupLocation.x + entryWidth * scale ||
            point.y < popupLocation.y || point.y >= popupLocation.y + visibleRows * entryHeight * scale) return -1;
        return firstVisible + visibleRows - 1 - static_cast<int>((point.y - popupLocation.y) / (entryHeight * scale));
    }

    void UIDropdown::Open() {
        if (!visible || !enabled || !isVisible || entries.empty()) return;
        m_scrollDirection = 0;
        isOpened = true;
        highlighted = std::max(0, selectedEntry);
        MoveHighlight(0);
    }

    void UIDropdown::MoveHighlight(int direction) {
        m_scrollDirection = 0;
        if (entries.empty()) return;
        highlighted = std::clamp(highlighted + direction, 0, static_cast<int>(entries.size()) - 1);
        int const rows = std::max(1, visibleRows);
        firstVisible = std::clamp(firstVisible, std::max(0, highlighted - rows + 1), highlighted);
    }

    void UIDropdown::Commit() {
        if (!isOpened || highlighted < 0 || highlighted >= static_cast<int>(entries.size())) return;
        bool const changed = selectedEntry != highlighted;
        selectedEntry = highlighted;
        isOpened = false;
        // Only a committed change invokes the selection callback.
        if (changed) Activate();
    }

    void UIDropdown::Update(glm::vec2 const &cursor, bool click) {
        UpdateAt(cursor, click, std::chrono::steady_clock::now());
    }

    void UIDropdown::UpdateAt(glm::vec2 const &cursor, bool click, std::chrono::steady_clock::time_point now) {
        if (!isVisible || !visible || !enabled || entries.empty()) { isOpened = false; hovered = false; return; }
        bool const moved = cursor != lastCursor;
        lastCursor = cursor;
        hovered = Contains(cursor);
        if (isOpened) {
            int const entry = EntryAt(cursor);
            // Dwell at an edge to reveal long lists without requiring a wheel.
            // Row-sized steps keep labels readable and never commit a choice.
            int direction = 0;
            float const rowHeight = entryHeight * scale;
            float const top = popupLocation.y + visibleRows * rowHeight;
            // Include the border and a small outside margin: resting on the
            // bottom/top edge must work as well as hovering over its last row.
            float const margin = 8.f * scale;
            bool const withinColumn = cursor.x >= popupLocation.x - margin &&
                cursor.x <= popupLocation.x + entryWidth * scale + margin;
            if (withinColumn && !click && visibleRows < static_cast<int>(entries.size())) {
                if (cursor.y >= top - rowHeight && cursor.y <= top + margin && firstVisible > 0) direction = -1;
                else if (cursor.y >= popupLocation.y - margin && cursor.y <= popupLocation.y + rowHeight &&
                         firstVisible + visibleRows < static_cast<int>(entries.size())) direction = 1;
            }
            constexpr auto edgeDelay = std::chrono::milliseconds(350);
            constexpr auto scrollInterval = std::chrono::milliseconds(120);
            if (direction != m_scrollDirection) {
                m_scrollDirection = direction;
                m_nextScroll = now + edgeDelay;
            } else if (direction && now >= m_nextScroll) {
                firstVisible += direction;
                highlighted = direction < 0 ? firstVisible : firstVisible + visibleRows - 1;
                m_nextScroll = now + scrollInterval;
            }
            if (entry >= 0) {
                if (moved || click) highlighted = EntryAt(cursor);
                if (click) Commit();
            } else if (click) isOpened = false;
        } else if (hovered && click) Open();
        textColour = hovered || focused || isOpened ? textHoverColour : originalTextColour;
    }

    void UIDropdown::AddEntry(std::string entry) { entries.push_back(std::move(entry)); }
} // namespace OpenNFS
