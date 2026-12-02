#pragma once

#include "../../src/Physics/PhysicsManager.h"
#include "../../src/Scene/Track.h"
#include "SceneContext.h"

namespace OpenNFS::Tools {
    bool RunMenuScenario(SceneContext const &context);
    bool RunTrackScenario(SceneContext const &context, std::shared_ptr<Track> const &track);
    bool RunSessionScenario(SceneContext const &context, std::shared_ptr<Track> const &track);
    void RenderRaceScene(SceneContext const &context, std::shared_ptr<Track> const &track);
    void ValidateRaceFinish(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &logger,
                            std::shared_ptr<Track> const &track, NFSVersion carVersion, char const *carName, std::string const &output);
    void ValidateSkidCache(std::filesystem::path const &archive, bool groundMarks);
    void ValidateFallbackAI(std::shared_ptr<Track> const &track, NFSVersion carVersion, char const *carName);
    void ValidateAIProgress(std::shared_ptr<Track> const &track, char const *carName);
    void ValidateTrackEffects(Track &track, PhysicsManager &physics);
} // namespace OpenNFS::Tools
