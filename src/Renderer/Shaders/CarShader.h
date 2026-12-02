#pragma once

#include "BaseShader.h"
#include <Entities/BaseLight.h>

#include "../../Physics/Car.h"
#include "../../Scene/GlobalLight.h"
#include "../../Util/ImageLoader.h"
#include "../../shaders/ShaderPreamble.h"
#include <Shared/HRZ/TrackSky.h>

namespace OpenNFS {
    class CarShader : public BaseShader {
      public:
        explicit CarShader();

        void setShowroom(bool enabled) const;
        void loadDepthBias(float metres) const;
        void loadPaintPalette(glm::vec4 codes, glm::vec4 interior, glm::vec4 driver) const;
        void loadCarColour(glm::vec4 colour, glm::vec4 colour_secondary = {0.0, 0.0, 0.0, 0.0}) const;
        void loadCarTexture(GLuint textureID) const;
        void loadLights(std::vector<LibOpenNFS::BaseLight const *> const &lights) const;
        void loadSpecular(float damper, float reflectivity, float env_reflectivity) const;
        void loadProjectionViewMatrices(glm::mat4 const &projection, glm::mat4 const &view) const;
        void loadTransformationMatrix(glm::mat4 const &transformation) const;
        void bindTextureArray(GLuint textureArrayID) const;
        void setMultiTextured(bool multiTextured) const;
        void setPolyFlagged(bool polyFlagged) const;
        void loadEnvironmentMapTexture() const;
        void SetEnvironmentMap(LibOpenNFS::Shared::SkyImage const &image);
        // CSM methods
        void loadCascadeData(CascadeData const &cascadeData) const;
        void loadShadowMapTextureArray(GLuint shadowMapTextureArrayID) const;

      protected:
        void bindAttributes() override;
        void getAllUniformLocations() override;
        void customCleanup() override;
        void loadEnvMapTextureData();

        GLint transformationMatrixLocation;
        GLint projectionMatrixLocation;
        GLint viewMatrixLocation;
        GLint envMapTextureLocation;
        GLint carTextureLocation;
        GLint colourLocation;
        GLint colourSecondaryLocation;
        GLint paintCodesLocation, interiorColourLocation, driverColourLocation;
        GLint lightPositionLocation[MAX_CAR_CONTRIB_LIGHTS];
        GLint lightColourLocation[MAX_CAR_CONTRIB_LIGHTS];
        GLint attenuationLocation[MAX_CAR_CONTRIB_LIGHTS];
        GLint shineDamperLocation;
        GLint reflectivityLocation;
        GLint envReflectivityLocation;
        GLint carTextureArrayLocation; // Multitextured
        GLint isMultiTexturedLocation; // Multitextured
        GLint hasPolyFlagsLocation;    // PolyFlagged
        // CSM uniforms
        GLint lightSpaceMatricesLocation[CSM_NUM_CASCADES];
        GLint cascadePlaneDistancesLocation;
        GLint shadowMapArrayLocation;
        GLint showroomLocation;
        GLint depthBiasLocation;

        GLuint envMapTextureID = 0;
    };
} // namespace OpenNFS
