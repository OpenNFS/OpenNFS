#include "../../src/UI/UISlider.h"
#include <iostream>
#include <stdexcept>

using namespace OpenNFS;
int main() {
    auto require = [](bool condition) { if (!condition) throw std::runtime_error("Slider interaction failed"); };
    UISlider slider(2, 10, {50, 80}, "volume");
    slider.size = {200, 30};
    int changes = 0;
    slider.SetOnClick([&] { ++changes; });
    slider.Update({250, 100}, false);
    require(slider.value == 0 && changes == 0);
    slider.Update({250, 100}, true);
    require(slider.value == 0.5f && changes == 1 && slider.dragging);
    // Captured drags continue outside the control, clamped to the endpoints.
    slider.Update({600, 0}, false);
    require(slider.value == 1 && changes == 2);
    slider.Update({0, 0}, false);
    require(slider.value == 0 && changes == 3);
    slider.dragging = false; // UIManager releases capture on mouse-up.
    slider.Update({250, 100}, false);
    require(slider.value == 0 && changes == 3);
    slider.SetValue(0.35f); // Restoring settings must not fire a callback.
    require(slider.value == 0.35f && changes == 3);
    slider.enabled = false;
    slider.Update({250, 100}, true);
    require(slider.value == 0.35f && !slider.dragging && changes == 3);
    std::cout << "Scaled slider, capture, endpoints, release and disabled input passed\n";
}
