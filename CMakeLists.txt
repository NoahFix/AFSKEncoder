cmake_minimum_required(VERSION 3.12)
project(Goertzel)
set(CMAKE_CXX_STANDARD 20)

find_path(SND_INCLUDE_DIR sndfile.h PATHS /opt/homebrew/include)
find_library(SND_LIBRARY libsndfile PATHS /opt/homebrew/lib)

include_directories(${SND_INCLUDE_DIR})
include_directories(/opt/homebrew/Cellar/fftw/3.3.10_2/include)
include_directories(/opt/homebrew/Cellar/liquid-dsp/1.7.0/include)

add_executable(Goertzel main.cpp
)
target_link_libraries(Goertzel
        /opt/homebrew/Cellar/libsndfile/1.2.2_1/lib/libsndfile.dylib
        /opt/homebrew/Cellar/fftw/3.3.10_2/lib/libfftw3f.a
        /opt/homebrew/Cellar/liquid-dsp/1.7.0/lib/libliquid.ar
        /opt/homebrew/Cellar/portaudio/19.7.0/lib/libportaudio.dylib
)
