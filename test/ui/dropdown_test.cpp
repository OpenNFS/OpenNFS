#include "../../src/UI/UIDropdown.h"
#include <cassert>
#include <iostream>

using namespace OpenNFS;
int main() {
    UIResource image{0, 100, 20};
    UIDropdown menu(image, image, "Choose", {1,1,1,1}, {1,1,0,1}, 1, 10, {20,80}, {5,5},
                    {"Zero", "One", "Two", "Three", "Four", "Five"});
    int calls = 0;
    menu.SetOnClick([&] { ++calls; });
    menu.maxVisibleRows = 3;
    menu.SetOptions(menu.entries, 1);
    menu.ConfigurePopup(220, 120);
    menu.Update({25,85}, true);
    assert(menu.isOpened && menu.selectedEntry == 1 && calls == 0);
    menu.Update({0,0}, true); // outside click cancels without selecting
    assert(!menu.isOpened && menu.selectedEntry == 1 && calls == 0);
    menu.Open();
    menu.MoveHighlight(4);
    assert(menu.selectedEntry == 1 && menu.highlighted == 5 && menu.firstVisible == 3);
    menu.Commit();
    assert(menu.selectedEntry == 5 && !menu.isOpened && calls == 1);
    menu.Open(); menu.Commit();
    assert(calls == 1); // unchanged selection is not a new action
    menu.Open();
    auto point = menu.EntryLocation(4) + glm::vec2(5,5);
    menu.Update(point, false);
    menu.MoveHighlight(-1);
    menu.Update(point, false); // stationary mouse must not undo keyboard navigation
    assert(menu.highlighted == 3);
    menu.Update(point, true);
    assert(menu.selectedEntry == 4 && calls == 2);
    menu.location = {200,0};
    menu.ConfigurePopup(220,120); menu.Open();
    assert(menu.popupLocation.x + menu.entryWidth <= 220 && menu.popupLocation.y >= 0);
    assert(menu.EntryAt({219,119}) == -1);
    menu.SetOptions({}, -1); menu.Open();
    assert(!menu.isOpened && menu.selectedEntry == -1);
    menu.SetOptions({"Only"}, 0); menu.enabled = false; menu.Open();
    assert(!menu.isOpened);
    std::cout << "Dropdown selection, cancellation, scrolling and bounds checks passed\n";
}
