# Share the protocol, audio buffers, timing and decoders with the S31.
set(fork "${CMAKE_CURRENT_LIST_DIR}/../../../squeezelite-s31")
set(sq "${fork}/components/squeezelite")
set(core slimproto stream buffer decode output output_pack pcm utils flac)
list(TRANSFORM core PREPEND "${sq}/")
list(TRANSFORM core APPEND ".c")
idf_component_register(SRCS ${core} "player.c" "compressed.c"
    INCLUDE_DIRS "." PRIV_INCLUDE_DIRS "${sq}" "${fork}/vendor/flac/include"
    PRIV_REQUIRES esp_wifi esp_timer pthread esp_netif lwip espressif__esp_audio_codec)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    logprint=sl_logprint logtime=sl_logtime _gettime_ms_=sl_gettime_ms
    EMBEDDED LINKALL LOOPBACK NO_FAAD BYTES_PER_FRAME=8 MUSE_LMS CUSTOM_VERSION=muse_beta22)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=maybe-uninitialized)
foreach(option BUILD_PROGRAMS BUILD_EXAMPLES BUILD_DOCS BUILD_TESTING BUILD_CXXLIBS WITH_ASM ENABLE_MULTITHREADING INSTALL_MANPAGES INSTALL_DOCS INSTALL_CMAKE_PACKAGE_MODULE INSTALL_CMAKE_CONFIG_MODULE INSTALL_PKG_CONFIG_MODULE INSTALL_PKGCONFIG_MODULES)
  set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
set(WITH_OGG ON CACHE BOOL "" FORCE)
add_subdirectory("${fork}/vendor/ogg" "${CMAKE_CURRENT_BINARY_DIR}/ogg" EXCLUDE_FROM_ALL)
add_subdirectory("${fork}/vendor/flac" "${CMAKE_CURRENT_BINARY_DIR}/flac" EXCLUDE_FROM_ALL)
# cspot's Tremor ships a different ogg_stream_state ABI. Do not mix its
# symbols with libFLAC's private libogg, even for calls that link successfully.
file(STRINGS "${fork}/vendor/ogg/include/ogg/ogg.h" ogg_decl REGEX "^extern .*ogg[a-z_]+[(]")
foreach(decl IN LISTS ogg_decl)
    string(REGEX MATCH "ogg[a-z_]+[(]" entry "${decl}")
    string(REPLACE "(" "" fn "${entry}")
    target_compile_definitions(ogg PRIVATE "${fn}=sq_${fn}")
    target_compile_definitions(FLAC PRIVATE "${fn}=sq_${fn}")
endforeach()
target_link_libraries(${COMPONENT_LIB} PRIVATE FLAC)
target_compile_options(FLAC PRIVATE -Wno-error=inline)
# esp_audio_codec carries a second FLAC decoder. Its ABI lacks Ogg chaining.
# Isolate the LMS decoder even when an unrelated IDF component changes link order.
file(READ "${fork}/vendor/flac/include/FLAC/stream_decoder.h" api)
string(REGEX MATCHALL "FLAC__(stream_decoder_[a-z0-9_]+|StreamDecoder[A-Za-z]+String)" private_api "${api}")
list(APPEND private_api FLAC_API_SUPPORTS_OGG_FLAC)
list(REMOVE_DUPLICATES private_api)
foreach(sym IN LISTS private_api)
    target_compile_definitions(FLAC PRIVATE "${sym}=sq_${sym}")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE "${sym}=sq_${sym}")
endforeach()
