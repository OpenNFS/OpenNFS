#pragma once
#include "Shaders/BaseShader.h"
#include "CloudDome.h"
#include "../Camera/BaseCamera.h"
#include <Shared/HRZ/TrackSky.h>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <bit>

namespace OpenNFS {
    class CloudRenderer final : private BaseShader {
      public:
        CloudRenderer(CloudRenderer const &)=delete;
        CloudRenderer &operator=(CloudRenderer const &)=delete;
        explicit CloudRenderer(LibOpenNFS::Shared::TrackSky const &sky)
            : BaseShader("../shaders/TrackCloud.vert", "../shaders/TrackCloud.frag"), m_settings(sky.cloudSettings) {
            getAllUniformLocations();
            NFS4::MusicRandom random;
            auto const dome=Clouds::CloudDome::Generate(m_settings,random,m_settings.format,
                m_settings.format==Clouds::Game::NFS3);
            std::vector<Vertex> vertices;
            for (int z=0; z<12; ++z) for (int x=0; x<12; ++x) {
                int const a=x*13+z, b=(x+1)*13+z, c=b+1, d=a+1;
                for (int i : {a,b,c,a,c,d}) vertices.push_back({dome.positions[i],dome.textureCoordinates[i],
                    {static_cast<float>(dome.colours[i]&255)/255.f,static_cast<float>(dome.colours[i]>>24)/255.f}});
            }
            GLint vao,buffer,texture;
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buffer);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
            glGenVertexArrays(1,&m_vao); glBindVertexArray(m_vao);
            glGenBuffers(1,&m_buffer); glBindBuffer(GL_ARRAY_BUFFER,m_buffer);
            glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STATIC_DRAW);
            glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void *>(offsetof(Vertex,position)));
            glEnableVertexAttribArray(1); glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void *>(offsetof(Vertex,uv)));
            glEnableVertexAttribArray(2); glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void *>(offsetof(Vertex,shade)));
            glGenTextures(1,&m_texture); glBindTexture(GL_TEXTURE_2D,m_texture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,sky.clouds.width,sky.clouds.height,0,GL_RGBA,GL_UNSIGNED_BYTE,sky.clouds.rgba.data());
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
            glBindTexture(GL_TEXTURE_2D,texture); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,buffer);
            constexpr double OriginalTurnRadians=6.283184714;
            float const angle=static_cast<float>(double(m_settings.windDirection)/360.0);
            float const speed=static_cast<float>(double(m_settings.windSpeed)*.00003);
            m_windStep={float(std::cos(double(angle)*OriginalTurnRadians)*speed),float(std::sin(double(angle)*OriginalTurnRadians)*speed)};
        }
        ~CloudRenderer() override {
            glDeleteTextures(1,&m_texture); glDeleteBuffers(1,&m_buffer); glDeleteVertexArrays(1,&m_vao);
        }
        void Render(BaseCamera const &camera, float elapsed) {
            Render(camera.projectionMatrix*glm::mat4(glm::mat3(camera.viewMatrix)),camera.position,elapsed);
        }
        void Render(glm::mat4 const &projectionRotation, glm::vec3 const &cameraPosition, float elapsed, FogParameters const &fog = {}) {
            auto const tick=static_cast<std::uint64_t>(std::max(0.,double(elapsed)*64.));
            if (tick<m_tick) { m_tick=0; m_wind={}; }
            while (m_tick<tick) {
                m_wind+=m_windStep;
                // Original signed float-bit comparison also leaves negative offsets alone.
                for (int i=0;i<2;++i) if (std::bit_cast<std::int32_t>(m_wind[i])>0x3f800000) m_wind[i]=0;
                ++m_tick;
            }
            GLint vao,program,active,texture,depth,srcRGB,dstRGB,srcAlpha,dstAlpha,eqRGB,eqAlpha;
            GLboolean mask;
            bool const blend=glIsEnabled(GL_BLEND), cull=glIsEnabled(GL_CULL_FACE), depthTest=glIsEnabled(GL_DEPTH_TEST);
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao); glGetIntegerv(GL_CURRENT_PROGRAM,&program);
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active); glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture); glGetIntegerv(GL_DEPTH_FUNC,&depth); glGetBooleanv(GL_DEPTH_WRITEMASK,&mask);
            glGetIntegerv(GL_BLEND_SRC_RGB,&srcRGB); glGetIntegerv(GL_BLEND_DST_RGB,&dstRGB);
            glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA,&dstAlpha);
            glGetIntegerv(GL_BLEND_EQUATION_RGB,&eqRGB); glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&eqAlpha);
            glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_SRC_ALPHA,m_settings.type==1 ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            use();
            loadFog(m_settings.fog && fog.clouds ? fog : FogParameters{});
            loadMat4(m_matrix,glm::value_ptr(projectionRotation)); loadFloat(m_height,cameraPosition.y);
            float const reciprocal=m_settings.visualHeight==0 ? 0 : 1.f/m_settings.visualHeight;
            loadVec2(m_uv,glm::vec2(-cameraPosition.x,cameraPosition.z)*reciprocal+m_wind);
            loadSampler2D(m_sampler,0); glBindTexture(GL_TEXTURE_2D,m_texture); glBindVertexArray(m_vao);
            glDrawArrays(GL_TRIANGLES,0,12*12*6);
            glBindVertexArray(vao); glUseProgram(program); glBindTexture(GL_TEXTURE_2D,texture); glActiveTexture(active);
            glDepthFunc(depth); glDepthMask(mask); if (!depthTest) glDisable(GL_DEPTH_TEST);
            glBlendFuncSeparate(srcRGB,dstRGB,srcAlpha,dstAlpha); glBlendEquationSeparate(eqRGB,eqAlpha);
            if (!blend) glDisable(GL_BLEND); if (cull) glEnable(GL_CULL_FACE);
        }
      private:
        struct Vertex { glm::vec3 position; glm::vec2 uv; glm::vec2 shade; };
        void bindAttributes() override {}
        void getAllUniformLocations() override {
            m_matrix=getUniformLocation("projectionRotation"); m_height=getUniformLocation("cameraHeight");
            m_uv=getUniformLocation("uvOffset"); m_sampler=getUniformLocation("cloudTexture");
        }
        void customCleanup() override {}
        LibOpenNFS::Shared::TrackClouds m_settings;
        GLuint m_vao{},m_buffer{},m_texture{};
        GLint m_matrix{},m_height{},m_uv{},m_sampler{};
        glm::vec2 m_wind{},m_windStep{};
        std::uint64_t m_tick{};
    };
}
