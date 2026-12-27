cmake_minimum_required(VERSION 3.20)
project(sideline C OBJC)
set(CMAKE_BUILD_TYPE Release)
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0)
set(LAME ${CMAKE_SOURCE_DIR}/lame/mac)   # made by tools/build_lame.sh
set(SDL ${CMAKE_SOURCE_DIR}/sdl/mac)    # made by tools/build_sdl.sh
file(GLOB GEN gen/gen_*.c)
set_source_files_properties(${GEN} PROPERTIES COMPILE_FLAGS "-O1 -w -fno-strict-aliasing")
set_source_files_properties(src/main.m PROPERTIES COMPILE_FLAGS -fobjc-arc)
add_executable(sideline ${GEN} src/rt.c src/wide.c src/rumble.c src/video.c src/import.c src/setup.c src/buttons.c src/audio.m src/main.m)
target_compile_options(sideline PRIVATE -O2 -w -fno-strict-aliasing -fwrapv -fobjc-arc-exceptions -g1)
target_include_directories(sideline PRIVATE src ${SDL}/include/SDL2 ${LAME}/include)
target_link_libraries(sideline ${SDL}/lib/libSDL2.a ${LAME}/lib/libmp3lame.a "-framework Cocoa" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreVideo" "-framework IOKit"
  "-framework ForceFeedback" "-framework Carbon" "-framework AVFoundation" "-weak_framework GameController" "-weak_framework Metal" "-weak_framework QuartzCore" "-weak_framework CoreHaptics")
