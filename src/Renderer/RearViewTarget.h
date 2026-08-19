#pragma once
#include <GL/glew.h>
#include <stdexcept>

namespace OpenNFS {
    // A bounded offscreen colour/depth target. The scope restores the caller's
    // framebuffer and raster state even when a scene draw throws.
    class RearViewTarget {
      public:
        ~RearViewTarget() { glDeleteFramebuffers(1, &m_framebuffer); glDeleteTextures(1, &m_texture); glDeleteRenderbuffers(1, &m_depth); }
        RearViewTarget() = default;
        RearViewTarget(RearViewTarget const &) = delete;
        RearViewTarget &operator=(RearViewTarget const &) = delete;
        GLuint Texture() const { return m_texture; }
        template<class Draw> void Render(int width, int height, Draw draw) {
            struct Restore {
                GLint drawBuffer{}, readBuffer{}, viewport[4]{}, scissorBox[4]{}, texture{}, renderbuffer{}, activeTexture{};
                GLfloat clear[4]{};
                GLboolean depthMask{}, depthTest{}, scissor{};
                Restore() {
                    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawBuffer); glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readBuffer);
                    glGetIntegerv(GL_SCISSOR_BOX, scissorBox); glGetIntegerv(GL_VIEWPORT, viewport); glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
                    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture); glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture); glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
                    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask); depthTest = glIsEnabled(GL_DEPTH_TEST); scissor = glIsEnabled(GL_SCISSOR_TEST);
                }
                ~Restore() {
                    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawBuffer); glBindFramebuffer(GL_READ_FRAMEBUFFER, readBuffer);
                    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]); glClearColor(clear[0], clear[1], clear[2], clear[3]);
                    glActiveTexture(activeTexture); glBindTexture(GL_TEXTURE_2D, texture); glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
                    glDepthMask(depthMask); if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
                    glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);
                    if (scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
                }
            } restore;
            if (width <= 0 || height <= 0 || width > 1024 || height > 1024) throw std::invalid_argument("Invalid mirror size");
            if (!m_framebuffer) {
                glGenFramebuffers(1, &m_framebuffer); glGenTextures(1, &m_texture); glGenRenderbuffers(1, &m_depth);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
            if (m_width != width || m_height != height) {
                glBindTexture(GL_TEXTURE_2D, m_texture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glBindRenderbuffer(GL_RENDERBUFFER, m_depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
                if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("Mirror framebuffer incomplete");
                m_width = width; m_height = height;
            }
            glViewport(0, 0, width, height); glDisable(GL_SCISSOR_TEST); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE);
            glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            draw();
        }
      private:
        GLuint m_framebuffer{}, m_texture{}, m_depth{};
        int m_width{}, m_height{};
    };
}
