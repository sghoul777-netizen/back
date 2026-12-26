cmake_minimum_required(VERSION 3.22)
project(voicefocus C CXX)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(rnnoise
  URL https://github.com/xiph/rnnoise/releases/download/v0.2/rnnoise-0.2.tar.gz
  URL_HASH SHA256=90fce4b00b9ff24c08dbfe31b82ffd43bae383d85c5535676d28b0a2b11c0d37)
FetchContent_MakeAvailable(rnnoise)
set(S ${rnnoise_SOURCE_DIR}/src)
file(GLOB_RECURSE AIDL_SRC ${AIDL_GEN}/src/*.cpp)
add_library(voicefocus SHARED effect.cpp ${AIDL_SRC}
  ${S}/denoise.c ${S}/rnn.c ${S}/pitch.c ${S}/kiss_fft.c ${S}/celt_lpc.c ${S}/nnet.c
  ${S}/nnet_default.c ${S}/parse_lpcnet_weights.c ${S}/rnnoise_data.c ${S}/rnnoise_tables.c)
set_target_properties(voicefocus PROPERTIES OUTPUT_NAME voicefocusaidl)
target_include_directories(voicefocus PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/compat ${AIDL_GEN}/include
  ${rnnoise_SOURCE_DIR}/include ${S})
target_compile_options(voicefocus PRIVATE -O3)
target_compile_definitions(voicefocus PRIVATE BINDER_STABILITY_SUPPORT)
target_link_options(voicefocus PRIVATE -Wl,-z,max-page-size=16384 -Wl,-z,nodelete -Wl,--exclude-libs,ALL)
target_link_libraries(voicefocus ${DF_LIB} binder_ndk log dl m)
