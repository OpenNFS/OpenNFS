add_library(OpenNFSAudio STATIC AudioOutput.cpp StreamingMusic.cpp)
target_link_libraries(OpenNFSAudio PUBLIC LibOpenNFS PRIVATE miniaudio)
