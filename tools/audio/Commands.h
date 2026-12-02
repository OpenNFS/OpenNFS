#pragma once

namespace OpenNFS::Tools::Audio {
    int DecodeStream(int argc, char **argv);
    int PlayStream(int argc, char **argv);
    int DecodeBank(int argc, char **argv);
    int InspectPitch(int argc, char **argv);
    int InspectVolume(int argc, char **argv);
    int CheckRain(int argc, char **argv);
    int PlayBank(int argc, char **argv);
    int CheckEngine(int argc, char **argv);
    int CheckBankAssets(int argc, char **argv);
    int CheckTrackSound(int argc, char **argv);
    int CheckVoicePool(int argc, char **argv);
    int CheckNFS3Engine(int argc, char **argv);
    int CheckNFS3Music(int argc, char **argv);
    int CheckSkid(int argc, char **argv);
} // namespace OpenNFS::Tools::Audio
