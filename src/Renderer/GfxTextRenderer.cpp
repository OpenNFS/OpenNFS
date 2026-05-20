#include "GfxTextRenderer.h"
#include "../Config.h"
#include <imgui.h>

namespace OpenNFS {
    GfxTextRenderer::GfxTextRenderer() {
        m_shaders.SetVersion(ONFS_GL_VERSION);
        m_program = m_shaders.AddProgramFromExts({"../shaders/GfxTextShader.vert", "../shaders/GfxTextShader.frag"});
        m_shaders.UpdatePrograms();
    }
    GfxTextRenderer::~GfxTextRenderer() {
        glDeleteBuffers(1, &m_buffer);
        glDeleteVertexArrays(1, &m_vao);
    }
    void GfxTextRenderer::DrawCountdown(int tick, NFS3::StartSignal signal, std::uint32_t colour) {
        if (signal == NFS3::StartSignal::None || tick <= 288 || tick >= 544) return;
        if (!m_attempted) {
            m_attempted = true;
            try {
                m_font = LibOpenNFS::Shared::GfxFont::Load(std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/render/pc/test.gfx");
                m_loaded = true;
            } catch (std::exception const &error) { LOG(WARNING) << "Countdown font unavailable: " << error.what(); }
        }
        if (!m_loaded || !m_program || !*m_program) return;
        std::string const text = signal == NFS3::StartSignal::Go ? "GO" : std::to_string(static_cast<unsigned>(signal));
        std::vector<float> advances;
        for (unsigned char code : text) advances.push_back(m_font.glyphs[code].advance);
        auto const display = ImGui::GetIO().DisplaySize;
        if (display.x <= 0 || display.y <= 0) return;
        auto const frame = NFS3::PresentCountdown(tick, signal, 0, 0, static_cast<int>(display.x),
            static_cast<int>(display.y), false, advances);
        // Preview light faces the viewer; original runtime light selection is
        // separate from the recovered flat-material evaluator.
        auto const mesh = ProjectGfxText(m_font, text, frame.x, frame.y, frame.scale, frame.depth,
                                        frame.rotation, {0.f, 0.f, -1.f}, colour);
        struct Vertex { float x, y, depth, red, green, blue, alpha; };
        std::vector<Vertex> vertices;
        vertices.reserve(mesh.size() * 3);
        for (auto const &triangle : mesh)
            for (auto const &point : triangle.vertices)
                vertices.push_back({point.x, point.y, point.depth, float((triangle.colour >> 16) & 255) / 255.f,
                    float((triangle.colour >> 8) & 255) / 255.f, float(triangle.colour & 255) / 255.f,
                    float(triangle.colour >> 24) / 255.f});
        if (vertices.empty()) return;
        GLint program, vao, buffer, depthFunction;
        GLboolean depthMask;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunction);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        bool const depth = glIsEnabled(GL_DEPTH_TEST), cull = glIsEnabled(GL_CULL_FACE), blend = glIsEnabled(GL_BLEND);
        if (!m_vao) { glGenVertexArrays(1, &m_vao); glGenBuffers(1, &m_buffer); }
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_buffer);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void *>(3 * sizeof(float)));
        glUseProgram(*m_program);
        glUniform2f(glGetUniformLocation(*m_program, "displaySize"), display.x, display.y);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        // Draw after all world geometry; glyph depth is independent of the scene.
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_CULL_FACE); // Original screen-space culling was already applied.
        glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
        glDepthFunc(depthFunction);
        glDepthMask(depthMask);
        if (!depth) glDisable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE);
        if (blend) glEnable(GL_BLEND);
        glUseProgram(program);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
    }
}
