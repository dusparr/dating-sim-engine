cmake_minimum_required(VERSION 3.20)
project(DatingSimEngine LANGUAGES CXX)

if(MSVC)
  add_compile_options(/utf-8)
endif()

enable_testing()
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(SQLite3 3.35 REQUIRED)
find_package(CURL REQUIRED)
find_package(ZLIB 1.2.9 REQUIRED)
add_executable(dating_decode src/native_decode.cpp src/json.cpp)
target_include_directories(dating_decode PRIVATE include)
target_compile_features(dating_decode PRIVATE cxx_std_20)
target_link_libraries(dating_decode PRIVATE OpenSSL::Crypto ZLIB::ZLIB)
add_library(dating_core STATIC src/json.cpp src/tags.cpp src/package.cpp src/content.cpp src/world.cpp
    src/script_value.cpp src/script.cpp src/runtime.cpp src/life_content.cpp src/life.cpp src/vault.cpp src/vault_windows.cpp src/life_save.cpp)
target_compile_features(dating_core PUBLIC cxx_std_20)
target_include_directories(dating_core PUBLIC include)
target_link_libraries(dating_core PUBLIC OpenSSL::Crypto)
if(WIN32)
  target_compile_definitions(dating_core PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(dating_core PRIVATE ntdll)
endif()

add_library(dating_management STATIC src/manager.cpp src/manager_files.cpp src/registry.cpp)
target_link_libraries(dating_management PUBLIC dating_core PRIVATE SQLite::SQLite3 CURL::libcurl)
if(WIN32)
  target_compile_definitions(dating_management PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
add_executable(dating_manager src/native_manager.cpp)
target_link_libraries(dating_manager PRIVATE dating_management)

# Build just the two trusted executables required by the Godot player.
# Tests and standalone tooling remain available through the normal build.
add_custom_target(dating_player DEPENDS dating_manager dating_decode)
add_executable(native_registry_host_test tests/native_registry_host.cpp)
target_link_libraries(native_registry_host_test PRIVATE dating_management)
add_executable(native_save_host_test tests/native_save_host.cpp)
target_link_libraries(native_save_host_test PRIVATE dating_management)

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

# MinGW needs the Unicode CRT entry point for the filesystem-facing CLIs.
if(MINGW)
  foreach(target dating_inspect dating_replay native_game_test dating_manager native_save_host_test native_registry_host_test)
    target_link_options(${target} PRIVATE -municode)
  endforeach()
endif()
