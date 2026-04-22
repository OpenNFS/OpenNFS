#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace OpenNFS {
    class AudioSource {
      public:
        virtual ~AudioSource()=default;
        // Stereo float PCM. Called on the audio thread: no allocation, blocking
        // or exceptions. The source must outlive its output device.
        virtual void Render(std::span<float> stereo) noexcept=0;
    };

    class AudioOutput {
      public:
        AudioOutput(AudioSource &source,std::uint32_t sampleRate);
        ~AudioOutput();
        AudioOutput(AudioOutput const &)=delete;
        AudioOutput &operator=(AudioOutput const &)=delete;
      private:
        struct Device;
        std::unique_ptr<Device> m_device;
    };
}
