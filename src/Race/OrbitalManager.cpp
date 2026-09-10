#include "OrbitalManager.h"

namespace OpenNFS {
    OrbitalManager::OrbitalManager()
        : m_sun(std::make_unique<GlobalLight>(glm::vec3(0), glm::vec3(-120, 140, 80))) {
        Configure(nullptr, false, false);
    }

    void OrbitalManager::Configure(LibOpenNFS::Shared::TrackSky const *sky, bool night, bool weather) {
        glm::vec3 direction = glm::normalize(glm::vec3(-.6f, .7f, .4f));
        if (sky && sky->sunSettings.enabled) {
            auto const &sun = sky->sunSettings;
            constexpr float TurnsToRadians = 6.283185307f;
            // Match the world-space direction of the authored sky sprite.
            direction = glm::normalize(glm::vec3(-std::cos(sun.theta * TurnsToRadians),
                std::cos(sun.rho * TurnsToRadians), std::sin(sun.theta * TurnsToRadians)));
        }
        m_sun->position = direction * SKYDOME_RADIUS;
        // Day/night are asset variants, not an accelerated running clock.
        // Overcast and night retain their baked fill without hard sun shadows.
        bool const directSun = !night && !weather && direction.y > .05f;
        m_sun->colour = directSun ? glm::vec4(.55f, .52f, .47f, 1.f) : glm::vec4(0, 0, 0, 1);
        m_sun->attenuation = {1, 0, 0};
    }

    void OrbitalManager::Update(BaseCamera const &camera) const {
        m_sun->ChangeTarget(camera.position);
        m_sun->Update();
        m_sun->UpdateCascades(camera);
    }

    GlobalLight *OrbitalManager::GetActiveGlobalLight() const { return m_sun.get(); }
}
