#pragma once
#include "../Camera/BaseCamera.h"
#include "Shaders/BaseShader.h"

namespace OpenNFS {
    // A reusable matte stage with an analytic contact shadow; no per-car artwork.
    class ShowroomFloor final : public BaseShader {
      public:
        ShowroomFloor() : BaseShader("../shaders/ShowroomFloor.vert", "../shaders/ShowroomFloor.frag") {
            getAllUniformLocations();
            glGenVertexArrays(1, &vao);
        }
        ~ShowroomFloor() override {
            glDeleteVertexArrays(1, &vao);
            cleanup();
        }
        void Render(BaseCamera const &camera, float floorHeight, glm::vec4 footprint) {
            auto const inverse = glm::inverse(camera.projectionMatrix * camera.viewMatrix);
            use();
            loadMat4(inverseLocation, &inverse[0][0]);
            loadVec3(eyeLocation, camera.position);
            loadFloat(heightLocation, floorHeight);
            loadVec4(footprintLocation, footprint);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glBindVertexArray(0);
            glDepthMask(GL_TRUE);
            glEnable(GL_DEPTH_TEST);
            unbind();
        }

      private:
        GLuint vao{};
        GLint inverseLocation{}, eyeLocation{}, heightLocation{}, footprintLocation{};
        void bindAttributes() override {
        }
        void customCleanup() override {
        }
        void getAllUniformLocations() override {
            inverseLocation = getUniformLocation("inverseViewProjection");
            eyeLocation = getUniformLocation("eye");
            heightLocation = getUniformLocation("floorHeight");
            footprintLocation = getUniformLocation("footprint");
        }
    };
} // namespace OpenNFS
