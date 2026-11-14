#include "../../src/Race/NFS4/SkidMarks.h"
#include "../../src/Race/NFS4/WheelEffects.h"
#include "../../src/Race/NFS4/WheelMarkTrail.h"
#include "../../src/Race/NFS3/WheelEffects.h"
#include <iostream>
#include <stdexcept>

int main() {
    using namespace OpenNFS::NFS4::SkidMarks;
    auto require = [](bool condition) { if (!condition) throw std::runtime_error("Skid mark mismatch"); };
    struct Random {
        unsigned calls{};
        unsigned Next() { return calls++; }
    } random;
    WheelTrail trail;
    glm::vec3 const normal{0, 1, 0};
    auto sample = [&](int tick, float z, bool stopping = false) {
        return trail.Sample(tick, {0, 0, z}, normal, 1.f, RubberHalfWidth, Material::Rubber, stopping);
    };
    require(!sample(1, 0));
    require(!sample(2, .25f));
    require(!sample(2, 1)); // One update per simulation tick.
    auto first = sample(3, .5f);
    require(first && first->startOpacity == 0 && first->endOpacity == 143 && first->repeats == 1);
    require(first->start.left == glm::vec3(.18f, 0, 0));
    auto last = sample(3, 1, true); // Stopping flushes even on the same tick.
    require(last && !trail.active && last->startOpacity == 143);
    require(!sample(4, 1));
    require(!sample(5, 10) && !trail.active); // A reset must not draw a bridge.
    require(!sample(6, 10));
    require(sample(7, 18)->repeats == 15); // Exactly eight metres is accepted.
    trail.Break();
    require(!trail.active && !trail.firstEdge);

    BlockMarks block;
    for (std::size_t i = 0; i < MarksPerBlock + 3; ++i) require(block.Add(*first, {}, random));
    require(block.next == 3 && block.count == MarksPerBlock && random.calls == MarksPerBlock + 3);
    require(block.revision == MarksPerBlock + 3);
    require(block.marks[0].positions[0][1] == 19); // 0.075 m lifted and quantized at 1/256 m.
    require((block.marks[0].textureAndRepeats >> 4) == 1);
    first->material = Material::Ground;
    require(block.Add(*first, {}, random));
    require(block.marks[3].textureAndRepeats == 0x12 && random.calls == MarksPerBlock + 3);
    auto const before = block.next;
    first->end.left.x = 101;
    require(!block.Add(*first, {}, random) && block.next == before && random.calls == MarksPerBlock + 3);
    require(block.revision == MarksPerBlock + 4); // Rejected marks do not invalidate the render cache.
    auto const revision = block.revision;
    first->end.left.x = 0;
    for (std::size_t i = 0; i < MarksPerBlock; ++i) require(block.Add(*first, {}, random));
    require(block.next == before && block.count == MarksPerBlock && block.revision == revision + MarksPerBlock);
    require(Opacity(0) == 15 && Opacity(1) == 143 && Opacity(-1) == 15);
    using namespace OpenNFS::NFS4;
    WheelEffectInput input;
    input.frontSlip = 1;
    require(WheelEffectStrength(input, 0) == .75f && WheelEffectStrength(input, 2) == 0);
    input.airborne = true;
    require(WheelEffectStrength(input, 0) == 0);
    input.airborne = false;
    input.roadAlignment = std::nextafter(.9f, 0.f);
    require(WheelEffectStrength(input, 0) == 0);
    input.roadAlignment = .9f;
    require(WheelEffectStrength(input, 0) == .75f);
    require(SelectWheelMark(1, 1, 0) == WheelMarkType::Rubber);
    require(SelectWheelMark(1, 1, 1) == WheelMarkType::None);
    require(SelectWheelMark(1, 19, 2) == WheelMarkType::Ground);
    require(SelectWheelMark(0, 3, 0) == WheelMarkType::None);
    input.participantMode = 2; input.remoteState = 2; input.remoteVehicle = true;
    input.recordedEffects = 0x70; input.speed = 10;
    require(WheelEffectStrength(input, 2) > WheelEffectStrength(input, 0));
    auto const straight = CalculateWheelMarkAppearance({0, 0, 10}, {}, {0, 0, 1}, {.18f, .19f, .19f}, 10, 1, 0, 0, false);
    auto const sideways = CalculateWheelMarkAppearance({10, 0, 0}, {}, {0, 0, 1}, {.18f, .19f, .19f}, 10, 1, 0, 0, false);
    require(straight.halfWidth == .18f && std::abs(sideways.halfWidth - .076f) < .000001f);
    WheelMarkTrail contact;
    auto update = [&](int tick, float z, WheelMarkType type, bool enabled = true, bool touching = true) {
        return contact.Update(tick, enabled, touching, {0, 0, z}, normal, type, straight);
    };
    require(!update(1, 0, WheelMarkType::Rubber));
    require(update(2, 1, WheelMarkType::Rubber).has_value());
    require(!update(3, 2, WheelMarkType::Ground)); // Material changes begin a new strip.
    auto ground = update(4, 3, WheelMarkType::Ground);
    require(ground && ground->material == Material::Ground && ground->startOpacity == 0);
    require(std::abs(ground->end.left.x - .405f) < .000001f);
    require(!update(5, 4, WheelMarkType::Ground, true, false));
    require(!contact.trail.active);
    namespace NFS3 = OpenNFS::NFS3;
    require(NFS3::WheelEffectStrength(1, 1, 0, false, 1) == 7.5f);
    require(NFS3::WheelEffectStrength(1, 1, 2, false, 1) == 1.f);
    require(NFS3::WheelEffectStrength(10, 10, 0, false, 1) == 10.f);
    require(NFS3::WheelEffectStrength(1, 1, 0, true, 1) == 0);
    require(NFS3::WheelEffectStrength(1, 1, 0, false, .9f) == 0);
    require(NFS3::EmitsWheelMark(1, 1, 0) && !NFS3::EmitsWheelMark(1, 3, 0));
    require(!NFS3::EmitsWheelMark(1, 1, 1) && !NFS3::EmitsWheelMark(0, 1, 0));
    require(NFS3::WheelMarkStrength({0, 0, 10}, {}, {0, 0, 1}, 10, 0) == .2f);
    require(!update(6, 5, WheelMarkType::Rubber));
    require(!update(7, 6, WheelMarkType::Rubber, false));
    require(!contact.trail.active);
    std::cout << "Skid spacing, final samples, reset gaps, opacity, quantization and block rings passed\n";
}
