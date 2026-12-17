if(NOT CMAKE_BINARY_DIR MATCHES "muse_radio_airplay_poc|muse_radio_usb_display_poc|muse_radio_radio_and_more|muse_radio_(network_preview|squeezelite)")
  idf_component_register(SRCS "airplay_dummy.c" INCLUDE_DIRS ".")
  return()
endif()

set(ALAC_DIR "${CMAKE_SOURCE_DIR}/third_party/cspot/cspot/bell/external/alac/codec")

idf_component_register(
  SRCS
    "raop.c"
    "rtp.c"
    "util.c"
    "dmap_parser.c"
    "log_util.c"
    "alac_wrapper.cpp"
    "${ALAC_DIR}/ALACDecoder.cpp"
    "${ALAC_DIR}/ALACBitUtilities.c"
    "${ALAC_DIR}/ag_dec.c"
    "${ALAC_DIR}/dp_dec.c"
    "${ALAC_DIR}/matrix_dec.c"
    "${ALAC_DIR}/EndianPortable.c"
  INCLUDE_DIRS
    "."
    "${ALAC_DIR}"
  PRIV_REQUIRES
    espressif__mdns
    mbedtls
    esp_netif
    esp_timer
    lwip
    pthread
)

target_compile_options(${COMPONENT_LIB} PRIVATE
  -Wno-multichar
  -Wno-unused-variable
  -Wno-unused-function
  -Wno-missing-field-initializers
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
  MBEDTLS_CONFIG_FILE=\"mbedtls/esp_config.h\"
)

target_include_directories(${COMPONENT_LIB} PRIVATE
  "$ENV{IDF_PATH}/components/esp_event/include"
  "$ENV{IDF_PATH}/components/esp_netif/include"
  "$ENV{IDF_PATH}/components/esp_timer/include"
  "$ENV{IDF_PATH}/components/mbedtls/port/include"
  "$ENV{IDF_PATH}/components/mbedtls/mbedtls/include"
  "$ENV{IDF_PATH}/components/pthread/include"
  "${CMAKE_SOURCE_DIR}/managed_components/espressif__mdns/include"
)

foreach(dep IN ITEMS espressif__mdns mbedtls esp_netif esp_timer lwip pthread)
  idf_component_get_property(dep_lib ${dep} COMPONENT_LIB)
  target_link_libraries(${COMPONENT_LIB} PRIVATE ${dep_lib})
endforeach()

if(CMAKE_BINARY_DIR MATCHES "/muse_radio_(network_preview|squeezelite)$")
  # The Espressif codec archive used by AirPlay 2 also vendors the Apple
  # decoder. Keep the legacy RAOP decoder's symbols private to that backend.
  set(raop_alac_symbols
    ALACDecoder
    BitBufferAdvance BitBufferByteAlign BitBufferGetPosition BitBufferInit
    BitBufferPeek BitBufferPeekOne BitBufferRead BitBufferReadOne
    BitBufferReadSmall BitBufferReset BitBufferRewind BitBufferUnpackBERSize
    BitBufferWrite
    copyPredictorTo20 copyPredictorTo24 copyPredictorTo24Shift
    copyPredictorTo32 copyPredictorTo32Shift
    dyn_decomp set_ag_params set_standard_ag_params
    Swap16 Swap16BtoN Swap16NtoB Swap24 Swap32 Swap32BtoN Swap32NtoB
    Swap64BtoN Swap64NtoB SwapFloat32BtoN SwapFloat32NtoB
    SwapFloat64BtoN SwapFloat64NtoB
    unmix16 unmix20 unmix24 unmix32 unpc_block
  )
  foreach(symbol IN LISTS raop_alac_symbols)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE "${symbol}=MuseRaop_${symbol}")
  endforeach()
endif()
