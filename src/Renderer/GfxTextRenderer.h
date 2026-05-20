#pragma once
#include "GfxMesh.h"
#include "Shaders/ShaderSet.h"
#include "../Race/NFS3/CountdownPresentation.h"

namespace OpenNFS {
    class GfxTextRenderer {
      public:
        GfxTextRenderer();
        ~GfxTextRenderer();
        GfxTextRenderer(GfxTextRenderer const &) = delete;
        GfxTextRenderer &operator=(GfxTextRenderer const &) = delete;
        void DrawCountdown(int tick, NFS3::StartSignal signal, std::uint32_t colour);
      private:
        ShaderSet m_shaders;
        GLuint *m_program{};
        GLuint m_vao{}, m_buffer{};
        LibOpenNFS::Shared::GfxFont m_font;
        bool m_attempted{}, m_loaded{};
    };
}
