#pragma once
#include "Shaders/BaseShader.h"
#include "SunGeometry.h"
#include <Shared/HRZ/TrackSky.h>
#include <glm/gtc/type_ptr.hpp>

namespace OpenNFS {
    class SunRenderer final : private BaseShader {
      public:
        explicit SunRenderer(LibOpenNFS::Shared::TrackSky const &sky)
            : BaseShader("../shaders/TrackSun.vert","../shaders/TrackSun.frag"), m_settings(sky.sunSettings) {
            getAllUniformLocations();
            glGenVertexArrays(1,&m_vao);
            GLint previous; glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
            glGenTextures(1,&m_texture); glBindTexture(GL_TEXTURE_2D,m_texture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,sky.sun.width,sky.sun.height,0,GL_RGBA,GL_UNSIGNED_BYTE,sky.sun.rgba.data());
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D,previous);
        }
        SunRenderer(SunRenderer const &)=delete;
        SunRenderer &operator=(SunRenderer const &)=delete;
        ~SunRenderer() override { glDeleteTextures(1,&m_texture); glDeleteVertexArrays(1,&m_vao); }
        bool InFront() const { return m_settings.inFront; }

        void Render(glm::mat4 const &projection,glm::mat4 const &view) {
            constexpr double TurnRadians=6.283184714;
            constexpr float Distance=3000;
            auto cosine=[&](float turns) { return float(std::cos(double(float(double(turns)*TurnRadians)))*Distance); };
            auto sine=[&](float turns) { return float(std::sin(double(float(double(turns)*TurnRadians)))*Distance); };
            glm::vec3 const direction{cosine(m_settings.theta),cosine(m_settings.rho),sine(m_settings.theta)};
            glm::vec3 const reference{direction.x,cosine(m_settings.rho-.25f),direction.z};
            auto camera=[&](glm::vec3 original) {
                glm::vec3 p=glm::mat3(view)*glm::vec3(-original.x,original.y,original.z);
                p.z=-p.z;
                return p;
            };
            auto const quad=MakeSunQuad(camera(direction),camera(reference),m_settings.radius,m_settings.rotates);
            if (!quad) return;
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
            glBlendFunc(GL_SRC_ALPHA,m_settings.additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            use(); loadMat4(m_projection,glm::value_ptr(projection)); loadSampler2D(m_sampler,0);
            for (unsigned i=0;i<4;++i) loadVec3(m_corners[i],(*quad)[i]);
            glBindTexture(GL_TEXTURE_2D,m_texture); glBindVertexArray(m_vao); glDrawArrays(GL_TRIANGLES,0,6);
            glBindVertexArray(vao); glUseProgram(program); glBindTexture(GL_TEXTURE_2D,texture); glActiveTexture(active);
            glDepthFunc(depth); glDepthMask(mask); if (!depthTest) glDisable(GL_DEPTH_TEST);
            glBlendFuncSeparate(srcRGB,dstRGB,srcAlpha,dstAlpha); glBlendEquationSeparate(eqRGB,eqAlpha);
            if (!blend) glDisable(GL_BLEND); if (cull) glEnable(GL_CULL_FACE);
        }
      private:
        void bindAttributes() override {}
        void customCleanup() override {}
        void getAllUniformLocations() override {
            m_projection=getUniformLocation("projection"); m_sampler=getUniformLocation("sunTexture");
            for (unsigned i=0;i<4;++i) m_corners[i]=getUniformLocation("corners["+std::to_string(i)+"]");
        }
        LibOpenNFS::Shared::TrackSun m_settings;
        GLuint m_vao{},m_texture{};
        GLint m_projection{},m_sampler{};
        std::array<GLint,4> m_corners{};
    };
}
