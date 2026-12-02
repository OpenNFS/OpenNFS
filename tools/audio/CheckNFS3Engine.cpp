#include "../../src/Audio/NFS3/EnginePlayback.h"
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

namespace OpenNFS::Tools::Audio {

    int CheckNFS3Engine(int argc, char **argv) {
        try {
            if (argc != 2 && argc != 3)
                throw std::runtime_error("Usage: AudioTool nfs3-engine car.bnk [--play]");
            OpenNFS::NFS3::EnginePlayback engine(argv[1]);
            if (argc == 3) {
                if (std::string(argv[2]) != "--play")
                    throw std::runtime_error("Unknown option");
                engine.Update(1000, 8000, 0);
                OpenNFS::AudioOutput output(engine, OpenNFS::NFS3::EnginePlayback::OutputRate);
                std::this_thread::sleep_for(std::chrono::seconds(1));
                engine.Update(6500, 8000, 255);
                std::this_thread::sleep_for(std::chrono::seconds(1));
                engine.Update(1000, 8000, 0);
                std::this_thread::sleep_for(std::chrono::seconds(1));
                std::cout << "Physical audio device opened and played three phases\n";
                return 0;
            }
            // The adjacent opponent bank must pan to the correct channel and mute
            // outside its radius without stopping the loop's playback cursor.
            auto const nearbyPath = std::filesystem::path(argv[1]).parent_path() / "ocar.bnk";
            OpenNFS::NFS3::NearbyEngine nearby(nearbyPath);
            std::vector<float> spatial(44100 * 2);
            for (int side : {-1, 1, 0}) {
                nearby.Update(5000, 8000, side ? 5.f : 100.f, float(side));
                nearby.ApplyControls();
                nearby.TickEnvelope();
                std::fill(spatial.begin(), spatial.end(), 0.f);
                nearby.Mix(spatial, 44100, .08f);
                double left = 0, right = 0;
                for (std::size_t frame = 0; frame < spatial.size() / 2; ++frame) {
                    left += spatial[frame * 2] * spatial[frame * 2];
                    right += spatial[frame * 2 + 1] * spatial[frame * 2 + 1];
                }
                if ((side < 0 && !(left > right * 10 && left > .00001)) || (side > 0 && !(right > left * 10 && right > .00001)) ||
                    (!side && left + right != 0))
                    throw std::runtime_error("Opponent spatial controls failed");
            }
            std::cout << "Opponent left/right placement and out-of-range silence passed\n";
            std::vector<float> samples(44100 * 2);
            engine.Render(samples);
            for (auto value : samples)
                if (value != 0)
                    throw std::runtime_error("Engine played before receiving controls");
            OpenNFS::NFS3::EnginePlayback field(argv[1]);
            for (unsigned i = 0; i < 7; ++i)
                field.AddNearby(nearbyPath);
            field.Update(6500, 8000, 255);
            for (unsigned i = 0; i < 7; ++i)
                field.UpdateNearby(i, 6500, 8000, 1.f, 0.f);
            field.Render(samples);
            float fieldPeak = 0;
            for (float value : samples) {
                if (!std::isfinite(value) || std::abs(value) > 1.f)
                    throw std::runtime_error("Eight-car mix clipped");
                fieldPeak = std::max(fieldPeak, std::abs(value));
            }
            if (fieldPeak < .001f)
                throw std::runtime_error("Eight-car mix silent");
            std::cout << "Eight-car mix peak " << fieldPeak << '\n';
            for (int phase = 0; phase < 3; ++phase) {
                int const rpm = phase == 1 ? 6500 : 1000;
                engine.Update(rpm, 8000, phase == 1 ? 255 : 0);
                double energy = 0;
                float peak = 0;
                for (int second = 0; second < 3; ++second) {
                    engine.Render(samples);
                    for (auto value : samples) {
                        if (!std::isfinite(value))
                            throw std::runtime_error("Non-finite engine sample");
                        energy += value * value;
                        peak = std::max(peak, std::abs(value));
                    }
                }
                if (energy < .00001 || peak > 1)
                    throw std::runtime_error("Engine output silent or clipped");
                std::cout << "RPM " << rpm << ": RMS " << std::sqrt(energy / (samples.size() * 3)) << ", peak " << peak << '\n';
            }
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
