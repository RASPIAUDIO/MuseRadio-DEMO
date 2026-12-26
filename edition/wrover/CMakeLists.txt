cmake_minimum_required(VERSION 3.16)
# Reconfigure when the application source list changes in the staging tree.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "libogg compatibility")
foreach(item airplay2 muse_noise_c sendspin_lib sendspin_sink sendspin_server sendspin_server/third_party/micro-resampler muse_lms)
    list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/${item}")
endforeach()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(muse_wrover_lab)
