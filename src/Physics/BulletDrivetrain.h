#pragma once

#include <Entities/Car.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace OpenNFS {
    // Generic approximation for the Bullet model, independent of asset formats.
    // Ratios express engine RPM per m/s; torque samples start at zero RPM.
    class BulletDrivetrain {
      public:
        explicit BulletDrivetrain(LibOpenNFS::Car::PhysicsData const &data, bool automatic)
            : m_data(data), m_automatic(automatic) {}

        struct Output {
            std::array<float, 4> engineForce{}, brakeImpulse{}; // FL, FR, RL, RR
            float rpm{};
            int gear{1}; // reverse, neutral, first ...
        };

        void Reset(int requestedGear) { m_gear = std::clamp(requestedGear, 0, std::max(0, GearCount() - 1)); }

        bool HasPerformanceData() const {
            auto const &ratios = Ratios();
            auto const &efficiency = Efficiency();
            int const count = GearCount();
            return count >= 3 && count <= 8 && ratios.size() >= size_t(count) && efficiency.size() >= size_t(count) &&
                m_data.torqueCurve.size() >= 2 && std::isfinite(m_data.torqueCurveRpmStep) && m_data.torqueCurveRpmStep > 0 &&
                m_data.engineMinimumRpm < m_data.engineRedlineInRpm && m_data.mass > 0 &&
                std::all_of(ratios.begin(), ratios.begin() + count, [](float r) { return std::isfinite(r); }) &&
                std::all_of(efficiency.begin(), efficiency.begin() + count, [](float e) { return std::isfinite(e) && e >= 0; }) &&
                std::all_of(m_data.torqueCurve.begin(), m_data.torqueCurve.end(), [](float t) { return std::isfinite(t) && t >= 0; });
        }

        Output Step(float speed, float throttle, float brake, bool handbrake, int requestedGear, float seconds) {
            Output output;
            if (!HasPerformanceData() || !std::isfinite(seconds) || seconds <= 0 || !std::isfinite(speed)) return output;
            throttle = std::clamp(throttle, 0.f, 1.f);
            brake = std::clamp(brake, 0.f, 1.f);
            requestedGear = std::clamp(requestedGear, 0, GearCount() - 1);
            auto const &ratios = Ratios();
            float const velocity = std::abs(speed);
            if (!m_automatic || requestedGear < 2) m_gear = requestedGear;
            else {
                m_gear = std::clamp(m_gear, 2, GearCount() - 1);
                // Deliberately generic shift points with hysteresis, not a
                // reconstruction of any game's automatic transmission.
                constexpr float upshiftFraction = .9f, downshiftFraction = .35f;
                float const rpm = velocity * std::abs(ratios[m_gear]);
                if (m_gear + 1 < GearCount() && rpm > m_data.engineRedlineInRpm * upshiftFraction) ++m_gear;
                else if (m_gear > 2 && rpm < m_data.engineRedlineInRpm * downshiftFraction &&
                         velocity * std::abs(ratios[m_gear - 1]) < m_data.engineRedlineInRpm * upshiftFraction) --m_gear;
            }
            output.gear = m_gear;
            float const coupledRpm = velocity * std::abs(ratios[m_gear]);
            output.rpm = m_gear == 1 ? m_data.engineMinimumRpm + throttle * (m_data.engineRedlineInRpm - m_data.engineMinimumRpm) :
                std::clamp(coupledRpm, float(m_data.engineMinimumRpm), float(m_data.engineRedlineInRpm));
            float const sample = std::clamp(output.rpm / m_data.torqueCurveRpmStep, 0.f, float(m_data.torqueCurve.size() - 1));
            size_t const lower = static_cast<size_t>(sample), upper = std::min(lower + 1, m_data.torqueCurve.size() - 1);
            float const torque = std::lerp(m_data.torqueCurve[lower], m_data.torqueCurve[upper], sample - lower);
            // Torque * angular speed / road speed gives longitudinal force.
            constexpr float radiansPerRpm = 0.104719755f;
            float force = torque * std::abs(ratios[m_gear]) * Efficiency()[m_gear] * radiansPerRpm * throttle;
            if (m_gear == 1 || coupledRpm >= m_data.engineRedlineInRpm || velocity >= m_data.maximumVelocityOfCar) force = 0;
            if (m_gear == 0) force = -force;
            float const frontDrive = std::clamp(m_data.frontDriveRatio, 0.f, 1.f);
            float const frontBrake = std::clamp(m_data.frontBiasBrakeRatio, 0.f, 1.f);
            float const totalBrakeImpulse = std::max(0.f, m_data.mass * m_data.maximumBrakingDeceleration * seconds);
            for (size_t wheel = 0; wheel < 4; ++wheel) {
                bool const front = wheel < 2;
                output.engineForce[wheel] = force * (front ? frontDrive : 1.f - frontDrive) * .5f;
                output.brakeImpulse[wheel] = totalBrakeImpulse * brake * (front ? frontBrake : 1.f - frontBrake) * .5f;
                if (!front && handbrake) output.brakeImpulse[wheel] = std::max(output.brakeImpulse[wheel], totalBrakeImpulse * .5f);
                // Bullet prioritises engine impulse over brakes on a wheel.
                if (output.brakeImpulse[wheel] > 0) output.engineForce[wheel] = 0;
            }
            return output;
        }

      private:
        std::vector<float> const &Ratios() const { return m_automatic ? m_data.velocityToRpmRatioAutomatic : m_data.velocityToRpmRatioManual; }
        std::vector<float> const &Efficiency() const { return m_automatic ? m_data.gearEfficiencyAutomatic : m_data.gearEfficiencyManual; }
        int GearCount() const { return m_automatic ? m_data.numberOfGearsAutomatic : m_data.numberOfGearsManual; }
        LibOpenNFS::Car::PhysicsData const &m_data;
        bool m_automatic{};
        int m_gear{1};
    };
}
