#include "TrackPreviewCache.h"
#include "../Loaders/TrackLoader.h"
#include "../Renderer/TrackRenderer.h"
#include "../Renderer/SkyRenderer.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <json/json.hpp>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../lib/glfw/deps/stb_image_write.h"

namespace OpenNFS {
    TrackPreviewCache::~TrackPreviewCache() {
        for (auto const &[key, image] : previews) {
            glDeleteTextures(1, &image.scene.textureID);
            glDeleteTextures(1, &image.route.textureID);
        }
    }

    TrackPreview const &TrackPreviewCache::Get(NFSVersion version, std::string const &name, InputManager const &input) {
        auto const key = std::string(magic_enum::enum_name(version)) + "/" + name;
        if (auto it = previews.find(key); it != previews.end())
            return it->second;
        // Bound GPU memory when many games or custom tracks are installed.
        if (previews.size() >= 12) {
            auto it = previews.begin();
            glDeleteTextures(1, &it->second.scene.textureID);
            glDeleteTextures(1, &it->second.route.textureID);
            previews.erase(it);
        }
        auto track = TrackLoader::Load(version, name);
        // Optional camera-authoring sheet: twelve evenly spaced views of the real track.
        if (std::getenv("OPENNFS_MENU_CAMERA_STUDY")) {
            UIResource tile{0, 480, 270};
            std::vector<unsigned char> sheet(1920 * 810 * 4), pixels(480 * 270 * 4);
            for (int i = 0; i < 12; ++i) {
                Capture(*track, key, input, tile, i);
                glBindTexture(GL_TEXTURE_2D, tile.textureID);
                glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                for (int y = 0; y < 270; ++y)
                    std::copy_n(pixels.data() + y * 480 * 4, 480 * 4, sheet.data() + ((i / 4 * 270 + y) * 1920 + i % 4 * 480) * 4);
            }
            glDeleteTextures(1, &tile.textureID);
            auto path = std::filesystem::path("assets/menu-previews") / (key + "-study.png");
            std::error_code error;
            std::filesystem::create_directories(path.parent_path(), error);
            if (!error)
                stbi_write_png(path.string().c_str(), 1920, 810, 4, sheet.data(), 1920 * 4);
        }
        TrackPreview result;
        for (auto const &road : track->Assets().virtualRoad)
            result.routePoints.push_back(road.position);
        Capture(*track, key, input, result.scene);
        MakeRoute(*track, result.route);
        return previews.emplace(key, result).first->second;
    }

    void TrackPreviewCache::Upload(UIResource &image, unsigned char const *pixels) {
        if (!image.textureID)
            glGenTextures(1, &image.textureID);
        glBindTexture(GL_TEXTURE_2D, image.textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    void TrackPreviewCache::Capture(Track const &track, std::string const &key, InputManager const &input, UIResource &image, int study) {
        BaseCamera camera(FREE_LOOK, input);
        size_t roadIndex = 0;
        float height = 1.2f, setback = 1.5f;
        std::ifstream file("../resources/ui/menu/trackCameras.json");
        try {
            if (file) {
                auto const presets = nlohmann::json::parse(file);
                if (presets.contains(key)) {
                    auto const &preset = presets.at(key);
                    roadIndex = preset.value("roadIndex", 0u);
                    if (preset.contains("roadFraction"))
                        roadIndex = size_t(std::clamp(preset["roadFraction"].get<float>(), 0.0f, 0.999f) * track.Assets().virtualRoad.size());
                    height = preset.value("height", height);
                    setback = preset.value("setback", setback);
                }
            }
        } catch (nlohmann::json::exception const &error) {
            LOG(WARNING) << "Invalid track camera preset, using default view: " << error.what();
        }
        glm::vec3 target;
        if (study >= 0) {
            roadIndex = track.Assets().virtualRoad.size() * study / 12;
            height = 2.5f;
        }
        if (!track.Assets().virtualRoad.empty()) {
            auto const &road = track.Assets().virtualRoad[roadIndex % track.Assets().virtualRoad.size()];
            auto forward = glm::length(road.forward) > 0.001f ? glm::normalize(road.forward) : glm::vec3(0, 0, 1);
            camera.position = road.position - forward * setback + glm::vec3(0, height, 0);
            target = road.position + forward * 8.0f + glm::vec3(0, 0.4f, 0);
        } else if (track.Assets().trackBlocks.size() > 1) {
            camera.position = track.Assets().trackBlocks[0].position + glm::vec3(0, 2, 0);
            target = track.Assets().trackBlocks[1].position;
        } else {
            camera.position = {0, 2, -5};
            target = {0, 0, 0};
        }
        camera.viewMatrix = glm::lookAt(camera.position, target, glm::vec3(0, 1, 0));
        camera.projectionMatrix = glm::perspective(glm::radians(58.0f), float(image.width) / image.height, 0.05f, 600.0f);
        camera.UpdateFrustum();

        GLboolean depthMask;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        bool const depthTest = glIsEnabled(GL_DEPTH_TEST), scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        GLint framebuffer, viewport[4];
        GLfloat clear[4];
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
        GLuint fbo, depth;
        glGenFramebuffers(1, &fbo);
        glGenRenderbuffers(1, &depth);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        Upload(image, nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image.textureID, 0);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, image.width, image.height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        CHECK_F(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "Track preview framebuffer incomplete");
        glViewport(0, 0, image.width, image.height);
        glClearColor(0.37f, 0.42f, 0.49f, 1);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        std::vector<std::shared_ptr<Entity>> entities = track.globalEntities;
        for (auto const &block : track.perTrackblockEntities)
            entities.insert(entities.end(), block.begin(), block.end());
        GlobalLight light({}, {-1500, 2300, -1000});
        BaseCamera skyCamera = camera;
        skyCamera.viewMatrix = glm::mat4(glm::mat3(camera.viewMatrix));
        skyCamera.projectionMatrix = glm::perspective(glm::radians(58.0f), float(image.width) / image.height, 0.05f, 6000.0f);
        SkyRenderer sky(track.Assets().sky);
        sky.Render(skyCamera, &light, 0, 0.65f);
        ParamData params;
        params.useClassicGraphics = true;
        TrackRenderer renderer;
        renderer.Render({}, camera, track.textureArrayID, entities, {&light}, params, 0, 0.5f);
        // UI textures have top-down rows, unlike framebuffer pixels.
        std::vector<unsigned char> pixels(image.width * image.height * 4), flipped(pixels.size());
        glReadPixels(0, 0, image.width, image.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        size_t const row = image.width * 4;
        for (int y = 0; y < image.height; ++y)
            std::copy_n(pixels.data() + y * row, row, flipped.data() + (image.height - y - 1) * row);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        Upload(image, flipped.data());
        // Keep real in-engine captures available for inspection and artwork selection.
        auto const output = std::filesystem::path("assets/menu-previews") / (key + ".png");
        std::error_code error;
        std::filesystem::create_directories(output.parent_path(), error);
        if (!error && study < 0 && !stbi_write_png(output.string().c_str(), image.width, image.height, 4, flipped.data(), image.width * 4))
            LOG(WARNING) << "Could not save track preview: " << output.string();
        glDeleteFramebuffers(1, &fbo);
        glDeleteRenderbuffers(1, &depth);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glClearColor(clear[0], clear[1], clear[2], clear[3]);
        glDepthMask(depthMask);
        if (!depthTest) glDisable(GL_DEPTH_TEST);
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }

    void TrackPreviewCache::MakeRoute(Track const &track, UIResource &image) {
        std::vector<glm::vec2> points;
        for (auto const &road : track.Assets().virtualRoad)
            points.emplace_back(road.position.x, road.position.z);
        if (points.empty())
            for (auto const &block : track.Assets().trackBlocks)
                points.emplace_back(block.position.x, block.position.z);
        std::vector<unsigned char> pixels(image.width * image.height * 4, 0);
        if (points.size() > 1) {
            glm::vec2 lo = points[0], hi = lo;
            for (auto p : points) {
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            float const scale = 450.0f / std::max({hi.x - lo.x, hi.y - lo.y, 0.001f});
            for (auto &p : points)
                p = (p - (lo + hi) * 0.5f) * scale + glm::vec2(256);
            for (size_t i = 0; i < points.size(); ++i) {
                auto a = points[i], b = points[(i + 1) % points.size()];
                int const steps = std::max(1, int(glm::length(b - a) * 2));
                for (int step = 0; step <= steps; ++step) {
                    auto p = glm::mix(a, b, float(step) / steps);
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) {
                            int x = int(p.x) + dx, y = int(p.y) + dy;
                            if (x < 0 || y < 0 || x >= image.width || y >= image.height)
                                continue;
                            size_t offset = (y * image.width + x) * 4;
                            pixels[offset] = pixels[offset + 1] = pixels[offset + 2] = 235;
                            pixels[offset + 3] = 230;
                        }
                }
            }
        }
        Upload(image, pixels.data());
    }
} // namespace OpenNFS
