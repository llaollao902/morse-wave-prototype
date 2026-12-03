cmake_minimum_required(VERSION 3.16)
project(MorseWave VERSION 1.0 LANGUAGES C)

# The assembly is x86-64 only.  Refuse 32-bit toolchains with a clear message.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR
    "MorseWave needs a 64-bit (x86-64) compiler, but '${CMAKE_C_COMPILER}' is 32-bit.\n"
    "On Windows use the 'MSYS2 MINGW64' shell with mingw-w64-x86_64-gcc (see README).\n"
    "Check with:  gcc -dumpmachine   (must print x86_64-w64-mingw32)\n"
    "Then delete the build folder and configure again.")
endif()
if(WIN32)
  set(CMAKE_ASM_NASM_OBJECT_FORMAT win64)
endif()
enable_language(ASM_NASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# The .asm files %include "mw_abi.inc".  Copy it next to the objects instead of
# passing -I<dir> (which breaks when the project path contains spaces).
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/asm/common/mw_abi.inc DESTINATION ${CMAKE_BINARY_DIR})
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/asm/common/mw_abi.inc)

# ---- PortAudio (microphone + speaker).  Without it only WAV-file features work.
option(MORSEWAVE_USE_PORTAUDIO "Enable live speaker/microphone support" ON)
set(MW_PA_TARGET "")
if(MORSEWAVE_USE_PORTAUDIO)
  find_package(portaudio CONFIG QUIET)                    # vcpkg / installed CMake config
  if(TARGET portaudio)
    set(MW_PA_TARGET portaudio)
  elseif(TARGET portaudio_static)
    set(MW_PA_TARGET portaudio_static)
  else()
    find_package(PkgConfig QUIET)                          # MSYS2, Linux, Homebrew
    if(PkgConfig_FOUND)
      pkg_check_modules(PORTAUDIO QUIET IMPORTED_TARGET portaudio-2.0)
      if(TARGET PkgConfig::PORTAUDIO)
        set(MW_PA_TARGET PkgConfig::PORTAUDIO)
      endif()
    endif()
  endif()
  if(NOT MW_PA_TARGET)
    find_path(PORTAUDIO_INCLUDE_DIR portaudio.h HINTS ${PORTAUDIO_ROOT} PATH_SUFFIXES include)
    find_library(PORTAUDIO_LIBRARY NAMES portaudio portaudio_x64 libportaudio
                 HINTS ${PORTAUDIO_ROOT} PATH_SUFFIXES lib)
    if(PORTAUDIO_INCLUDE_DIR AND PORTAUDIO_LIBRARY)
      add_library(mw_portaudio_manual UNKNOWN IMPORTED)
      set_target_properties(mw_portaudio_manual PROPERTIES
        IMPORTED_LOCATION "${PORTAUDIO_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${PORTAUDIO_INCLUDE_DIR}")
      set(MW_PA_TARGET mw_portaudio_manual)
    endif()
  endif()
endif()
if(MW_PA_TARGET)
  message(STATUS "MorseWave: PortAudio found -> live audio enabled (${MW_PA_TARGET})")
else()
  message(WARNING "MorseWave: PortAudio NOT found. The program will build, but the microphone "
                  "and speaker will not work (WAV-file features still do). Install PortAudio and "
                  "re-run CMake (see README.md, section 'Windows setup').")
endif()

# ---- assembly library (kept separate so C/PortAudio flags never reach NASM) ---
add_library(morsewave_asm STATIC
  asm/common/morse_table.asm
  asm/encoder/synth.asm
  asm/encoder/text.asm
  asm/encoder/timeline.asm
  asm/encoder/wavhdr.asm
  asm/decoder/detect.asm
  asm/decoder/letters.asm
  asm/decoder/bits.asm)

# ---- core library -----------------------------------------------------------
add_library(morsewave_core STATIC
  c/common/common.c
  c/common/morse.c
  c/encoder/encoder.c
  c/decoder/decoder.c
  c/common/wav.c
  c/ui/terminal.c
  c/audio/keyboard.c
  c/audio/audio_output.c
  c/audio/audio_input.c)
target_link_libraries(morsewave_core PUBLIC morsewave_asm)
target_include_directories(morsewave_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(NOT MSVC)
  target_compile_options(morsewave_core PRIVATE -Wall -Wextra -Wpedantic)
  target_link_libraries(morsewave_core PUBLIC m)
endif()
if(WIN32)
  target_link_libraries(morsewave_core PUBLIC winmm)      # timeBeginPeriod (1 ms key timing)
endif()
if(MW_PA_TARGET)
  target_link_libraries(morsewave_core PUBLIC ${MW_PA_TARGET})
  target_compile_definitions(morsewave_core PUBLIC MW_HAVE_PORTAUDIO=1)
endif()

# ---- the program: one executable with a main menu ----------------------------
add_executable(morsewave c/ui/main.c c/ui/ui.c c/ui/ui_encoder.c c/ui/ui_decoder.c c/ui/ui_chart.c c/ui/settings.c)
target_link_libraries(morsewave PRIVATE morsewave_core)
if(NOT MSVC)
  target_compile_options(morsewave PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---- tests --------------------------------------------------------------------
enable_testing()
add_library(mw_test_abi STATIC tests/abi_probe.asm)
foreach(t morse asm modules encoder decoder keying)
  add_executable(test_${t} tests/test_${t}.c)
  target_link_libraries(test_${t} PRIVATE morsewave_core mw_test_abi)
  target_include_directories(test_${t} PRIVATE tests)
  if(NOT MSVC)
    target_compile_options(test_${t} PRIVATE -Wall -Wextra)
  endif()
  if(UNIX AND NOT APPLE AND t STREQUAL "modules")
    target_link_libraries(test_${t} PRIVATE pthread)
  endif()
  add_test(NAME ${t} COMMAND test_${t})
endforeach()
