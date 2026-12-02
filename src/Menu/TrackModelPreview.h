#pragma once

#include "../Config.h"
#include "../Renderer/Shaders/ShaderSet.h"
#include "../UI/UIResource.h"
#include "../Util/ImageLoader.h"
#include <NFS3/FCE/FceFile.h>
#include <NFS4/PC/FCE/FceFile.h>
#include <Shared/VIV/VivArchive.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <map>

namespace OpenNFS {
    class TrackModelPreview {
      public:
        TrackModelPreview() {
            m_shaders.SetVersion("330");
            m_program = m_shaders.AddProgramFromExts({"../shaders/TrackPreview.vert", "../shaders/TrackPreview.frag"});
            m_shaders.UpdatePrograms();
        }
        ~TrackModelPreview() {
            glDeleteTextures(1, &m_texture);
            glDeleteTextures(1, &m_image.textureID);
            glDeleteRenderbuffers(1, &m_depth);
            glDeleteFramebuffers(1, &m_framebuffer);
            glDeleteBuffers(1, &m_buffer);
            glDeleteVertexArrays(1, &m_vao);
        }
        TrackModelPreview(TrackModelPreview const &) = delete;
        TrackModelPreview &operator=(TrackModelPreview const &) = delete;

        bool Load(NFSVersion version, std::string const &track) {
            m_vertices.clear();
            m_angle = 0.f;
            glDeleteTextures(1, &m_texture);
            m_texture = 0;
            std::string model, texture, archivePath;
            if (version == NFSVersion::NFS_3 && track.size() == 6 && track.starts_with("trk00") && track.back() >= '0' &&
                track.back() <= '8') {
                model = std::string("go0") + track.back();
                texture = model + "00.tga";
                archivePath = std::string(RESOURCE_PATH) + "NFS_3/fedata/art/track/trkgo.viv";
            } else if (version == NFSVersion::NFS_4) {
                static std::map<std::string, std::string> const names{
                    {"hills", "hill"},    {"germany", "germ"},  {"coastal", "cost"},  {"park", "park"},     {"france", "fran"},
                    {"uk", "uk"},         {"snowy", "snow"},    {"gt1", "gt1"},       {"gt2", "gt2"},       {"gt3", "gt3"},
                    {"hometown", "home"}, {"redrock", "redr"},  {"atlantic", "atla"}, {"rockypas", "roky"}, {"country", "coun"},
                    {"lostcany", "lost"}, {"aquatica", "aqua"}, {"summit", "summ"},   {"empire", "empr"}};
                auto const found = names.find(track);
                if (found == names.end())
                    return false;
                model = found->second;
                texture = "tr.tga";
                archivePath = std::string(RESOURCE_PATH) + "NFS_4/data/feart/track/trkgo.viv";
            } else
                return false;
            LibOpenNFS::Shared::VivArchive archive;
            if (!LibOpenNFS::Shared::VivArchive::Load(archivePath, archive))
                return false;
            auto const directory = std::string("assets/menu-models/") + std::string(magic_enum::enum_name(version));
            if (!LibOpenNFS::Shared::VivArchive::ExtractFile(directory, archive, model + ".fce") ||
                !LibOpenNFS::Shared::VivArchive::ExtractFile(directory, archive, texture))
                return false;
            if (version == NFSVersion::NFS_3) {
                LibOpenNFS::NFS3::FceFile file;
                if (!LibOpenNFS::NFS3::FceFile::Load(directory + "/" + model + ".fce", file))
                    return false;
                ReadMesh(file);
            } else {
                LibOpenNFS::NFS4::FceFile file;
                if (!LibOpenNFS::NFS4::FceFile::Load(directory + "/" + model + ".fce", file))
                    return false;
                ReadMesh(file);
            }
            int width, height;
            m_texture = ImageLoader::LoadImage(directory + "/" + texture, &width, &height, GL_CLAMP_TO_EDGE, GL_LINEAR);
            return UploadMesh();
        }

        // Tracks without a front-end model get a rotating route with real elevation.
        bool LoadRoute(std::vector<glm::vec3> const &points) {
            m_vertices.clear();
            m_angle = 0.f;
            if (points.size() < 2) return false;
            glm::vec3 low = points.front(), high = low;
            for (auto point : points) { low = glm::min(low, point); high = glm::max(high, point); }
            float const halfWidth = glm::length(high - low) * .004f;
            for (size_t i = 0; i < points.size(); ++i) {
                auto const a = points[i], b = points[(i + 1) % points.size()];
                auto side = glm::cross(b - a, glm::vec3(0, 1, 0));
                if (glm::length(side) < .0001f) continue;
                side = glm::normalize(side) * halfWidth;
                for (auto point : {a - side, a + side, b + side, a - side, b + side, b - side})
                    m_vertices.push_back({point, {.5f, .5f}});
            }
            glDeleteTextures(1, &m_texture);
            glGenTextures(1, &m_texture);
            glBindTexture(GL_TEXTURE_2D, m_texture);
            unsigned char const colour[]{120, 200, 255, 255};
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, colour);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            return UploadMesh();
        }

        UIResource Render(float elapsed) {
            if (m_vertices.empty() || !m_texture || !m_program || !*m_program)
                return {};
            m_angle = std::fmod(m_angle + std::clamp(elapsed, 0.f, .1f) * .3f, glm::two_pi<float>());
            GLint framebuffer, readFramebuffer, viewport[4], program, vao, buffer, activeTexture, texture, renderbuffer;
            GLfloat clear[4];
            GLboolean depthMask;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
            glGetIntegerv(GL_VIEWPORT, viewport);
            glGetIntegerv(GL_CURRENT_PROGRAM, &program);
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
            glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
            glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
            glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
            bool const depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND), cull = glIsEnabled(GL_CULL_FACE),
                       scissor = glIsEnabled(GL_SCISSOR_TEST);
            if (!m_framebuffer) {
                glGenTextures(1, &m_image.textureID);
                glBindTexture(GL_TEXTURE_2D, m_image.textureID);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_image.width, m_image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glGenFramebuffers(1, &m_framebuffer);
                glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_image.textureID, 0);
                glGenRenderbuffers(1, &m_depth);
                glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
                glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, m_image.width, m_image.height);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
                CHECK_F(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE, "Incomplete track preview framebuffer");
            }
            glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
            glViewport(0, 0, m_image.width, m_image.height);
            glDisable(GL_SCISSOR_TEST);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glClearColor(0, 0, 0, 0);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            auto projection = glm::ortho(-1.15f, 1.15f, -1.15f, 1.15f, .1f, 10.f);
            projection[1][1] *= -1.f; // UI textures use top-down rows.
            auto const matrix = projection * glm::lookAt(glm::vec3(0, 1.6f, 2.4f), glm::vec3(0), glm::vec3(0, 1, 0)) *
                                glm::rotate(glm::mat4(1), m_angle, glm::vec3(0, 1, 0));
            glUseProgram(*m_program);
            glUniformMatrix4fv(glGetUniformLocation(*m_program, "transform"), 1, GL_FALSE, glm::value_ptr(matrix));
            glUniform1i(glGetUniformLocation(*m_program, "modelTexture"), 0);
            glBindTexture(GL_TEXTURE_2D, m_texture);
            glBindVertexArray(m_vao);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_vertices.size()));
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, readFramebuffer);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            glClearColor(clear[0], clear[1], clear[2], clear[3]);
            glDepthMask(depthMask);
            if (!depth)
                glDisable(GL_DEPTH_TEST);
            if (blend)
                glEnable(GL_BLEND);
            if (cull)
                glEnable(GL_CULL_FACE);
            if (scissor)
                glEnable(GL_SCISSOR_TEST);
            glUseProgram(program);
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, buffer);
            glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
            glBindTexture(GL_TEXTURE_2D, texture);
            glActiveTexture(activeTexture);
            return m_image;
        }
        size_t TriangleCount() const {
            return m_vertices.size() / 3;
        }

      private:
        bool UploadMesh() {
            if (m_vertices.empty())
                return false;
            glm::vec3 low = m_vertices.front().position, high = low;
            for (auto const &vertex : m_vertices) {
                low = glm::min(low, vertex.position);
                high = glm::max(high, vertex.position);
            }
            float const extent = glm::length(high - low);
            if (!std::isfinite(extent) || !(extent > 0.f))
                return false;
            for (auto &vertex : m_vertices)
                vertex.position = (vertex.position - (low + high) * .5f) * (2.f / extent);
            if (!m_vao) {
                glGenVertexArrays(1, &m_vao);
                glGenBuffers(1, &m_buffer);
            }
            glBindVertexArray(m_vao);
            glBindBuffer(GL_ARRAY_BUFFER, m_buffer);
            glBufferData(GL_ARRAY_BUFFER, m_vertices.size() * sizeof(Vertex), m_vertices.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void *>(sizeof(glm::vec3)));
            glEnableVertexAttribArray(1);
            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            return true;
        }

        struct Vertex {
            glm::vec3 position;
            glm::vec2 uv;
        };
        template <class File> void ReadMesh(File const &file) {
            for (size_t part = 0; part < file.carParts.size(); ++part) {
                auto const &mesh = file.carParts[part];
                for (auto const &triangle : mesh.triangles)
                    for (unsigned corner = 0; corner < 3; ++corner) {
                        auto position = mesh.vertices.at(triangle.vertex[corner]) + file.partCoords[part];
                        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
                            throw std::runtime_error("Invalid preview model vertex");
                        m_vertices.push_back({position, {triangle.uvTable[corner], 1.f - triangle.uvTable[corner + 3]}});
                    }
            }
        }
        ShaderSet m_shaders;
        GLuint *m_program{};
        GLuint m_texture{}, m_vao{}, m_buffer{}, m_framebuffer{}, m_depth{};
        UIResource m_image{0, 512, 512};
        std::vector<Vertex> m_vertices;
        float m_angle{};
    };
} // namespace OpenNFS
