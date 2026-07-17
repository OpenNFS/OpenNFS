#include "TrackSkyRenderer.h"
#include "NFS4/HorizonProjection.h"
#include <Shared/HRZ/TrackSky.h>
#include <glm/gtc/type_ptr.hpp>

namespace OpenNFS {
    TrackSkyRenderer::TrackSkyRenderer(LibOpenNFS::Shared::TrackSky const &sky)
        : BaseShader("../shaders/TrackSky.vert","../shaders/TrackSky.frag"), m_settings(sky.horizon) {
        getAllUniformLocations();
        if (sky.cloudSettings.type && !sky.clouds.rgba.empty()) m_clouds=std::make_unique<CloudRenderer>(sky);
        if (sky.sunSettings.enabled && !sky.sun.rgba.empty()) m_sun=std::make_unique<SunRenderer>(sky);
        glGenVertexArrays(1,&m_vertexArray);
        if (!sky.panorama.rgba.empty()) {
            glGenTextures(1,&m_texture);
            GLint previous;
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
            glBindTexture(GL_TEXTURE_2D,m_texture);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,sky.panorama.width,sky.panorama.height,0,GL_RGBA,GL_UNSIGNED_BYTE,sky.panorama.rgba.data());
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D,previous);
        }
    }

    TrackSkyRenderer::~TrackSkyRenderer() {
        glDeleteTextures(1,&m_texture);
        glDeleteVertexArrays(1,&m_vertexArray);
    }

    void TrackSkyRenderer::getAllUniformLocations() {
        m_inverseProjection=getUniformLocation("inverseProjection");
        m_cameraRotation=getUniformLocation("cameraRotation");
        m_shape=getUniformLocation("horizonShape");
        m_gradient=getUniformLocation("gradientShape");
        m_imageLimits=getUniformLocation("imageLimits");
        m_flags=getUniformLocation("skyFlags");
        m_skyTop=getUniformLocation("skyTop");
        m_skyBottom=getUniformLocation("skyBottom");
        m_oppositeSky=getUniformLocation("oppositeSkyBottom");
        m_earthTop=getUniformLocation("earthTop");
        m_earthBottom=getUniformLocation("earthBottom");
        m_panorama=getUniformLocation("panorama");
        m_stripForward=getUniformLocation("stripForward");
        m_stripShape=getUniformLocation("stripShape");
        m_panoramaOnly=getUniformLocation("panoramaOnly");
        m_cameraForward=getUniformLocation("cameraForward");
    }

    void TrackSkyRenderer::Render(BaseCamera const &camera, float elapsed, FogParameters const &fog) {
        Render(camera.projectionMatrix,camera.viewMatrix,camera.position,elapsed,fog);
    }

    void TrackSkyRenderer::Render(glm::mat4 const &projection, glm::mat4 const &view, glm::vec3 const &position, float elapsed, FogParameters const &fog) {
        RenderHorizon(projection,view,position,false,fog);
        if (m_sun && !m_sun->InFront()) m_sun->Render(projection,view);
        if (m_clouds) m_clouds->Render(projection*glm::mat4(glm::mat3(view)),position,elapsed,fog);
        if (m_sun && m_sun->InFront()) m_sun->Render(projection,view);
        // Original 004cd4a0 submits the panorama after clouds and sun.
        if ((m_clouds || m_sun) && m_texture) RenderHorizon(projection,view,position,true,fog);
    }

    void TrackSkyRenderer::RenderHorizon(glm::mat4 const &projection, glm::mat4 const &view, glm::vec3 const &position, bool panoramaOnly, FogParameters const &fog) {
        GLint depthFunction, activeTexture, texture, vertexArray, program;
        GLint srcRGB,dstRGB,srcAlpha,dstAlpha,eqRGB,eqAlpha;
        glGetIntegerv(GL_BLEND_SRC_RGB,&srcRGB); glGetIntegerv(GL_BLEND_DST_RGB,&dstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA,&srcAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA,&dstAlpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB,&eqRGB); glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&eqAlpha);
        GLboolean depthWrite;
        glGetIntegerv(GL_DEPTH_FUNC,&depthFunction);
        glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&activeTexture);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vertexArray);
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        bool const depthTest=glIsEnabled(GL_DEPTH_TEST), cull=glIsEnabled(GL_CULL_FACE), blend=glIsEnabled(GL_BLEND);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        glBindTexture(GL_TEXTURE_2D,m_texture);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        if (panoramaOnly) {
            glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        }
        use();
        loadFog(fog);
        loadVec3(m_cameraForward,glm::transpose(glm::mat3(view))*glm::vec3(0,0,-1));
        loadUint(m_panoramaOnly,panoramaOnly ? 1u : 0u);
        loadMat4(m_inverseProjection,glm::value_ptr(glm::inverse(projection)));
        loadMat3(m_cameraRotation,glm::value_ptr(glm::transpose(glm::mat3(view))));
        auto const &s=m_settings;
        loadVec2(m_shape,{s.radius,s.rotationRadians});
        loadVec3(m_gradient,{s.baseHeight,s.gradientMiddle,s.gradientHeight});
        loadVec2(m_imageLimits,{s.baseHeight+s.imageBottom,s.baseHeight+s.imageTop});
        loadVec3(m_flags,{s.black ? 1.f : 0.f,s.hasImage && m_texture && ((!m_clouds && !m_sun) || panoramaOnly) ? 1.f : 0.f,s.cameraFacingStrip ? 1.f : 0.f});
        if (s.cameraFacingStrip) {
            glm::vec3 forward=glm::transpose(glm::mat3(view))*glm::vec3(0,0,-1);
            forward.x=-forward.x;
            auto const strip=NFS4::ProjectHorizon(forward,s.radius,s.rotationRadians/6.28318530718f,0,0);
            loadVec3(m_stripForward,strip.bottom/s.radius);
            loadVec3(m_stripShape,{strip.phase+0.5f,NFS4::HorizonCircumference,position.y});
        }
        loadVec3(m_skyTop,s.skyTop/255.f);
        loadVec3(m_skyBottom,s.skyBottom/255.f);
        loadVec3(m_oppositeSky,s.oppositeSkyBottom/255.f);
        loadVec3(m_earthTop,s.earthTop/255.f);
        loadVec3(m_earthBottom,s.earthBottom/255.f);
        loadSampler2D(m_panorama,0);
        glBindVertexArray(m_vertexArray);
        glDrawArrays(GL_TRIANGLES,0,3);
        glBindVertexArray(vertexArray);
        glUseProgram(program);
        glBindTexture(GL_TEXTURE_2D,texture);
        glActiveTexture(activeTexture);
        glDepthMask(depthWrite);
        glDepthFunc(depthFunction);
        if (!depthTest) glDisable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE);
        glBlendFuncSeparate(srcRGB,dstRGB,srcAlpha,dstAlpha); glBlendEquationSeparate(eqRGB,eqAlpha);
        if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    }
}
