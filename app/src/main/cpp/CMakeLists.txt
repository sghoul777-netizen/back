cmake_minimum_required(VERSION 3.22)
project(voicefocus C CXX)
set(CMAKE_CXX_STANDARD 17)
# RNNoise 0.2 (BSD), downloaded and checksum-verified at build time
include(FetchContent)
FetchContent_Declare(rnnoise
  URL https://github.com/xiph/rnnoise/releases/download/v0.2/rnnoise-0.2.tar.gz
  URL_HASH SHA256=90fce4b00b9ff24c08dbfe31b82ffd43bae383d85c5535676d28b0a2b11c0d37)
FetchContent_MakeAvailable(rnnoise)
set(S ${rnnoise_SOURCE_DIR}/src)
add_library(voicefocus SHARED jni.cpp
  ${S}/denoise.c ${S}/rnn.c ${S}/pitch.c ${S}/kiss_fft.c ${S}/celt_lpc.c ${S}/nnet.c
  ${S}/nnet_default.c ${S}/parse_lpcnet_weights.c ${S}/rnnoise_data.c ${S}/rnnoise_tables.c)
target_include_directories(voicefocus PRIVATE ${rnnoise_SOURCE_DIR}/include ${S} ${CMAKE_CURRENT_SOURCE_DIR}/compat)
target_compile_options(voicefocus PRIVATE -O3)
target_link_options(voicefocus PRIVATE -Wl,-z,max-page-size=16384)
