#include "../../src/Audio/SampleVoice.h"
#include "../../src/Audio/NFS4/BankSampleVoice.h"
#include <array>
#include <iostream>

int main() {
    using namespace OpenNFS;
    try {
        auto require = [](bool value, char const *message) {
            if (!value)
                throw std::runtime_error(message);
        };
        PcmSample loop({22050, 1, 3}, {16384, 0, -32768}, 1, 3);
        SampleVoice voice;
        voice.Start(loop);
        std::array<float, 16> output{};
        voice.Mix(output, 22050, 2048, 1, 1);
        std::array<float, 8> const expected{.5f, .25f, 0, -.5f, -1, -.5f, 0, -.5f};
        for (unsigned i = 0; i < 8; ++i)
            require(output[i * 2] == expected[i] && output[i * 2 + 1] == expected[i], "Fractional loop or mono expansion changed");
        require(voice.Playing() && voice.Position() == 2, "Loop lost fractional playback position");
        std::array<float, 2> pitched{};
        voice.Mix(pitched, 22050, 4096, 1, 1);
        require(pitched[0] == -1 && voice.Position() == 1, "Pitch change restarted sample or skipped loop");
        PcmSample oneShot({22050, 2, 2}, {16384, -16384, 0, 8192});
        voice.Start(oneShot);
        output.fill(.1f);
        voice.Mix(output, 22050, 4096, 1, .5f);
        require(std::abs(output[0] - .6f) < 1e-6f && std::abs(output[1] + .15f) < 1e-6f && std::abs(output[3] - .225f) < 1e-6f &&
                    output[4] == .1f && !voice.Playing(),
                "Stereo mixing or one-shot completion changed");
        voice.Start(loop);
        voice.Mix(output, 1, 65535, 0, 0);
        require(voice.Position() >= 1 && voice.Position() < 3, "Large rate step escaped loop");
        voice.Stop();
        auto const stopped = output;
        voice.Mix(output, 22050, 4096, 1, 1);
        require(output == stopped, "Stopped voice changed output");
        bool rejected = false;
        try {
            PcmSample invalid({22050, 1, 3}, {0, 0, 0}, 2, 4);
        } catch (std::invalid_argument const &) {
            rejected = true;
        }
        require(rejected, "Invalid loop accepted");
        // Two voices share immutable bank data but advance and stop independently.
        NFS4::BankSample sample{loop, {}, {}};
        sample.volume.envelope = {{1, 127}};
        NFS4::BankSampleVoice first, second;
        NFS4::BankVoiceControls controls;
        controls.volume = 127;
        first.Start(sample, controls);
        second.Start(sample, controls);
        first.TickEnvelope();
        require(first.Playing(), "Finite bank envelope ended before its final tick");
        first.TickEnvelope();
        require(!first.Playing() && second.Playing(), "Bank envelope state leaked between voices");
        output.fill(0);
        first.Mix(output, 22050, 1);
        require(output == std::array<float, 16>{}, "Expired bank voice mixed audio");
        first.Start(sample, controls);
        std::array<float, 16> complete{}, partitioned{};
        first.Mix(complete, 22050, 1);
        second.Mix(std::span<float>(partitioned).first(6), 22050, 1);
        second.Mix(std::span<float>(partitioned).subspan(6), 22050, 1);
        require(complete == partitioned && complete[0] != 0, "Bank voice depends on audio callback block size");
        controls.volume = 0;
        first.SetControls(controls);
        output.fill(0);
        first.Mix(output, 22050, 1);
        require(first.Playing() && output == std::array<float, 16>{}, "Muting a bank voice stopped it or left audible samples");
        first.Stop();
        controls.volume = 127;
        first.SetControls(controls);
        require(!first.Playing(), "Updating stopped bank voice restarted playback");
        first.Start(sample, controls);
        first.TickEnvelope();
        require(first.Playing(), "Restart retained an expired bank envelope");
        NFS4::BankSample sustained{loop, {}, {}};
        controls.volume = 64;
        first.Start(sustained, controls);
        first.Release();
        for (unsigned tick = 0; tick < 4; ++tick) {
            first.TickEnvelope();
            require(first.Playing(), "Channel release stopped before the five-tick ramp completed");
        }
        first.TickEnvelope();
        require(!first.Playing(), "Channel release did not stop at negative volume");
        first.Start(sustained, controls);
        first.TickEnvelope();
        require(first.Playing(), "Restart retained a release ramp");
        controls.volume = 127;
        NFS4::BankVoiceInitialization octave;
        octave.note = 72;
        first.Start(sustained, controls, octave);
        complete.fill(0);
        first.Mix(complete, 22050, 1);
        first.Stop();
        sustained.pitch.randomPitchRange = 1200;
        NFS4::BankVoiceInitialization detuned;
        detuned.randomPitch = 1200;
        second.Start(sustained, controls, detuned);
        partitioned.fill(0);
        second.Mix(partitioned, 22050, 1);
        require(complete == partitioned && complete[2] < 0, "Initial note and pitch offset did not reach the sample renderer");
        second.Stop();
        sustained.volume.randomVolumeRange = 127;
        detuned.randomVolume = -127;
        second.Start(sustained, controls, detuned);
        output.fill(0);
        second.Mix(output, 22050, 1);
        require(second.Playing() && output == std::array<float, 16>{}, "Initial random volume did not reach the sample renderer");
        second.Stop();
        sustained.pitch.modulationCurve = {64, 64};
        sustained.pitch.randomModulationPhase = true;
        detuned.pitchPhase = 2;
        second.Start(sustained, controls, detuned);
        require(!second.Playing(), "Invalid initial pitch phase escaped callback validation");
        sustained.pitch.modulationCurve.clear();
        sustained.pitch.baseCents = 1200;
        sustained.pitch.rootNote = 12;
        sustained.volume.baseVolume = 0;
        first.StartPrepared(sustained, controls, {1200, 127, 0, 0});
        controls.volume = 100;
        first.SetControls(controls);
        controls.volume = 127;
        first.SetControls(controls);
        partitioned.fill(0);
        first.Mix(partitioned, 22050, 1);
        require(partitioned == complete, "Prepared bank voice reapplied asset note or volume initialization");
        std::cout << "Sample voice loop, pitch, stereo, completion and bounds tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
