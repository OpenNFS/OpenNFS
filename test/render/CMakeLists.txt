add_executable(VehicleRenderPoseTests VehicleRenderPoseTests.cpp)
add_executable(PreferencesTests PreferencesTests.cpp)
add_executable(CircuitTimingTests CircuitTimingTests.cpp)
add_test(NAME CircuitTimingTests COMMAND CircuitTimingTests)
target_include_directories(PreferencesTests PRIVATE ../../include ../../lib/LibOpenNFS)
target_link_libraries(PreferencesTests PRIVATE LibOpenNFS)
add_test(NAME PreferencesTests COMMAND PreferencesTests)
add_executable(VehicleParticleTests VehicleParticleTests.cpp ../../src/Race/VehicleParticles.cpp)
target_link_libraries(VehicleParticleTests PRIVATE LibOpenNFS)
add_test(NAME VehicleParticleTests COMMAND VehicleParticleTests)
add_executable(VehiclePlacementTests VehiclePlacementTests.cpp)
target_link_libraries(VehiclePlacementTests PRIVATE BulletCollision LinearMath)
add_test(NAME VehiclePlacementTests COMMAND VehiclePlacementTests)
add_executable(VehicleLightTests VehicleLightTests.cpp)
target_link_libraries(VehicleLightTests PRIVATE LibOpenNFS)
add_test(NAME VehicleLightTests COMMAND VehicleLightTests)
add_executable(NFS2PerformanceTests NFS2PerformanceTests.cpp)
target_link_libraries(NFS2PerformanceTests PRIVATE LibOpenNFS)
add_test(NAME NFS2PerformanceTests COMMAND NFS2PerformanceTests)
add_executable(VehicleLampProbe ../../tools/VehicleLampProbe.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(VehicleLampProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
add_executable(CloudRenderProbe ../../tools/CloudRenderProbe.cpp
    ../../src/Renderer/TrackSkyRenderer.cpp
    ../../src/Renderer/Shaders/BaseShader.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(CloudRenderProbe PRIVATE LibOpenNFS libglew_static glfw g3log LinearMath ${OPENGL_LIBRARIES})
add_executable(SkyFogRenderProbe ../../tools/SkyFogRenderProbe.cpp
    ../../src/Renderer/TrackSkyRenderer.cpp
    ../../src/Renderer/Shaders/BaseShader.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(SkyFogRenderProbe PRIVATE LibOpenNFS libglew_static glfw g3log LinearMath ${OPENGL_LIBRARIES})
target_link_libraries(VehicleRenderPoseTests PRIVATE LinearMath)
add_test(NAME VehicleRenderPoseTests COMMAND VehicleRenderPoseTests)
add_executable(HudLayoutTests HudLayoutTests.cpp)
target_link_libraries(HudLayoutTests PRIVATE LibOpenNFS)
add_test(NAME HudLayoutTests COMMAND HudLayoutTests)
add_library(HudGaugeBridge SHARED HudGaugeBridge.cpp)
add_executable(HudGaugeTests HudGaugeTests.cpp)
add_test(NAME HudGaugeTests COMMAND HudGaugeTests)
add_library(CanPlaybackBridge SHARED CanPlaybackBridge.cpp)
add_executable(CanPlaybackTests CanPlaybackTests.cpp)
add_test(NAME CanPlaybackTests COMMAND CanPlaybackTests)
add_executable(CanSelectionTests CanSelectionTests.cpp)
add_test(NAME CanSelectionTests COMMAND CanSelectionTests)
add_executable(CanViewTests CanViewTests.cpp)
target_link_libraries(CanViewTests PRIVATE LibOpenNFS)
add_test(NAME CanViewTests COMMAND CanViewTests)
add_executable(GfxFontTests GfxFontTests.cpp)
target_link_libraries(GfxFontTests PRIVATE LibOpenNFS)
add_test(NAME GfxFontTests COMMAND GfxFontTests)
add_library(GfxMeshBridge SHARED GfxMeshBridge.cpp)
target_link_libraries(GfxMeshBridge PRIVATE LibOpenNFS)
add_executable(CountdownRenderProbe ../../tools/CountdownRenderProbe.cpp
    ../../src/Renderer/GfxTextRenderer.cpp ../../src/Renderer/Shaders/ShaderSet.cpp
    ../../include/imgui/imgui.cpp ../../include/imgui/imgui_draw.cpp
    ../../include/imgui/imgui_tables.cpp ../../include/imgui/imgui_widgets.cpp)
target_link_libraries(CountdownRenderProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
add_library(RaceStartBridge SHARED RaceStartBridge.cpp)
add_library(CountdownPresentationBridge SHARED CountdownPresentationBridge.cpp)
add_executable(CountdownPresentationTests CountdownPresentationTests.cpp)
add_test(NAME CountdownPresentationTests COMMAND CountdownPresentationTests)
add_executable(RaceStartTests RaceStartTests.cpp)
add_test(NAME RaceStartTests COMMAND RaceStartTests)
add_executable(RaceStartSequenceTests RaceStartSequenceTests.cpp)
add_test(NAME RaceStartSequenceTests COMMAND RaceStartSequenceTests)
if(MSVC)
    target_compile_options(CanPlaybackBridge PRIVATE /fp:strict)
else()
    target_compile_options(CanPlaybackBridge PRIVATE -fno-fast-math -ffp-contract=off)
endif()

add_executable(WeatherDensityTests WeatherDensityTests.cpp)
target_link_libraries(WeatherDensityTests PRIVATE NFS3Handling)
add_test(NAME WeatherDensityTests COMMAND WeatherDensityTests)
add_executable(WeatherRenderProbe ../../tools/WeatherRenderProbe.cpp
    ../../src/Renderer/WeatherRenderer.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(WeatherRenderProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
add_executable(NightLightingProbe ../../tools/NightLightingProbe.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(NightLightingProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
add_executable(FogRenderProbe ../../tools/FogRenderProbe.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(FogRenderProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
add_executable(TextureArrayProbe ../../tools/TextureArrayProbe.cpp
    ../../src/Renderer/GLTexture.cpp ../../src/Util/ImageLoader.cpp)
target_link_libraries(TextureArrayProbe PRIVATE LibOpenNFS libglew_static glfw g3log LinearMath ${OPENGL_LIBRARIES})
add_executable(VehiclePerformanceTests VehiclePerformanceTests.cpp)
target_link_libraries(VehiclePerformanceTests PRIVATE LibOpenNFS)
add_test(NAME VehiclePerformanceTests COMMAND VehiclePerformanceTests)
add_executable(PerformanceMenuProbe ../../tools/PerformanceMenuProbe.cpp
    ../../src/UI/UIAssets.cpp ../../src/UI/UIFont.cpp ../../src/UI/UIFontAtlas.cpp
    ../../src/UI/UIResource.cpp ../../src/UI/UIElement.cpp ../../src/UI/UIButton.cpp
    ../../src/UI/UIDropdown.cpp ../../src/UI/UIImage.cpp ../../src/UI/UIShape.cpp
    ../../src/UI/UITextField.cpp ../../src/UI/UILayoutLoader.cpp ../../src/UI/UIManager.cpp
    ../../src/Renderer/UIRenderer.cpp ../../src/Renderer/Shaders/UIShader.cpp
    ../../src/Renderer/Shaders/UITextShader.cpp ../../src/Renderer/Shaders/UIShapeShader.cpp
    ../../src/Renderer/Shaders/BaseShader.cpp ../../src/Renderer/Shaders/ShaderSet.cpp
    ../../src/Util/ImageLoader.cpp)
target_link_libraries(PerformanceMenuProbe PRIVATE LibOpenNFS libglew_static glfw g3log freetype LinearMath ${OPENGL_LIBRARIES})
add_executable(TrackModelProbe ../../tools/TrackModelProbe.cpp ../../src/Util/ImageLoader.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(TrackModelProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
add_library(SkidMarkBridge SHARED SkidMarkBridge.cpp)
target_link_libraries(SkidMarkBridge PRIVATE LibOpenNFS)
add_executable(SkidMarkTests SkidMarkTests.cpp)
target_link_libraries(SkidMarkTests PRIVATE LibOpenNFS)
add_test(NAME SkidMarkTests COMMAND SkidMarkTests)
add_executable(SkidMarkRenderProbe ../../tools/SkidMarkRenderProbe.cpp
    ../../src/Physics/AABB.cpp ../../src/Physics/Frustum.cpp
    ../../src/Renderer/SkidMarkRenderer.cpp ../../src/Renderer/Shaders/SkidMarkShader.cpp
    ../../src/Renderer/Shaders/BaseShader.cpp ../../src/Renderer/Shaders/ShaderSet.cpp)
target_link_libraries(SkidMarkRenderProbe PRIVATE LibOpenNFS libglew_static glfw g3log LinearMath ${OPENGL_LIBRARIES})
if(MSVC)
    target_compile_options(SkidMarkBridge PRIVATE /fp:strict)
else()
    target_compile_options(SkidMarkBridge PRIVATE -fno-fast-math -ffp-contract=off)
endif()

add_executable(BulletDrivetrainTests BulletDrivetrainTests.cpp)
target_link_libraries(BulletDrivetrainTests PRIVATE LibOpenNFS BulletDynamics BulletCollision LinearMath)
add_test(NAME BulletDrivetrainTests COMMAND BulletDrivetrainTests)

add_executable(RaceHudProbe ../../tools/RaceHudProbe.cpp ../../src/Renderer/RaceHudRenderer.cpp
    ../../include/imgui/imgui.cpp ../../include/imgui/imgui_draw.cpp
    ../../include/imgui/imgui_tables.cpp ../../include/imgui/imgui_widgets.cpp
    ../../include/imgui/backends/imgui_impl_opengl3.cpp)
target_link_libraries(RaceHudProbe PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})

add_executable(RearViewTests RearViewTests.cpp)
target_link_libraries(RearViewTests PRIVATE LibOpenNFS)
add_test(NAME RearViewTests COMMAND RearViewTests)

add_executable(BitmapFontTests ../ui/bitmap_font_test.cpp)
target_link_libraries(BitmapFontTests PRIVATE LibOpenNFS)
add_test(NAME BitmapFontTests COMMAND BitmapFontTests)

add_executable(SliderTests ../ui/slider_test.cpp ../../src/UI/UIElement.cpp)
target_link_libraries(SliderTests PRIVATE glm)
add_test(NAME SliderTests COMMAND SliderTests)

add_executable(DropdownTests ../ui/dropdown_test.cpp ../../src/UI/UIDropdown.cpp ../../src/UI/UIElement.cpp)
target_link_libraries(DropdownTests PRIVATE glm libglew_static)
add_test(NAME DropdownTests COMMAND DropdownTests)
add_executable(MenuTextTests MenuTextTests.cpp)
target_link_libraries(MenuTextTests PRIVATE LibOpenNFS)
add_test(NAME MenuTextTests COMMAND MenuTextTests)

add_executable(RecoveryPolicyTests RecoveryPolicyTests.cpp)
add_test(NAME RecoveryPolicyTests COMMAND RecoveryPolicyTests)
add_executable(RoadLocationTests RoadLocationTests.cpp)
target_link_libraries(RoadLocationTests PRIVATE LibOpenNFS)
add_test(NAME RoadLocationTests COMMAND RoadLocationTests)

add_executable(CameraBlendTests CameraBlendTests.cpp)
target_link_libraries(CameraBlendTests PRIVATE LibOpenNFS)
add_test(NAME CameraBlendTests COMMAND CameraBlendTests)
add_executable(DrivingViewTests DrivingViewTests.cpp)
target_link_libraries(DrivingViewTests PRIVATE glm)
add_test(NAME DrivingViewTests COMMAND DrivingViewTests)

add_executable(TrackEffectsProbe ../../tools/TrackEffectsProbe.cpp)
target_link_libraries(TrackEffectsProbe PRIVATE LibOpenNFS)
add_executable(NFS4CarGeometryProbe ../../tools/NFS4CarGeometryProbe.cpp)
target_link_libraries(NFS4CarGeometryProbe PRIVATE LibOpenNFS)

add_executable(RaceFieldTests RaceFieldTests.cpp)
add_test(NAME RaceFieldTests COMMAND RaceFieldTests)

add_executable(DriverPolicyTests DriverPolicyTests.cpp)
target_link_libraries(DriverPolicyTests PRIVATE LibOpenNFS)
add_test(NAME DriverPolicyTests COMMAND DriverPolicyTests)
add_executable(StartingGridTests StartingGridTests.cpp)
target_link_libraries(StartingGridTests PRIVATE LibOpenNFS)
target_compile_definitions(StartingGridTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
add_test(NAME StartingGridTests COMMAND StartingGridTests)
target_compile_definitions(DriverPolicyTests PRIVATE GLM_ENABLE_EXPERIMENTAL)
