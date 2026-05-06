add_library(OpenNFSAudio STATIC AudioOutput.cpp StreamingMusic.cpp NFS4/EnginePlayback.cpp NFS4/TrackPlayback.cpp)
target_link_libraries(OpenNFSAudio PUBLIC LibOpenNFS PRIVATE miniaudio)
