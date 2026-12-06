# SPDX-License-Identifier: GPL-3.0-or-later
# The receiver's session code against a real KRdp: built on Linux against the static core that
# Tools/build_core.sh host made in FH_CORE_BUILD, so one core serves every receiver revision.
# The archives are named directly: a static install's FreeRDP-Client package names the target
# rdpsnd-common, which it does not install, so find_package cannot load it.
cmake_minimum_required(VERSION 3.28)
project(FlatHeadsetRig LANGUAGES C CXX)
# The app ships optimised; a rig row measures the session code as it ships. Without a build type the session was compiled
# at -O0, and a per-pixel loop on FreeRDP's thread looked like the app's limit (row 1034, continuation 8).
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(FH_CORE_BUILD "" CACHE PATH "The build root given to build_core.sh host")
set(prefix "${FH_CORE_BUILD}/install")
set(sound "${FH_CORE_BUILD}/freerdp/freerdp/channels/rdpsnd/common/librdpsnd-common.a")
if(NOT EXISTS "${prefix}/lib/libfreerdp3.a" OR NOT EXISTS "${sound}")
  message(FATAL_ERROR "FH_CORE_BUILD must name build_core.sh host's build root")
endif()
find_package(Threads REQUIRED)
find_package(ICU REQUIRED COMPONENTS uc i18n io data)
file(GLOB rig_session_sources CONFIGURE_DEPENDS ../../Session/*.cpp)
add_executable(rig-session RigSession.cpp ${rig_session_sources} ../../Pairing/Pairing.cpp)
target_compile_features(rig-session PRIVATE cxx_std_17)
# The app builds the session code as C++17; GCC 16 defaults to a newer standard, in which
# std::atomic_load on a shared_ptr is deprecated, so the standard is named exactly.
set_target_properties(rig-session PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options(rig-session PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
# Linux has no VideoToolbox: the rig decodes HEVC with FFmpeg's software decoder, which the app never builds.
target_compile_definitions(rig-session PRIVATE FH_HEVC_SOFTWARE_FOR_TESTS)
target_include_directories(rig-session SYSTEM PRIVATE "${prefix}/include" "${prefix}/include/freerdp3" "${prefix}/include/winpr3")
target_link_libraries(rig-session PRIVATE -Wl,--start-group
  "${prefix}/lib/libfreerdp-client3.a" "${sound}" "${prefix}/lib/libfreerdp3.a" "${prefix}/lib/libwinpr3.a"
  "${prefix}/lib/libavcodec.a" "${prefix}/lib/libswscale.a" "${prefix}/lib/libavutil.a"
  "${prefix}/lib/libssl.a" "${prefix}/lib/libcrypto.a" -Wl,--end-group
  ICU::i18n ICU::uc ICU::io ICU::data Threads::Threads m dl rt)
