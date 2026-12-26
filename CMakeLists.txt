cmake_minimum_required(VERSION 3.20)
project(DatingSimEngine LANGUAGES CXX)

if(MSVC)
  add_compile_options(/utf-8)
endif()

enable_testing()
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
add_library(dating_core STATIC src/json.cpp src/tags.cpp src/package.cpp src/content.cpp src/world.cpp
    src/script_value.cpp src/script.cpp src/runtime.cpp src/life_content.cpp src/life.cpp src/vault.cpp src/life_save.cpp)
target_compile_features(dating_core PUBLIC cxx_std_20)
target_include_directories(dating_core PUBLIC include)
target_link_libraries(dating_core PUBLIC OpenSSL::Crypto)

add_executable(dating_inspect src/native_inspect.cpp)
target_link_libraries(dating_inspect PRIVATE dating_core)

add_executable(native_core_test tests/native_core.cpp)
target_link_libraries(native_core_test PRIVATE dating_core)
add_test(NAME native_core COMMAND native_core_test)

add_executable(discovery_test tests/discovery.cpp)
target_compile_features(discovery_test PRIVATE cxx_std_20)
target_include_directories(discovery_test PRIVATE include)
add_test(NAME discovery COMMAND discovery_test)

add_executable(dating_replay src/native_replay.cpp)
target_link_libraries(dating_replay PRIVATE dating_core)

add_executable(native_game_test tests/native_game.cpp)
target_link_libraries(native_game_test PRIVATE dating_core)
add_test(NAME native_game COMMAND native_game_test)

add_executable(native_script_driver tests/native_script_driver.cpp)
target_link_libraries(native_script_driver PRIVATE dating_core)
