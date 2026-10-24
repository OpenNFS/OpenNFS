#include "GLTexture.h"

#include "../Util/Utils.h"
#include <utility>
#include <algorithm>

namespace OpenNFS {
    GLTexture::GLTexture(LibOpenNFS::TrackTextureAsset texture, std::vector<uint8_t> const &data)
        : texture_asset(std::move(texture)), data(data) {
    }

    GLubyte *GLTexture::GetData() {
        return data.data();
    }

    GLTexture GLTexture::LoadTexture(NFSVersion const tag, LibOpenNFS::TrackTextureAsset const &source) {
        // If texture asset already has pixel data (from direct FSH loading), use it directly
        if (source.HasPixelData()) {
            return GLTexture(source, source.data);
        }

        auto trackTextureAsset = source; // Fallback dimensions belong to this upload.
        // Legacy path: load from bitmap files
        GLsizei width;
        GLsizei height;
        std::vector<uint8_t> data;

        switch (tag) {
        case NFSVersion::NFS_3: {
            if (!ImageLoader::LoadBmpWithAlpha(trackTextureAsset.fileReference.c_str(), trackTextureAsset.alphaFileReference.c_str(), data,
                                               &width, &height)) {
                LOG(WARNING) << "Texture " << trackTextureAsset.fileReference << " or " << trackTextureAsset.alphaFileReference
                             << " did not load succesfully!";
                // If the texture is missing, load a "MISSING" texture of identical size.
                CHECK_F(ImageLoader::LoadBmpWithAlpha("../resources/misc/missing.bmp", "../resources/misc/missing-a.bmp", data, &width,
                                                      &height),
                        "Even the 'missing' texture is missing!");
                // Override texture with missing texture attributes
                trackTextureAsset.width = width;
                trackTextureAsset.height = height;
            }

            return GLTexture(trackTextureAsset, data);
        }
        case NFSVersion::NFS_2:
        case NFSVersion::NFS_2_SE:
        case NFSVersion::NFS_2_PS1:
        case NFSVersion::NFS_3_PS1: {
            uint8_t const alphaColour = (tag == NFSVersion::NFS_2_SE) ? 248u : 0;
            CHECK_F(ImageLoader::LoadBmpCustomAlpha(trackTextureAsset.fileReference.c_str(), data, &width, &height, alphaColour),
                    "Texture %s did not load successfully!", trackTextureAsset.fileReference.c_str());
            // Write texture asset metadata as NFS2 doesn't populate them directly
            trackTextureAsset.width = width;
            trackTextureAsset.height = height;

            return GLTexture(trackTextureAsset, data);
        }
        case NFSVersion::NFS_4:
            if (!ImageLoader::LoadBmpCustomAlpha(trackTextureAsset.fileReference.c_str(), data, &width, &height, 0)) {
                LOG(WARNING) << "Texture " << trackTextureAsset.fileReference << " or " << trackTextureAsset.alphaFileReference
                             << " did not load succesfully!";
                // If the texture is missing, load a "MISSING" texture of identical size.
                CHECK_F(ImageLoader::LoadBmpWithAlpha("../resources/misc/missing.bmp", "../resources/misc/missing-a.bmp", data, &width,
                                                      &height),
                        "Even the 'missing' texture is missing!");
            }
            // NFS4 doesn't populate width and height from geometry files
            trackTextureAsset.width = width;
            trackTextureAsset.height = height;
            return GLTexture(trackTextureAsset, data);
        default:
            CHECK_F(false, "Trying to load texture from unknown NFS version");
        }
        unreachable();
    }

    GLuint GLTexture::MakeTextureArray(std::map<uint32_t, GLTexture> &textures, bool const repeatable) {
        CHECK_F(!textures.empty(), "Cannot create an empty texture array");
        CHECK_F(textures.rbegin()->first < MAX_TEXTURE_ARRAY_SIZE, "Configured maximum texture array size of %d has been exceeded",
                MAX_TEXTURE_ARRAY_SIZE);

        size_t max_width = 0, max_height = 0;
        GLuint texture_name;

        glGenTextures(1, &texture_name);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture_name);

        // Match the layer dimensions used to normalize the imported texture UVs.
        for (auto &[id, glTexture] : textures) {
            if (glTexture.texture_asset.width > max_width)
                max_width = glTexture.texture_asset.width;
            if (glTexture.texture_asset.height > max_height)
                max_height = glTexture.texture_asset.height;
        }

        GLsizei mipLevels = 1;
        for (size_t extent = std::max(max_width, max_height); extent > 1; extent /= 2)
            ++mipLevels;
        std::vector<GLubyte> padded(max_width * max_height * 4);

        LOG(INFO) << "Creating texture array with " << (int)textures.size() << " textures, max texture width " << max_width
                  << ", max texture height " << max_height;
        // Asset IDs can be sparse; they remain the layer indices used by the geometry.
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, mipLevels, GL_RGBA8, static_cast<GLsizei>(max_width), static_cast<GLsizei>(max_height),
                       static_cast<GLsizei>(textures.rbegin()->first + 1));

        for (auto &[id, glTexture] : textures) {
            CHECK_F(glTexture.texture_asset.width <= max_width, "Texture %u exceeds maximum specified texture width (%zu) for Array",
                    glTexture.texture_asset.id, max_width);
            CHECK_F(glTexture.texture_asset.height <= max_height, "Texture %u exceeds maximum specified texture height (%zu) for Array",
                    glTexture.texture_asset.id, max_height);

            size_t const width = glTexture.texture_asset.width, height = glTexture.texture_asset.height;
            CHECK_F(width > 0 && height > 0 && glTexture.data.size() >= width * height * 4, "Invalid texture pixel data");
            // Extend RGBA edge texels across the unused part of each layer BEFORE
            // generating mips. Transparent padding otherwise leaks into the image
            // through trilinear/anisotropic filtering and opens holes at alpha test.
            // Copy alpha too: transparency authored inside the image stays intact.
            for (size_t y = 0; y < max_height; ++y) {
                for (size_t x = 0; x < max_width; ++x) {
                    size_t const source = (std::min(y, height - 1) * width + std::min(x, width - 1)) * 4;
                    std::copy_n(glTexture.data.data() + source, 4, padded.data() + (y * max_width + x) * 4);
                }
            }
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, id, static_cast<GLsizei>(max_width), static_cast<GLsizei>(max_height), 1,
                            GL_RGBA, GL_UNSIGNED_BYTE, padded.data());

            glTexture.texture_asset.layer = id;
            glTexture.texture_asset.id = texture_name;
        }

        if (repeatable) {
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        } else {
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }

        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
        // Magnification has no mipmap level selection; mipmap filters are
        // invalid here and leave the driver's default linear filter active.
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);

        // Unbind texture
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        return texture_name;
    }
} // namespace OpenNFS
