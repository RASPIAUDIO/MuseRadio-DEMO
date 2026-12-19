idf_component_register(SRCS "wake.cpp" INCLUDE_DIRS "." PRIV_REQUIRES esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3)
set(hashes
  0689abe1912a95a3318a0d8cb2e67bad0cbcfe3e24dd6e050c75debddfb6f891
  c2a9b6ed51182db72e014781d5a4ece1929dc232a40b5b4be384f0295f0e1571
  21a7976add39ee24ec96c63d96b7aaa18e24d1d9824b963e451da8feb4b78b77
  020ef80d522cb09169a866f3aeeb58f2ad4045461937e78e8c806df29ff61eea)
foreach(name IN ITEMS okay_nabu hey_mycroft hey_jarvis stop)
  set(src "${CMAKE_CURRENT_LIST_DIR}/${name}.tflite")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${src}")
  list(POP_FRONT hashes expected)
  file(SHA256 "${src}" actual)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Unexpected microWakeWord model ${name}")
  endif()
  file(READ "${src}" data HEX)
  string(REGEX REPLACE "(..)" "0x\\1," data "${data}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/${name}.inc" "${data}")
endforeach()
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
