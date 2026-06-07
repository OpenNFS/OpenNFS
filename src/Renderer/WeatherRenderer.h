#pragma once

#include "NFS3/WeatherSystem.h"
#include "Shaders/ShaderSet.h"
#include <filesystem>

namespace OpenNFS {
    class WeatherRenderer {
      public:
        WeatherRenderer();
        ~WeatherRenderer();
        WeatherRenderer(WeatherRenderer const &) = delete;
        WeatherRenderer &operator=(WeatherRenderer const &) = delete;
        void Load(std::filesystem::path const &archive, NFS3::Precipitation type);
        void Render(NFS3::WeatherFrame const &frame, std::vector<NFS3::WeatherDropQuad> const &drops,
                    float width, float height);
      private:
        struct Vertex { float x, y, u, v, brightness; };
        void Draw(std::vector<Vertex> const &vertices, GLuint texture);
        ShaderSet m_shaders;
        GLuint *m_program{};
        GLuint m_vao{}, m_buffer{}, m_particleTexture{}, m_dropTexture{};
        NFS3::Precipitation m_type{};
    };
}
