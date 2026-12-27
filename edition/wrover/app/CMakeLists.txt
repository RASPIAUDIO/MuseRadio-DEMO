set(app_sources main.cpp Board.cpp Portal.cpp AudioModeController.cpp
    AudioPlaybackMonitor.cpp LmsOgg.cpp MuseEqualizer.cpp MuseGroup.cpp
    MuseMultiroom.cpp NetworkAudioService.cpp improv_parser.c serial_settings.c)
idf_component_register(SRCS ${app_sources} INCLUDE_DIRS "." "../RadioV01" "../network_audio_components/muse_lms"
    REQUIRES airplay2 sendspin_sink sendspin_server muse_lms esp_http_client json mbedtls bblanchon__arduinojson
             espressif__esp_audio_codec espressif__esp-dsp esp_wifi lwip)
target_compile_options(${COMPONENT_LIB} PRIVATE -fexceptions)
