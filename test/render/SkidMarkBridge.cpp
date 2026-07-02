#include "../../src/Race/NFS4/SkidMarks.h"
#include "../../src/Race/NFS4/WheelEffects.h"
#include "../../src/Race/NFS4/WheelMarkTrail.h"
#include "../../src/Race/NFS3/WheelEffects.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <cstring>

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

namespace {
    OpenNFS::NFS4::WheelMarkTrail contact;
    auto &trail = contact.trail;
    OpenNFS::NFS4::SkidMarks::BlockMarks block;
    OpenNFS::NFS4::MusicRandom random;
}

EXPORT void resetSkidMarks() {
    contact = {};
    block = {};
    random = {};
}

EXPORT void sampleContactMark(int tick, float z, int touching, int material) {
    using namespace OpenNFS::NFS4;
    auto appearance = CalculateWheelMarkAppearance({0, 0, 10}, {}, {0, 0, 1}, {.18f, .19f, .19f}, 10, 1, 0, 0, true);
    auto quad = contact.Update(tick, true, touching != 0, {0, 0, z}, {0, 1, 0}, static_cast<WheelMarkType>(material), appearance);
    if (quad) block.Add(*quad, {}, random);
}

EXPORT int contactMarkType(float *position) {
    for (int i = 0; i < 3; ++i) position[i] = contact.lastContact[i];
    return static_cast<int>(contact.previousType);
}

EXPORT float nfs3MarkStrength(float const *values, int axleState) {
    return OpenNFS::NFS3::WheelMarkStrength({values[0], values[1], values[2]}, {values[3], values[4], values[5]},
        {values[6], values[7], values[8]}, values[9], axleState);
}

EXPORT int nfs3MarkType(float effect, unsigned surface, unsigned weather) {
    return OpenNFS::NFS3::EmitsWheelMark(effect, surface, weather);
}

EXPORT float wheelEffect(float const *values, int const *flags) {
    OpenNFS::NFS4::WheelEffectInput input;
    input.roadAlignment = values[0]; input.frontSlip = values[1]; input.rearSlip = values[2];
    input.slipRatio = values[3]; input.speed = values[4]; input.airborne = flags[0] != 0;
    input.participantMode = flags[1]; input.remoteState = flags[2]; input.remoteVehicle = flags[3] != 0;
    input.recordedEffects = static_cast<std::uint8_t>(flags[4]);
    return OpenNFS::NFS4::WheelEffectStrength(input, flags[5]);
}

EXPORT int wheelMark(float effect, unsigned surface, unsigned weather) {
    return static_cast<int>(OpenNFS::NFS4::SelectWheelMark(effect, surface, weather));
}

EXPORT float wheelMarkStrength(float const *values, int steering, int axleState, int front, float *halfWidth) {
    auto const result = OpenNFS::NFS4::CalculateWheelMarkAppearance({values[0], values[1], values[2]}, {values[3], values[4], values[5]},
        {values[6], values[7], values[8]}, {values[11], values[12], values[13]}, values[9], values[10], steering, axleState, front != 0);
    *halfWidth = result.halfWidth;
    return result.strength;
}

EXPORT void sampleSkidMark(int tick, float const *position, float const *normal, float strength,
                           float halfWidth, int material, int stopping, float const *origin) {
    using namespace OpenNFS::NFS4::SkidMarks;
    auto quad = trail.Sample(tick, {position[0], position[1], position[2]}, {normal[0], normal[1], normal[2]},
                             strength, halfWidth, static_cast<Material>(material), stopping != 0);
    if (quad) block.Add(*quad, {origin[0], origin[1], origin[2]}, random);
}

EXPORT void readSkidMarks(unsigned char *bytes, float *state, unsigned int *integers) {
    // Original block memory layout, so every packed vertex and attribute can
    // be compared with the executable without a second model in Python.
    std::memset(bytes, 0, 0x3614);
    std::memcpy(bytes, &block.origin, 12);
    auto next = static_cast<std::uint32_t>(block.next), count = static_cast<std::uint32_t>(block.count);
    std::memcpy(bytes + 12, &next, 4);
    std::memcpy(bytes + 16, &count, 4);
    for (std::size_t i = 0; i < block.marks.size(); ++i) {
        auto const &mark = block.marks[i];
        std::memcpy(bytes + 0x14 + i * 24, mark.positions.data(), 24);
        bytes[0x3014 + i] = mark.textureAndRepeats;
        bytes[0x3214 + i * 2] = mark.startOpacity;
        bytes[0x3215 + i * 2] = mark.endOpacity;
    }
    for (int i = 0; i < 3; ++i) {
        state[i] = trail.edge.left[i]; state[3 + i] = trail.edge.right[i]; state[6 + i] = trail.lastPosition[i];
    }
    integers[0] = trail.lastTick; integers[1] = trail.opacity;
    integers[2] = trail.active; integers[3] = trail.firstEdge;
    for (int i = 0; i < 6; ++i) integers[4 + i] = random.state[i];
}
