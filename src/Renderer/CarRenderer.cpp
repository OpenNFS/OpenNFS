#include "CarRenderer.h"

namespace OpenNFS {
    void CarRenderer::Render(std::shared_ptr<Car> const &car, BaseCamera const &camera, std::vector<BaseLight const *> const &trackLights,
                             GLuint const shadowMapArrayID, bool const showroom, FogParameters const &fog) const {
        m_carShader.use();
        m_carShader.loadFog(showroom ? FogParameters{} : fog);
        m_carShader.setShowroom(showroom);

        // This shader state doesn't change during a car renderpass
        m_carShader.loadProjectionViewMatrices(camera.projectionMatrix, camera.viewMatrix);
        m_carShader.setPolyFlagged(car->carBodyModel.m_polygon_flags.empty());
        m_carShader.loadCarColour(glm::vec4(1.0f, 1.0f, 1.0f, 1.0f));
        m_carShader.loadLights(trackLights);
        m_carShader.loadEnvironmentMapTexture();

        // Load CSM data for shadows
        if (!showroom) {
            m_carShader.loadCascadeData(dynamic_cast<GlobalLight const *>(trackLights.front())->cascadeData);
            m_carShader.loadShadowMapTextureArray(shadowMapArrayID);
        }

        // Check if we're texturing the car from multiple textures, if we are, let the shader know with a uniform and bind texture array
        m_carShader.setMultiTextured(car->renderInfo.isMultitexturedModel);
        if (car->renderInfo.isMultitexturedModel) {
            m_carShader.bindTextureArray(car->renderInfo.textureArrayID);
        } else {
            m_carShader.loadCarTexture(car->renderInfo.textureID);
        }

        // Render the Car models
        for (auto &misc_model : car->miscModels) {
            m_carShader.loadTransformationMatrix(misc_model.ModelMatrix);
            m_carShader.loadSpecular(misc_model.specularDamper, 0, 0);
            misc_model.Render();
        }

        m_carShader.loadTransformationMatrix(car->leftFrontWheelModel.ModelMatrix);
        m_carShader.loadSpecular(car->leftFrontWheelModel.specularDamper, 0, 0);
        car->leftFrontWheelModel.Render();

        m_carShader.loadTransformationMatrix(car->leftRearWheelModel.ModelMatrix);
        m_carShader.loadSpecular(car->leftRearWheelModel.specularDamper, 0, 0);
        car->leftRearWheelModel.Render();

        m_carShader.loadTransformationMatrix(car->rightFrontWheelModel.ModelMatrix);
        m_carShader.loadSpecular(car->rightFrontWheelModel.specularDamper, 0, 0);
        car->rightFrontWheelModel.Render();

        m_carShader.loadTransformationMatrix(car->rightRearWheelModel.ModelMatrix);
        m_carShader.loadSpecular(car->rightRearWheelModel.specularDamper, 0, 0);
        car->rightRearWheelModel.Render();

        m_carShader.loadTransformationMatrix(car->carBodyModel.ModelMatrix);
        m_carShader.loadSpecular(car->carBodyModel.specularDamper, car->carBodyModel.specularReflectivity,
                                 car->carBodyModel.envReflectivity);
        m_carShader.loadCarColour(car->vehicleState.colour,
                                  car->vehicleState.colourSecondary); // The colour should only apply to the car body
        car->carBodyModel.Render();

        m_carShader.unbind();
        if (!showroom) {
            glm::vec3 const forward = glm::normalize(car->leftHeadLight.direction);
            auto drawLamp = [&](glm::vec3 position, glm::vec3 direction, glm::vec3 colour, float radius) {
                glm::vec3 const toCamera = camera.position - position;
                float const distance = glm::length(toCamera);
                if (distance <= .001f) return;
                float const facing = glm::clamp(glm::dot(toCamera / distance, direction) * 2.f, 0.f, 1.f);
                if (facing <= 0) return;
                m_lamps.Draw(camera.projectionMatrix, camera.viewMatrix, position + direction * .025f,
                             colour * facing, radius, fog);
            };
            if (car->vehicleState.headlightsActive) {
                drawLamp(car->leftHeadLight.position, forward, {1, .95f, .85f}, .18f);
                drawLamp(car->rightHeadLight.position, forward, {1, .95f, .85f}, .18f);
            }
            if (car->leftTailLight.active) {
                drawLamp(car->leftTailLight.position, -forward, glm::vec3(car->leftTailLight.colour), .14f);
                drawLamp(car->rightTailLight.position, -forward, glm::vec3(car->rightTailLight.colour), .14f);
            }
        }
    }

    CarRenderer::~CarRenderer() {
        // Cleanup VBOs and shaders
        m_carShader.cleanup();
    }

} // namespace OpenNFS
