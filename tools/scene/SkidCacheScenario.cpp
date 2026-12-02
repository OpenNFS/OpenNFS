#include "../../src/Race/NFS4/SkidMarks.h"
#include "../../src/Renderer/SkidMarkRenderer.h"
#include "Scenarios.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

namespace OpenNFS::Tools {
    void ValidateSkidCache(std::filesystem::path const &textureArchive, bool groundMarks) {
        using namespace OpenNFS::NFS4::SkidMarks;
        SkidMarkRenderer renderer;
        renderer.LoadOriginalTextures(textureArchive, groundMarks);
        std::vector<BlockMarks> blocks(2);
        struct Random {
            unsigned Next() {
                return 0;
            }
        } random;
        Quad mark{{{-.5f, 0, -.5f}, {.5f, 0, -.5f}}, {{-.5f, 0, .5f}, {.5f, 0, .5f}}, 143, 143, 1};
        auto projection = glm::ortho(-2.f, 2.f, -2.f, 2.f, .1f, 20.f);
        auto capture = [&](float x) {
            glClearColor(.7f, .7f, .7f, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            auto view = glm::lookAt(glm::vec3(x, 5, 0), glm::vec3(x, 0, 0), glm::vec3(0, 0, -1));
            renderer.RenderOriginal(projection, view, blocks);
            std::vector<unsigned char> pixels(1280 * 720 * 3);
            glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Skid cache GL error");
            return pixels;
        };
        auto const blank = capture(0);
        for (unsigned i = 0; i < MarksPerBlock; ++i)
            blocks[0].Add(mark, {}, random);
        auto const initial = capture(0);
        if (initial == blank || capture(0) != initial)
            throw std::runtime_error("Skid cache lost unchanged geometry");
        // Move the whole full ring without changing count or next. Its bounds and
        // GPU contents must refresh, including for a second camera in the same frame.
        mark.start.left.x += 10;
        mark.start.right.x += 10;
        mark.end.left.x += 10;
        mark.end.right.x += 10;
        for (unsigned i = 0; i < MarksPerBlock; ++i)
            blocks[0].Add(mark, {}, random);
        if (capture(0) != blank || capture(-10) != initial)
            throw std::runtime_error("Skid cache failed ring replacement or camera culling");
        blocks.clear();
        if (capture(0) != blank)
            throw std::runtime_error("Skid cache survived clear");
        blocks.resize(2);
        for (unsigned i = 0; i < MarksPerBlock; ++i)
            blocks[1].Add(mark, {}, random);
        if (capture(-10) != initial)
            throw std::runtime_error("Skid cache failed reuse after clear");
        std::cout << "Skid cache: stable pixels, full-ring replacement, two views and clear/reuse passed\n";
    }
} // namespace OpenNFS::Tools
