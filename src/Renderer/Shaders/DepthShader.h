#pragma once

#include "../../Util/Utils.h"
#include "BaseShader.h"

namespace OpenNFS {
    class DepthShader : public BaseShader {
      public:
        DepthShader();

        void loadLightSpaceMatrix(glm::mat4 const &lightSpaceMatrix) const;
        void loadTransformMatrix(glm::mat4 const &transformationMatrix) const;
        void bindTextureArray(GLuint textureArrayID, bool car = false) const;
        void bindCarTexture(GLuint textureID) const;

      protected:
        void bindAttributes() override;
        void getAllUniformLocations() override;
        void customCleanup() override;

        GLint lightSpaceMatrixLocation;
        GLint transformationMatrixLocation;
        GLint textureArrayLocation, carTextureLocation, singleTextureLocation, alphaCutoffLocation;
    };
} // namespace OpenNFS
