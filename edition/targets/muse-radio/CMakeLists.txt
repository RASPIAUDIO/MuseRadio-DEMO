cmake_minimum_required(VERSION 3.16.0)
if(CMAKE_BINARY_DIR MATCHES "/muse_radio_(network_preview|squeezelite)$")
  list(APPEND EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/airplay2"
    "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/muse_noise_c"
    "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/sendspin_lib"
    "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/sendspin_sink")
  set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.network-preview.defaults")
endif()
if(CMAKE_BINARY_DIR MATCHES "/muse_radio_squeezelite$")
  list(APPEND SDKCONFIG_DEFAULTS "sdkconfig.squeezelite.defaults")
  list(APPEND EXTRA_COMPONENT_DIRS
    "network_audio_components/sendspin_server"
    "network_audio_components/sendspin_server/third_party/micro-resampler")
  list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/muse_lms" "${CMAKE_CURRENT_SOURCE_DIR}/network_audio_components/muse_wake")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(MuseRadio-DEMO)
