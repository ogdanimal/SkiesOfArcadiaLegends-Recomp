cmake_minimum_required(VERSION 3.16)
project(skies_standalone_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

set(STANDALONE_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../src")
set(GXRUNTIME_INC "${CMAKE_CURRENT_SOURCE_DIR}/../../lib/ModernGekko/vendor/dolphin/GXRuntime/include")

add_executable(test_settings
  test_settings.cpp
  "${STANDALONE_SRC}/settings.cpp"
)
target_include_directories(test_settings PRIVATE "${STANDALONE_SRC}" "${GXRUNTIME_INC}")
add_test(NAME settings COMMAND test_settings)

add_executable(test_texture_pack_file
  test_texture_pack_file.cpp
)
target_include_directories(test_texture_pack_file PRIVATE "${STANDALONE_SRC}")
add_test(NAME texture_pack_file COMMAND test_texture_pack_file)
