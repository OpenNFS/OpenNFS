add_library(OpenNFSAudio STATIC AudioOutput.cpp StreamingMusic.cpp NFS4/EnginePlayback.cpp)
target_link_libraries(OpenNFSAudio PUBLIC LibOpenNFS PRIVATE miniaudio)
