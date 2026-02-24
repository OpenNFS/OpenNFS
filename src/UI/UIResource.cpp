#include "UIResource.h"
#include "../Util/ImageLoader.h"

#include <fstream>
#include <g3log/g3log.hpp>
#include <json/json.hpp>
#include <Shared/FSH/FshArchive.h>

namespace OpenNFS {
    std::map<std::string, UIResource> UIResource::LoadResources(std::string const &resourceFile) {
        std::ifstream file(resourceFile);
        CHECK_F(file.is_open(), "Couldn't open menu resource file %s", resourceFile.c_str());
        nlohmann::json document;
        file >> document;
        std::map<std::string, UIResource> resources;
        std::map<std::string, LibOpenNFS::Shared::FshArchive> archives;
        for (auto const &entry : document.at("resources")) {
            std::string const name = entry.at("name");
            if (resources.contains(name)) {
                LOG(WARNING) << "Duplicate UI resource: " << name;
                continue;
            }
            UIResource resource{};
            if (entry.contains("archive")) {
                std::string const path = entry.at("archive");
                auto [it, inserted] = archives.try_emplace(path);
                if (inserted && !it->second.Load(path)) {
                    LOG(WARNING) << "Cannot load menu archive: " << path << ": " << it->second.LastError();
                }
                auto const *texture = it->second.GetTexture(entry.at("texture").get<std::string>());
                if (!texture) {
                    LOG(WARNING) << "Missing menu texture: " << name;
                    continue;
                }
                auto pixels = texture->ToRGBA();
                resource.width = texture->Width();
                resource.height = texture->Height();
                glGenTextures(1, &resource.textureID);
                glBindTexture(GL_TEXTURE_2D, resource.textureID);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, resource.width, resource.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                glBindTexture(GL_TEXTURE_2D, 0);
            } else {
                resource.textureID = ImageLoader::LoadImage(entry.at("path"), &resource.width, &resource.height,
                                                          GL_CLAMP_TO_EDGE, GL_LINEAR);
            }
            resources.emplace(name, resource);
        }
        return resources;
    }
} // namespace OpenNFS
