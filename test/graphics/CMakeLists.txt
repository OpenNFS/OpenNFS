# Renderer classes use ../shaders. Give graphics tests a build-local runtime
# directory with a tracked copy of the shaders, independent of installed assets.
file(GLOB_RECURSE graphics_shaders CONFIGURE_DEPENDS RELATIVE "${PROJECT_SOURCE_DIR}/shaders"
    "${PROJECT_SOURCE_DIR}/shaders/*.vert" "${PROJECT_SOURCE_DIR}/shaders/*.frag"
    "${PROJECT_SOURCE_DIR}/shaders/*.geom" "${PROJECT_SOURCE_DIR}/shaders/*.h")
foreach(shader IN LISTS graphics_shaders)
    configure_file("${PROJECT_SOURCE_DIR}/shaders/${shader}" "shaders/${shader}" COPYONLY)
endforeach()
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/runtime")

add_executable(VehicleLampTests
    VehicleLampTests.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/Shaders/ShaderSet.cpp
)
target_link_libraries(VehicleLampTests PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
target_compile_definitions(VehicleLampTests PRIVATE ONFS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME VehicleLampTests COMMAND VehicleLampTests)
set_tests_properties(VehicleLampTests PROPERTIES LABELS graphics RUN_SERIAL TRUE TIMEOUT 60)

add_executable(NightLightingTests
    NightLightingTests.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/Shaders/ShaderSet.cpp
)
target_link_libraries(NightLightingTests PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
target_compile_definitions(NightLightingTests PRIVATE ONFS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME NightLightingTests COMMAND NightLightingTests)
set_tests_properties(NightLightingTests PROPERTIES LABELS graphics RUN_SERIAL TRUE TIMEOUT 60)

add_executable(FogRenderTests
    FogRenderTests.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/Shaders/ShaderSet.cpp
)
target_link_libraries(FogRenderTests PRIVATE LibOpenNFS libglew_static glfw g3log ${OPENGL_LIBRARIES})
target_compile_definitions(FogRenderTests PRIVATE ONFS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME FogRenderTests COMMAND FogRenderTests)
set_tests_properties(FogRenderTests PROPERTIES LABELS graphics RUN_SERIAL TRUE TIMEOUT 60)

add_executable(SkyFogRenderTests
    SkyFogRenderTests.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/TrackSkyRenderer.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/Shaders/BaseShader.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/Shaders/ShaderSet.cpp
)
target_link_libraries(SkyFogRenderTests PRIVATE LibOpenNFS libglew_static glfw g3log LinearMath ${OPENGL_LIBRARIES})
target_compile_definitions(SkyFogRenderTests PRIVATE ONFS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME SkyFogRenderTests COMMAND SkyFogRenderTests)
set_tests_properties(SkyFogRenderTests PROPERTIES LABELS graphics RUN_SERIAL TRUE TIMEOUT 60)

add_executable(TextureArrayTests
    TextureArrayTests.cpp
    ${PROJECT_SOURCE_DIR}/src/Renderer/GLTexture.cpp
    ${PROJECT_SOURCE_DIR}/src/Util/ImageLoader.cpp
)
target_link_libraries(TextureArrayTests PRIVATE LibOpenNFS libglew_static glfw g3log LinearMath ${OPENGL_LIBRARIES})
target_compile_definitions(TextureArrayTests PRIVATE ONFS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME TextureArrayTests COMMAND TextureArrayTests)
set_tests_properties(TextureArrayTests PROPERTIES LABELS graphics RUN_SERIAL TRUE TIMEOUT 60)

set_tests_properties(VehicleLampTests NightLightingTests FogRenderTests SkyFogRenderTests TextureArrayTests
    PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/runtime")
