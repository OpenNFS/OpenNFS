add_library(NFS3Handling STATIC
    NFS3VehicleCollision.cpp
    NFS3Simulation.cpp
    NFS3RoadGeometry.cpp
    NFS3RoadResponse.cpp
    NFS3RigidBody.cpp
    NFS3Dynamics.cpp
    NFS3VehicleStep.cpp
    NFS3Handling.cpp
    NFS3TireModel.cpp
    NFS3Powertrain.cpp)
target_include_directories(NFS3Handling PUBLIC "${CMAKE_CURRENT_LIST_DIR}")
target_compile_features(NFS3Handling PUBLIC cxx_std_20)
set_target_properties(NFS3Handling PROPERTIES POSITION_INDEPENDENT_CODE ON)
# NFS3 uses x87 precision-control=24 with round-to-nearest. Do not contract or
# reassociate its arithmetic when compiling the recovered routines for SSE/ARM.
if(MSVC)
    target_compile_options(NFS3Handling PRIVATE /fp:strict)
else()
    target_compile_options(NFS3Handling PRIVATE -fno-fast-math -ffp-contract=off)
endif()
