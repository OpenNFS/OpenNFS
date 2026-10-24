#include <NFS4/PC/TextureMapping.h>
#include <NFS2/TextureMapping.h>
#include <NFS3/TextureAnimation.h>
#include <NFS4/PC/TextureAnimation.h>
#include <iostream>
#include <stdexcept>

int main() try {
    LibOpenNFS::TrackTextureAsset texture;
    texture.maxU = .5f; texture.maxV = .25f;
    // Expected corners in FRD vertex order, independently expanded from the
    // original four UV table entries (polygon submission order 1,0,3,2).
    constexpr glm::vec2 expected[4][4] = {
        {{1,0},{0,0},{0,1},{1,1}}, {{1,1},{1,0},{0,0},{0,1}},
        {{0,1},{1,1},{1,0},{0,0}}, {{0,0},{0,1},{1,1},{1,0}}
    };
    constexpr unsigned vertices[]{0,1,2,0,2,3};
    for (unsigned rotation = 0; rotation < 4; ++rotation)
        for (unsigned mirror = 0; mirror < 4; ++mirror) {
            LibOpenNFS::NFS4::Polygon polygon{};
            polygon.texflags = (rotation << 2) | (mirror << 4);
            auto const uvs = LibOpenNFS::NFS4::TextureCoordinates(polygon, texture);
            for (unsigned i = 0; i < 6; ++i) {
                auto uv = expected[rotation][vertices[i]];
                if (mirror & 1) uv.x = 1 - uv.x;
                if (mirror & 2) uv.y = 1 - uv.y;
                if (uvs[i] != uv * glm::vec2(.5f,.25f)) throw std::runtime_error("FRD corner mapping mismatch");
            }
        }
    std::cout << "All 16 NFS4 texture orientations verified\n";
    // Common NFS2 COL alignment values: baseline, half-turn, U mirror and V mirror.
    constexpr unsigned flags[]{0x00,0x04,0x10,0x40,0x02,0x08,0x12};
    constexpr unsigned cornerOrder[][4]{{1,0,3,2},{3,2,1,0},{0,1,2,3},{2,3,0,1},
                                        {0,3,2,1},{2,1,0,3},{1,2,3,0}};
    constexpr glm::vec2 corners[]{{0,0},{1,0},{1,1},{0,1}};
    for (unsigned f = 0; f < std::size(flags); ++f) {
        auto const uv = LibOpenNFS::NFS2::TextureCoordinates(flags[f] << 8, texture);
        for (unsigned i = 0; i < 6; ++i)
            if (uv[i] != corners[cornerOrder[f][vertices[i]]] * glm::vec2(.5f,.25f))
                throw std::runtime_error("NFS2 texture alignment mismatch");
    }
    if (LibOpenNFS::NFS2::TextureCoordinates(0x5600,texture) != LibOpenNFS::NFS2::TextureCoordinates(0x1200,texture))
        throw std::runtime_error("NFS2 mirror/turn priority changed");
    for (unsigned f = 0; f < 256; ++f) {
        auto const uv = LibOpenNFS::NFS2::TextureCoordinates(f << 8, texture);
        if (uv[0] != uv[3] || uv[2] != uv[4]) throw std::runtime_error("NFS2 triangle seam");
        for (unsigned a = 0; a < 4; ++a)
            for (unsigned b = a+1; b < 4; ++b)
                if (uv[a == 3 ? 5 : a] == uv[b == 3 ? 5 : b]) throw std::runtime_error("Collapsed NFS2 UVs");
    }
    LibOpenNFS::NFS3::FrdFile frd;
    frd.textureBlocks.resize(2);
    frd.textureBlocks[0].qfsIndex = 4;
    frd.textureBlocks[1].qfsIndex = 9; // Frames need not be consecutive QFS slots.
    for (auto &block : frd.textureBlocks) {
        float const corners[]{1,0,0,0,0,1,1,1};
        std::copy_n(corners, 8, block.corners);
    }
    std::map<uint32_t,LibOpenNFS::TrackTextureAsset> textures{{4,texture},{9,texture}};
    PolygonData polygon{};
    polygon.flags = 4; polygon.unknown2 = (10 << 3) | 2;
    LibOpenNFS::TrackGeometry geometry;
    LibOpenNFS::NFS3::DecodeTextureAnimations(geometry, {&polygon,1}, frd, textures);
    if (geometry.textureAnimations.size() != 1 || geometry.textureAnimations[0].frames[1].texture != 9 ||
        geometry.textureAnimations[0].frameSeconds != 10.f/64 || geometry.textureAnimations[0].frames[0].uvs.size() != 6)
        throw std::runtime_error("NFS3 animation did not follow the FRD texture table");
    LibOpenNFS::NFS4::Polygon hs{};
    hs.texture = 4; hs.animFlags = (10 << 3) | 2;
    textures[5] = texture;
    LibOpenNFS::TrackGeometry hsGeometry;
    LibOpenNFS::NFS4::DecodeTextureAnimations(hsGeometry, {&hs,1}, textures);
    if (hsGeometry.textureAnimations.size() != 1 || hsGeometry.textureAnimations[0].frames[1].texture != 5)
        throw std::runtime_error("NFS4 animation did not follow consecutive texture slots");
} catch (std::exception const &e) { std::cerr << e.what() << '\n'; return 1; }
