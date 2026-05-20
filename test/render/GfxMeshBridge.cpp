#include "../../src/Renderer/GfxMesh.h"
#include <cstring>
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif
extern "C" EXPORT int projectGfx(char const *path, char const *text, int x, int y, float scale, float depth,
    float const *matrix, float const *light, unsigned colour, float *vertices, unsigned *colours, unsigned capacity) {
    try {
        auto const font = LibOpenNFS::Shared::GfxFont::Load(path);
        std::array<float, 9> rotation;
        std::array<float, 3> direction;
        std::copy_n(matrix, 9, rotation.begin());
        std::copy_n(light, 3, direction.begin());
        auto const triangles = OpenNFS::ProjectGfxText(font, text, x, y, scale, depth, rotation, direction, colour);
        if (triangles.size() > capacity) return -2;
        for (std::size_t i = 0; i < triangles.size(); ++i) {
            colours[i] = triangles[i].colour;
            for (unsigned j = 0; j < 3; ++j) {
                vertices[i * 9 + j * 3] = triangles[i].vertices[j].x;
                vertices[i * 9 + j * 3 + 1] = triangles[i].vertices[j].y;
                vertices[i * 9 + j * 3 + 2] = triangles[i].vertices[j].depth;
            }
        }
        return static_cast<int>(triangles.size());
    } catch (...) { return -1; }
}
