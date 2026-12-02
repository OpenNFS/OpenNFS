#include "../../src/Renderer/GLTexture.h"
#include "../../tools/GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <g3log/logworker.hpp>
#include <iostream>
#include <stdexcept>

// Exercise the real GPU upload and generated mip chain, including sparse IDs,
// rectangular/odd images and genuine transparent edge pixels.
int main() try {
    auto worker = g3::LogWorker::createLogWorker();
    g3::initializeLogging(worker.get());
    auto require = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Texture array regression");
    };
    OpenNFS::Tools::GraphicsContext graphics(32, 32, 4, 3);
    for (unsigned extent : {1u, 32u, 128u}) {
        std::map<uint32_t, OpenNFS::GLTexture> textures;
        auto add = [&](unsigned id, unsigned width, unsigned height, unsigned char alpha) {
            std::vector<uint8_t> pixels(width * height * 4, 255);
            for (size_t i = 0; i < pixels.size(); i += 4) {
                pixels[i] = 63;
                pixels[i + 1] = 127;
                pixels[i + 2] = 191;
                pixels[i + 3] = alpha;
            }
            LibOpenNFS::TrackTextureAsset asset(id, width, height, pixels);
            textures.emplace(id, OpenNFS::GLTexture(asset, pixels));
        };
        add(0, extent, extent, 255);
        add(2, extent == 1 ? 1 : 7, extent == 1 ? 1 : 3, 255);
        add(3, 1, 1, 0);
        auto texture = OpenNFS::GLTexture::MakeTextureArray(textures, false);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        GLint levels = 0;
        glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_IMMUTABLE_LEVELS, &levels);
        unsigned expectedLevels = 1;
        for (unsigned size = extent; size > 1; size /= 2)
            ++expectedLevels;
        require(levels == expectedLevels);
        for (int level = 0; level < levels; ++level) {
            unsigned const size = std::max(1u, extent >> level);
            size_t const layerBytes = size * size * 4;
            std::vector<uint8_t> pixels(layerBytes * 4);
            glGetTexImage(GL_TEXTURE_2D_ARRAY, level, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            for (size_t i = 0; i < layerBytes; i += 4) {
                require(pixels[2 * layerBytes + i] == 63 && pixels[2 * layerBytes + i + 1] == 127);
                require(pixels[2 * layerBytes + i + 2] == 191 && pixels[2 * layerBytes + i + 3] == 255);
                require(pixels[3 * layerBytes + i + 3] == 0);
            }
        }
        require(glGetError() == GL_NO_ERROR);
        glDeleteTextures(1, &texture);
    }

    std::cout << "Opaque edges and authored transparency preserved through every GPU mip level\n";
    return 0;
} catch (std::exception const &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
