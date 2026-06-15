#include <Common/Utils.h>
#include <cmath>
#include <iostream>

int main() {
    try {
        auto require = [](glm::vec3 const actual, glm::vec3 const expected) {
            if (!std::isfinite(actual.x) || !std::isfinite(actual.y) || !std::isfinite(actual.z) ||
                glm::length(actual - expected) > 0.00001f)
                throw std::runtime_error("Unexpected quad normal");
        };
        using LibOpenNFS::Utils::CalculateQuadNormal;
        glm::vec3 const a(0, 0, 0), b(1, 0, 0), c(1, 0, 1), d(0, 0, 1);
        require(CalculateQuadNormal(a, b, c, d), {0, -1, 0});
        require(CalculateQuadNormal(d, c, b, a), {0, 1, 0});
        // A triangle stored as a quad retains its one nonzero face normal.
        require(CalculateQuadNormal(a, a, c, d), {0, -1, 0});
        // Opposing faces cancel; use the first face's direction.
        require(CalculateQuadNormal(a, b, c, b), {0, -1, 0});
        require(CalculateQuadNormal(a, a, a, a), {0, 1, 0});
        require(CalculateQuadNormal(a, b, b * 2.f, b * 3.f), {0, 1, 0});
        require(CalculateQuadNormal(a, b * 0.0001f, c * 0.0001f, d * 0.0001f), {0, -1, 0});
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
