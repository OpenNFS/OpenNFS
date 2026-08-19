#include "../../src/UI/UIDropdown.h"
#include <stdexcept>
#include <iostream>

using namespace OpenNFS;
int main() {
    auto require = [](bool ok) { if (!ok) throw std::runtime_error("Dropdown check failed"); };
    UIResource image{0, 100, 20};
    UIDropdown menu(image, image, "Choose", {1,1,1,1}, {1,1,0,1}, 1, 10, {20,80}, {5,5},
                    {"Zero", "One", "Two", "Three", "Four", "Five"});
    int calls = 0;
    menu.SetOnClick([&] { ++calls; });
    menu.maxVisibleRows = 3;
    menu.SetOptions(menu.entries, 1);
    menu.ConfigurePopup(220, 120);
    menu.Update({25,85}, true);
    require(menu.isOpened && menu.selectedEntry == 1 && calls == 0);
    menu.Update({0,0}, true); // outside click cancels without selecting
    require(!menu.isOpened && menu.selectedEntry == 1 && calls == 0);
    menu.Open();
    menu.MoveHighlight(4);
    require(menu.selectedEntry == 1 && menu.highlighted == 5 && menu.firstVisible == 3);
    menu.Commit();
    require(menu.selectedEntry == 5 && !menu.isOpened && calls == 1);
    menu.Open(); menu.Commit();
    require(calls == 1); // unchanged selection is not a new action
    menu.Open();
    auto point = menu.EntryLocation(4) + glm::vec2(5,5);
    menu.Update(point, false);
    menu.MoveHighlight(-1);
    menu.Update(point, false); // stationary mouse must not undo keyboard navigation
    require(menu.highlighted == 3);
    menu.Update(point, true);
    require(menu.selectedEntry == 4 && calls == 2);
    menu.location = {200,0};
    menu.ConfigurePopup(220,120); menu.Open();
    require(menu.popupLocation.x + menu.entryWidth <= 220 && menu.popupLocation.y >= 0);
    require(menu.EntryAt({219,119}) == -1);
    menu.SetOptions({}, -1); menu.Open();
    require(!menu.isOpened && menu.selectedEntry == -1);
    menu.SetOptions({"Only"}, 0); menu.enabled = false; menu.Open();
    require(!menu.isOpened);
    menu.enabled = true;
    menu.location = {20, 80};
    menu.SetOptions({"0", "1", "2", "3", "4", "5"}, 0);
    menu.ConfigurePopup(220, 120);
    menu.Open();
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    auto const start = Clock::time_point{};
    auto const bottom = menu.popupLocation + glm::vec2(20, -2);
    menu.UpdateAt(bottom, false, start);
    menu.UpdateAt(bottom, false, start + 349ms);
    require(menu.firstVisible == 0);
    menu.UpdateAt(bottom, false, start + 350ms);
    require(menu.firstVisible == 1 && menu.selectedEntry == 0);
    menu.UpdateAt(bottom, false, start + 470ms);
    require(menu.firstVisible == 2 && menu.selectedEntry == 0);
    auto const top = menu.popupLocation + glm::vec2(20, menu.visibleRows * menu.entryHeight + 2);
    menu.UpdateAt(top, false, start + 500ms);
    menu.UpdateAt(top, false, start + 850ms);
    require(menu.firstVisible == 1);
    menu.UpdateAt({0, 0}, false, start + 900ms);
    menu.UpdateAt({0, 0}, false, start + 2s);
    require(menu.firstVisible == 1 && menu.selectedEntry == 0);
    std::cout << "Dropdown selection, cancellation, scrolling and bounds checks passed\n";
}
