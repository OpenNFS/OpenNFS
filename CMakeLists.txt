cmake_minimum_required(VERSION 3.15)
project(OpenNFS)

# Release archives carry the redistributable MSVC runtime alongside the executable.
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/release-runtime.txt"
        CONTENT "$<JOIN:${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS},\n>\n")
endif()

option(ONFS_BUILD_TOOLS "Build asset, audio and rendering developer tools" OFF)
option(ONFS_BUILD_GRAPHICS_TESTS "Build tests requiring an OpenGL context" OFF)
option(ONFS_BUILD_ORACLE_BRIDGES "Build original-executable comparison bridges" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake" ${CMAKE_MODULE_PATH})

include(CompileGLSLToSPIRV)

#[[Parameter Override]]
if (APPLE OR WIN32)
    set(USE_VULKAN OFF) #[[Avoid Vulkan on Mac until I add MoltenVK support. Windows too until Vulkan SDK on VSTS container]]
endif ()

#[[Static linking broken under Mac OSX (and UNIX too? + MSVC doesnt support this flag)]]
if (NOT (UNIX OR MSVC))
    set(CMAKE_EXE_LINKER_FLAGS ${CMAKE_EXE_LINKER_FLAGS} "-static")
endif ()

if (${DEV})
    MESSAGE(STATUS "CXX Compiler flags are: " ${CMAKE_CXX_FLAGS})
    MESSAGE(STATUS "C Compiler flags are: " ${CMAKE_C_FLAGS})
endif ()

set(OpenGL_GL_PREFERENCE GLVND)
add_definitions(-DIMGUI_IMPL_OPENGL_LOADER_GLEW)

set(IMGUI_SOURCES
        include/imgui/imgui.cpp
        include/imgui/imgui_demo.cpp
        include/imgui/imgui_draw.cpp
        include/imgui/imgui_tables.cpp
        include/imgui/imgui_widgets.cpp
        include/imgui/backends/imgui_impl_glfw.cpp
        include/imgui/backends/imgui_impl_opengl3.cpp
        include/ImGuiColorTextEdit/TextEditor.cpp
        include/implot/implot.cpp
        include/implot/implot_items.cpp)
add_definitions(-DIMGUI_USER_CONFIG="${PROJECT_SOURCE_DIR}/src/Renderer/imgui_config.h")

set(SOURCE_FILES
        ${IMGUI_SOURCES}
        lib/glew-cmake/src/glew.c
        resources/asset/icon.rc
        src/Camera/BaseCamera.cpp
        src/Camera/BaseCamera.cpp
        src/Camera/CarCamera.cpp
        src/Camera/FreeCamera.cpp
        src/Camera/HermiteCamera.cpp
        src/Config.cpp
        src/Input/InputManager.cpp
        src/Loaders/CarLoader.cpp
        src/Loaders/MenuTextLoader.cpp
        src/Loaders/MusicLoader.cpp
        src/Loaders/TrackLoader.cpp
        src/Menu/CarMenuData.cpp
        src/Race/RaceTelemetry.cpp
        src/Renderer/RaceHudRenderer.cpp
        src/Renderer/GfxTextRenderer.cpp
        src/Renderer/WeatherRenderer.cpp
        src/Menu/MenuText.cpp
        src/Physics/AABB.cpp
        src/Physics/AABBTree.cpp
        src/Physics/Car.cpp
        src/Physics/Frustum.cpp
        src/Physics/PhysicsManager.cpp
        src/Physics/RaycastVehicle.cpp
        src/Race/OrbitalManager.cpp
        src/Race/RaceSession.cpp
        src/Audio/RaceAudio.cpp
        src/Camera/RaceCameras.cpp
        src/Race/RacerManager.cpp
        src/Race/OpponentRoster.cpp
        src/Race/SkidMarkSystem.cpp
        src/Race/VehicleParticles.cpp
        src/Race/VehicleParticleSources.cpp
        src/Renderer/VehicleParticleRenderer.cpp
        src/Race/Agents/CarAgent.cpp
        src/Race/Agents/PlayerAgent.cpp
        src/Race/Agents/RacerAgent.cpp
        src/Renderer/BulletDebugDrawer.cpp
        src/Renderer/CarRenderer.cpp
        src/Renderer/DebugRenderer.cpp
        src/Renderer/HermiteCurve.cpp
        src/Renderer/UIRenderer.cpp
        src/Renderer/Renderer.cpp
        src/Renderer/ShadowMapRenderer.cpp
        src/Renderer/SkidMarkRenderer.cpp
        src/Renderer/SkyRenderer.cpp
        src/Renderer/TrackSkyRenderer.cpp
        src/Renderer/GLTexture.cpp
        src/Renderer/TrackRenderer.cpp
        src/Renderer/Text3DRenderer.cpp
        src/Scene/Entity.cpp
        src/Renderer/Models/GLCarModel.cpp
        src/Renderer/Models/GLModel.cpp
        src/Renderer/Models/GLQuad.cpp
        src/Renderer/Models/GLTrackModel.cpp
        src/Renderer/Models/GLBillboardModel.cpp
        src/Scene/Track.cpp
        src/Scene/GlobalLight.cpp
        src/Scene/Spotlight.cpp
        src/Renderer/Shaders/BaseShader.cpp
        src/Renderer/Shaders/BillboardShader.cpp
        src/Renderer/Shaders/BulletShader.cpp
        src/Renderer/Shaders/CarShader.cpp
        src/Renderer/Shaders/DepthShader.cpp
        src/Renderer/Shaders/UITextShader.cpp
        src/Renderer/Shaders/UIShader.cpp
        src/Renderer/Shaders/UIShapeShader.cpp
        src/Renderer/Shaders/UITextShader.cpp
        src/Renderer/Shaders/ShaderSet.cpp
        src/Renderer/Shaders/SkidMarkShader.cpp
        src/Renderer/Shaders/SkydomeShader.cpp
        src/Renderer/Shaders/TrackShader.cpp
        src/Renderer/Shaders/TextBillboardShader.cpp
        src/Util/ImageLoader.cpp
        src/Util/ImageLoader.cpp
        src/Util/Logger.cpp
        src/Util/Utils.cpp
        src/main.cpp
        src/Renderer/MiniMapRenderer.cpp
        src/Renderer/Shaders/MiniMapShader.cpp
        src/UI/UIElement.cpp
        src/UI/UIButton.cpp
        src/UI/UIDropdown.cpp
        src/UI/UIImage.cpp
        src/UI/UIShape.cpp
        src/UI/UITextField.cpp
        src/UI/UIManager.cpp
        src/UI/UIResource.cpp
        src/UI/UIAssets.cpp
        src/UI/UIFont.cpp
        src/UI/UIFontAtlas.cpp
        src/UI/UILayoutLoader.cpp
        src/GameState/GameStateManager.cpp
        src/GameState/MainMenuState.cpp
        src/GameState/RaceState.cpp
        src/GameState/RaceLoadState.cpp
        src/GameState/TrackSelectionState.cpp
        src/GameState/VehicleSelectionState.cpp
        src/Race/VehicleSelection.cpp
        src/Menu/TrackPreviewCache.cpp)

list(REMOVE_ITEM SOURCE_FILES src/main.cpp resources/asset/icon.rc)
list(REMOVE_DUPLICATES SOURCE_FILES)
add_library(OpenNFSRuntime STATIC ${SOURCE_FILES})
add_executable(OpenNFS src/main.cpp resources/asset/icon.rc)
add_subdirectory(src/Physics/NFS3)
add_subdirectory(src/Physics/NFS4)
target_link_libraries(OpenNFSRuntime PUBLIC NFS3Handling NFS4Handling)
target_link_libraries(OpenNFS PRIVATE OpenNFSRuntime)

#[[IMGUI]]
include_directories(include/imgui)

#[[IMPLOT]]
include_directories(include/implot)

#[[JSON/STB/IMGUI/TINYOBJLOADER/ARGPARSE/MAGIC_ENUM]]
include_directories(include)

#[[FREETYPE]]
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "Disable HarfBuzz (used for improving auto-hinting of OpenType fonts).")
set(FT_DISABLE_BROTLI ON CACHE BOOL "Disable support of compressed WOFF2 fonts.")
add_subdirectory(lib/freetype2)
include_directories(lib/freetype2/include)
list(APPEND ONFS_LIBRARIES freetype)

#[[LibOpenNFS]]
add_subdirectory(lib/LibOpenNFS)
include_directories(lib/LibOpenNFS/include)
list(APPEND ONFS_LIBRARIES LibOpenNFS)
add_subdirectory(lib/miniaudio)
add_subdirectory(src/Audio)
list(APPEND ONFS_LIBRARIES OpenNFSAudio)

#[[G3Log]]
set(G3_SHARED_LIB OFF CACHE BOOL "Compile g3log as static library")
set(ADD_FATAL_EXAMPLE OFF CACHE BOOL "Don't bother compiling invalid code in g3log")
set(ADD_G3LOG_UNIT_TEST OFF CACHE BOOL "No need to test a released library")
add_subdirectory(lib/g3log)
list(APPEND ONFS_LIBRARIES g3log)

#[[Bullet Configuration]]
set(USE_MSVC_RUNTIME_LIBRARY_DLL ON CACHE BOOL "" FORCE)
set(BUILD_BULLET2_DEMOS OFF CACHE BOOL "" FORCE)
set(BUILD_CLSOCKET OFF CACHE BOOL "" FORCE)
set(BUILD_CPU_DEMOS OFF CACHE BOOL "" FORCE)
set(BUILD_ENET OFF CACHE BOOL "" FORCE)
set(BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(BUILD_OPENGL3_DEMOS OFF CACHE BOOL "" FORCE)
set(BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(lib/bullet3)
include_directories(lib/bullet3/src)
list(APPEND ONFS_LIBRARIES BulletDynamics BulletCollision LinearMath Bullet3Common)

#[[GLEW Configuration]]
add_subdirectory(lib/glew-cmake)
list(APPEND ONFS_LIBRARIES libglew_static)

#[[GLFW Configuration]]
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
add_subdirectory(lib/glfw)
list(APPEND ONFS_LIBRARIES glfw)

#[[OpenGL Configuration]]
find_package(OpenGL REQUIRED)
include_directories(${OPENGL_INCLUDE_DIRS})
list(APPEND ONFS_LIBRARIES ${OPENGL_LIBRARIES})

#[[Vulkan Configuration]]
if (${USE_VULKAN})
    find_package(Vulkan REQUIRED)
    message("VULKAN FOUND")
    include_directories(${Vulkan_INCLUDE_DIRS})
    list(APPEND ONFS_LIBRARIES ${Vulkan_LIBRARIES})
    CompileGLSLToSpirV(OpenNFS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/vk" "${CMAKE_CURRENT_SOURCE_DIR}/shaders/vk")
    set(VULKAN_SOURCE_FILES src/Renderer/vkRenderer.cpp src/Renderer/vkRenderer.h)
    target_sources(OpenNFS PUBLIC ${VULKAN_SOURCE_FILES})
    add_definitions(-DVULKAN_BUILD)
endif ()

#[[Google Test Framework Configuration]]
set(gtest_force_shared_crt ON CACHE BOOL "Prevent overriding the parent project's compiler/linker setting")
# Build only the Google Test components used by our test targets.
add_subdirectory(lib/googletest EXCLUDE_FROM_ALL)
enable_testing()
add_subdirectory(test/nfs3)
add_subdirectory(test/nfs4)
add_subdirectory(test/sky)
add_subdirectory(test/audio)
add_subdirectory(test/render)
add_subdirectory(test/tools)
include_directories(lib/googletest/googletest/include)
# Add test cpp files
file(GLOB TEST_SRC_FILES ${CMAKE_CURRENT_SOURCE_DIR}/test/*.cpp)

# From list of files we'll create tests test_name.cpp -> test_name
foreach (_test_file ${TEST_SRC_FILES})
    get_filename_component(_test_name ${_test_file} NAME_WE)
    add_executable(${_test_name} ${_test_file})
    target_link_libraries(${_test_name} OpenNFSRuntime gtest gtest_main ${CMAKE_THREAD_LIBS_INIT})
    add_test(${_test_name} ${_test_name})
    set_tests_properties(${_test_name} PROPERTIES TIMEOUT 10)
endforeach ()

#[[Link Up Ting]]
target_link_libraries(OpenNFSRuntime PUBLIC ${ONFS_LIBRARIES})

if(ONFS_BUILD_GRAPHICS_TESTS)
    add_subdirectory(test/graphics)
endif()
if(ONFS_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
