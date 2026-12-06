cmake_minimum_required(VERSION 3.21)
project(pixelboy VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(PIXELBOY_BUILD_APP "Build the Qt desktop app" ON)
option(PIXELBOY_BUILD_TESTS "Build unit tests" ON)
set(PIXELBOY_TEST_ROMS "" CACHE PATH "Folder with gb-test-roms and mooneye-test-suite for accuracy tests")

if(MSVC)
  set(PIXELBOY_WARNINGS /W4 /WX /permissive- /utf-8)
  # Qt and GoogleTest templates raise MSVC-only warnings inside their headers; report them without failing the build.
  set(PIXELBOY_UI_WARNINGS /W4 /permissive- /utf-8)
else()
  set(PIXELBOY_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror)
  set(PIXELBOY_UI_WARNINGS ${PIXELBOY_WARNINGS})
endif()

add_library(pixelboy_core STATIC
  src/core/apu.cpp src/core/bus.cpp src/core/cartridge.cpp src/core/cpu.cpp src/core/disasm.cpp
  src/core/gameboy.cpp src/core/io.cpp src/core/png.cpp src/core/ppu.cpp src/core/testrom.cpp)
target_include_directories(pixelboy_core PUBLIC src)
target_compile_options(pixelboy_core PRIVATE ${PIXELBOY_WARNINGS})

add_library(pixelboy_theme STATIC
  src/theme/mcu.cpp src/theme/theme.cpp)
target_include_directories(pixelboy_theme PUBLIC src)
target_compile_options(pixelboy_theme PRIVATE ${PIXELBOY_WARNINGS})

add_executable(pixelboy-cli src/cli/main.cpp)
target_link_libraries(pixelboy-cli PRIVATE pixelboy_core)
target_compile_definitions(pixelboy-cli PRIVATE PIXELBOY_VERSION="${PROJECT_VERSION}")
target_compile_options(pixelboy-cli PRIVATE ${PIXELBOY_WARNINGS})

if(PIXELBOY_BUILD_APP)
  add_subdirectory(src/app)
endif()

if(PIXELBOY_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
