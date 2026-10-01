#include "AudioOutput.h"
#include <miniaudio.h>
#include <stdexcept>
#include <string>
#include <atomic>
#include <algorithm>
#include <cmath>

namespace OpenNFS {
    namespace { std::atomic<float> effectsVolume{1.f}; std::atomic<bool> effectsPaused{false}; }

    void AudioOutput::SetEffectsPaused(bool paused) { effectsPaused.store(paused, std::memory_order_relaxed); }

    void AudioOutput::SetEffectsVolume(float volume) {
        effectsVolume.store(std::isfinite(volume) ? std::clamp(volume, 0.f, 1.f) : 0.f, std::memory_order_relaxed);
    }

    struct AudioOutput::Device {
        AudioSource *source{};
        Category category{};
        ma_device device{};
        bool initialized{};
        ~Device() { if (initialized) ma_device_uninit(&device); }
    };

    AudioOutput::AudioOutput(AudioSource &source,std::uint32_t sampleRate, Category category) : m_device(std::make_unique<Device>()) {
        auto config=ma_device_config_init(ma_device_type_playback);
        config.playback.format=ma_format_f32;
        config.playback.channels=2;
        config.sampleRate=sampleRate;
        m_device->source = &source;
        m_device->category = category;
        config.pUserData=m_device.get();
        config.dataCallback=[](ma_device *device,void *output,void const *,ma_uint32 frames) {
            auto &state = *static_cast<Device *>(device->pUserData);
            std::span<float> samples{static_cast<float *>(output), std::size_t(frames) * 2};
            if (state.category == Category::Effects && effectsPaused.load(std::memory_order_relaxed)) {
                std::fill(samples.begin(), samples.end(), 0.f);
                return; // Freeze sample cursors, including countdown speech.
            }
            state.source->Render(samples);
            if (state.category == Category::Effects) {
                float const gain = effectsVolume.load(std::memory_order_relaxed);
                for (auto &sample : samples) sample *= gain;
            }
        };
        auto result=ma_device_init(nullptr,&config,&m_device->device);
        if (result!=MA_SUCCESS) throw std::runtime_error("Cannot initialize audio output: "+std::to_string(result));
        m_device->initialized=true;
        if (m_device->device.pContext->backend==ma_backend_null) throw std::runtime_error("No physical audio output backend available");
        result=ma_device_start(&m_device->device);
        if (result!=MA_SUCCESS) throw std::runtime_error("Cannot start audio output: "+std::to_string(result));
    }

    AudioOutput::~AudioOutput()=default;
}
