add_executable(AudioTool
    audio/Main.cpp
    audio/DecodeStream.cpp
    audio/PlayStream.cpp
    audio/DecodeBank.cpp
    audio/InspectPitch.cpp
    audio/InspectVolume.cpp
    audio/CheckRain.cpp
    audio/PlayBank.cpp
    audio/CheckEngine.cpp
    audio/CheckBankAssets.cpp
    audio/CheckTrackSound.cpp
    audio/CheckVoicePool.cpp
    audio/CheckNFS3Engine.cpp
    audio/CheckNFS3Music.cpp
    audio/CheckSkid.cpp
)
target_link_libraries(AudioTool PRIVATE OpenNFSAudio)

add_executable(AssetTool
    assets/Main.cpp
    assets/CheckNFS2Track.cpp
    assets/CheckTrackEffects.cpp
    assets/CheckNFS4Car.cpp
)
target_link_libraries(AssetTool PRIVATE LibOpenNFS)

add_executable(RenderTool
    render/Main.cpp
    render/CaptureClouds.cpp
    render/CaptureCountdown.cpp
    render/CaptureWeather.cpp
    render/CaptureMenu.cpp
    render/CaptureTrackModel.cpp
    render/CaptureSkids.cpp
    render/CaptureHUD.cpp
)
target_link_libraries(RenderTool PRIVATE OpenNFSRuntime)

add_executable(NFS3DriveProbe nfs3/DriveProbe.cpp)
target_link_libraries(NFS3DriveProbe PRIVATE NFS3Handling LibOpenNFS)
add_executable(NFS4DriveProbe nfs4/DriveProbe.cpp)
target_link_libraries(NFS4DriveProbe PRIVATE NFS4Handling LibOpenNFS)
add_executable(NFS4RoadProbe nfs4/RoadProbe.cpp)
target_link_libraries(NFS4RoadProbe PRIVATE NFS4Handling LibOpenNFS)

add_executable(RaceSceneProbe
    scene/Main.cpp scene/SceneContext.cpp scene/MenuScenarios.cpp
    scene/SessionScenarios.cpp scene/RenderScenario.cpp scene/TrackScenarios.cpp
    scene/FinishScenario.cpp scene/DrivingScenarios.cpp scene/TrackEffects.cpp scene/SkidCacheScenario.cpp
)
target_link_libraries(RaceSceneProbe PRIVATE OpenNFSRuntime)

add_executable(NFS3RaceFieldProbe NFS3RaceFieldProbe.cpp)
target_link_libraries(NFS3RaceFieldProbe PRIVATE OpenNFSRuntime)

foreach(tool AudioTool AssetTool RenderTool RaceSceneProbe)
    add_test(NAME ${tool}Help COMMAND ${tool} --help)
    set_tests_properties(${tool}Help PROPERTIES LABELS tools)
endforeach()
