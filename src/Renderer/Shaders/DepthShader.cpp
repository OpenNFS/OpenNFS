#include "DepthShader.h"

namespace OpenNFS {
    std::string const vertexSrc = "../shaders/DepthShader.vert";
    std::string const fragSrc = "../shaders/DepthShader.frag";

    DepthShader::DepthShader() : BaseShader(vertexSrc, fragSrc) {
        DepthShader::bindAttributes();
        DepthShader::getAllUniformLocations();
    }

    void DepthShader::bindAttributes() {
        bindAttribute(0, "vertexPosition_modelspace");
        bindAttribute(1, "vertexUV");
        bindAttribute(2, "normal");
    }

    void DepthShader::getAllUniformLocations() {
        lightSpaceMatrixLocation = getUniformLocation("lightSpaceMatrix");
        transformationMatrixLocation = getUniformLocation("transformationMatrix");
        carTextureLocation = getUniformLocation("carTexture");
        singleTextureLocation = getUniformLocation("singleTexture");
        alphaCutoffLocation = getUniformLocation("alphaCutoff");
        textureArrayLocation = getUniformLocation("textureArray");
    }

    void DepthShader::customCleanup() {
    }

    void DepthShader::bindTextureArray(GLuint const textureArrayID, bool const car) const {
        glUniform1i(singleTextureLocation, 0);
        glUniform1i(carTextureLocation, 1);
        glUniform1f(alphaCutoffLocation, car ? .35f : .7f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, textureArrayID);
        glUniform1i(textureArrayLocation, 0);
    }

    void DepthShader::bindCarTexture(GLuint const textureID) const {
        glUniform1i(singleTextureLocation, 1);
        glUniform1i(carTextureLocation, 1);
        glUniform1i(textureArrayLocation, 0);
        glUniform1f(alphaCutoffLocation, .35f);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, textureID);
    }

    void DepthShader::loadLightSpaceMatrix(glm::mat4 const &lightSpaceMatrix) const {
        loadMat4(lightSpaceMatrixLocation, &lightSpaceMatrix[0][0]);
    }

    void DepthShader::loadTransformMatrix(glm::mat4 const &transformationMatrix) const {
        loadMat4(transformationMatrixLocation, &transformationMatrix[0][0]);
    }
} // namespace OpenNFS
