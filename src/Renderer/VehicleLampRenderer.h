#pragma once
#include "Shaders/ShaderSet.h"
#include "FogParameters.h"
#include <glm/gtc/type_ptr.hpp>

namespace OpenNFS {
    class VehicleLampRenderer {
      public:
        VehicleLampRenderer() {
            m_shaders.SetVersion("330");
            m_shaders.SetPreambleFile("../shaders/ShaderPreamble.h");
            m_program = m_shaders.AddProgramFromExts({"../shaders/VehicleLamp.vert", "../shaders/VehicleLamp.frag"});
            m_shaders.UpdatePrograms();
            glGenVertexArrays(1, &m_vao);
        }
        ~VehicleLampRenderer() { glDeleteVertexArrays(1, &m_vao); }
        VehicleLampRenderer(VehicleLampRenderer const &) = delete;
        VehicleLampRenderer &operator=(VehicleLampRenderer const &) = delete;

        void Draw(glm::mat4 const &projection, glm::mat4 const &view, glm::vec3 position, glm::vec3 colour,
                  float radius, FogParameters const &fog) const {
            if (!m_program || !*m_program) return;
            GLint oldProgram, oldVao, sourceRGB, destinationRGB, sourceAlpha, destinationAlpha, equationRGB, equationAlpha;
            GLboolean depthWrite;
            bool const blend = glIsEnabled(GL_BLEND), depth = glIsEnabled(GL_DEPTH_TEST);
            glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
            glGetIntegerv(GL_BLEND_SRC_RGB, &sourceRGB); glGetIntegerv(GL_BLEND_DST_RGB, &destinationRGB);
            glGetIntegerv(GL_BLEND_SRC_ALPHA, &sourceAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA, &destinationAlpha);
            glGetIntegerv(GL_BLEND_EQUATION_RGB, &equationRGB); glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &equationAlpha);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
            glEnable(GL_BLEND); glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);
            glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE);
            glUseProgram(*m_program); glBindVertexArray(m_vao);
            auto location = [&](char const *name) { return glGetUniformLocation(*m_program, name); };
            glUniformMatrix4fv(location("projection"), 1, GL_FALSE, glm::value_ptr(projection));
            glUniformMatrix4fv(location("view"), 1, GL_FALSE, glm::value_ptr(view));
            glUniform3fv(location("position"), 1, glm::value_ptr(position));
            glUniform3fv(location("lampColour"), 1, glm::value_ptr(colour));
            glUniform1f(location("radius"), radius);
            glUniform1i(location("fogEnabled"), fog.enabled);
            glUniform3f(location("fogColour"), 0, 0, 0);
            glUniform1fv(location("fogTable"), static_cast<GLsizei>(fog.table.size()), fog.table.data());
            glDrawArrays(GL_TRIANGLES, 0, 6);
            glDepthMask(depthWrite);
            glBlendFuncSeparate(sourceRGB, destinationRGB, sourceAlpha, destinationAlpha);
            glBlendEquationSeparate(equationRGB, equationAlpha);
            if (!blend) glDisable(GL_BLEND);
            if (!depth) glDisable(GL_DEPTH_TEST);
            glUseProgram(oldProgram); glBindVertexArray(oldVao);
        }
      private:
        ShaderSet m_shaders;
        GLuint *m_program{};
        GLuint m_vao{};
    };
}
