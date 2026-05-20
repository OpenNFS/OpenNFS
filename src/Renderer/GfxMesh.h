#pragma once

#include <Shared/GF/GfxFont.h>
#include <algorithm>
#include <string_view>

namespace OpenNFS {
    struct GfxVertex { float x{}, y{}, depth{}; };
    struct GfxTriangle {
        std::array<GfxVertex, 3> vertices;
        std::uint32_t colour{}; // ARGB.
    };

    // Geometric-font projection and flat directional material from NFS3
    // 00475b50 (material 3). Geometry is screen-space, not perspective-projected.
    inline std::vector<GfxTriangle> ProjectGfxText(LibOpenNFS::Shared::GfxFont const &font,
        std::string_view text, int x, int y, float scale, float extrusion,
        std::array<float, 9> const &matrix, std::array<float, 3> const &light, std::uint32_t colour) {
        using Vector = LibOpenNFS::Shared::GfxGlyph::Vector;
        auto transform = [&](Vector const &v) -> Vector {
            return {(v[0] * matrix[0] + v[1] * matrix[3]) + v[2] * matrix[6],
                    (v[0] * matrix[1] + v[1] * matrix[4]) + v[2] * matrix[7],
                    (v[0] * matrix[2] + v[1] * matrix[5]) + v[2] * matrix[8]};
        };
        std::vector<GfxTriangle> result;
        if (scale == 0.f || extrusion == 0.f) return result;
        y = static_cast<int>(float(y) + font.top * scale);
        for (unsigned char code : text) {
            if (code < font.firstCharacter || code >= unsigned(font.firstCharacter) + font.characterCount) {
                x = static_cast<int>(float(x) + 20.f * scale);
                continue;
            }
            auto const &glyph = font.glyphs[code];
            std::vector<GfxVertex> vertices;
            vertices.reserve(glyph.vertices.size());
            for (std::size_t i = 0; i < glyph.vertices.size(); ++i) {
                auto point = glyph.vertices[i];
                if (i >= glyph.frontVertexCount) point[2] = extrusion;
                point = transform(point);
                constexpr float kMinimumDepth = 1.f / 65535.f;
                float const reciprocalDepth = std::clamp(1.f - (point[2] * (1.f / extrusion) + 2.f) * .1f,
                                                         kMinimumDepth, 1.f);
                vertices.push_back({float(x) + point[0] * scale, float(y) - point[1] * scale, 1.f - reciprocalDepth});
            }
            for (std::size_t face = 0; face < glyph.triangles.size(); ++face) {
                auto const &indices = glyph.triangles[face];
                GfxTriangle triangle{{vertices[indices[0]], vertices[indices[1]], vertices[indices[2]]}, colour};
                auto const &[a, b, c] = triangle.vertices;
                if (!((a.y - b.y) * (c.x - b.x) < (a.x - b.x) * (c.y - b.y))) continue;
                auto const normal = transform(glyph.faceNormals[face]);
                float const intensity = std::max(0.f, (normal[0] * light[0] + normal[1] * light[1]) + normal[2] * light[2]);
                triangle.colour = colour & 0xff000000u;
                for (unsigned shift : {0u, 8u, 16u})
                    triangle.colour |= (static_cast<unsigned>(float((colour >> shift) & 255u) * intensity) & 255u) << shift;
                result.push_back(triangle);
            }
            x = static_cast<int>(float(x) + glyph.advance * scale);
        }
        return result;
    }
}
