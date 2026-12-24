# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/RadioV01/*.*)
set(serial_common "${CMAKE_CURRENT_LIST_DIR}/../../../common/serial")

set(radio_requires cspot_component muse_airplay_raop espressif__usb_device_uac)
if(CMAKE_BINARY_DIR MATCHES "/muse_radio_(network_preview|squeezelite)$")
  list(APPEND radio_requires airplay2 sendspin_sink json)
  list(APPEND app_sources "${serial_common}/improv_parser.c" "${serial_common}/serial_settings.c")
endif()

if(CMAKE_BINARY_DIR MATCHES "/muse_radio_squeezelite$")
  list(APPEND radio_requires muse_lms muse_wake sendspin_server esp_http_client mbedtls muse_noise_c espressif__esp_audio_codec)
endif()
idf_component_register(
  SRCS ${app_sources}
  INCLUDE_DIRS "."
  PRIV_INCLUDE_DIRS "${serial_common}"
  REQUIRES ${radio_requires}
  PRIV_REQUIRES lwip
)

if(TARGET generate_proto_sources)
  add_dependencies(${COMPONENT_LIB} generate_proto_sources)
endif()

target_compile_options(${COMPONENT_LIB} PRIVATE -fexceptions)
