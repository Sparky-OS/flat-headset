# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.28)
project(FlatHeadsetCore LANGUAGES C CXX)

if(NOT IS_DIRECTORY "${FREERDP_SOURCE_DIR}")
  message(FATAL_ERROR "FREERDP_SOURCE_DIR must name the verified FreeRDP source tree")
endif()
set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "Inspect native archive members" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Static receiver libraries" FORCE)
set(WITH_CLIENT_COMMON ON CACHE BOOL "Client embedding API" FORCE)
set(WITH_CHANNELS ON CACHE BOOL "RDP graphics transport" FORCE)
set(WITH_CLIENT_CHANNELS ON CACHE BOOL "Client channels" FORCE)
foreach(feature CLIENT CLIENT_SDL SERVER SAMPLE MANPAGES SYSTEMD X11 WAYLAND
                WINPR_TOOLS FUSE ALSA PULSE OSS MACAUDIO OPENH264 DSP_FFMPEG
                VAAPI VAAPI_H264_ENCODING GSM LAME FAAD2 FAAC SOXR AOM YUV
                OPUS JPEG CUPS PCSC SMARTCARD_EMULATE KRB5 URIPARSER AAD
                SSO_MIB CCACHE CLANG_FORMAT)
  set(WITH_${feature} OFF CACHE BOOL "Not used by the receiver core" FORCE)
endforeach()
set(WINPR_UTILS_IMAGE_PNG OFF CACHE BOOL "No image utilities" FORCE)
set(WINPR_UTILS_IMAGE_JPEG OFF CACHE BOOL "No image utilities" FORCE)
set(WINPR_UTILS_IMAGE_WEBP OFF CACHE BOOL "No image utilities" FORCE)
set(WITH_JSON_DISABLED ON CACHE BOOL "No Azure logon dependency" FORCE)
set(WITH_OPENSSL ON CACHE BOOL "TLS and authentication" FORCE)
set(OPENSSL_USE_STATIC_LIBS ON CACHE BOOL "Static target OpenSSL" FORCE)
set(WITH_INTERNAL_RC4 ON CACHE BOOL "Protocol compatibility" FORCE)
set(WITH_INTERNAL_MD4 ON CACHE BOOL "Protocol compatibility" FORCE)
set(WITH_INTERNAL_MD5 ON CACHE BOOL "Protocol compatibility" FORCE)
set(WITH_FFMPEG ON CACHE BOOL "Video codecs" FORCE)
set(WITH_VIDEO_FFMPEG ON CACHE BOOL "Video codecs" FORCE)
set(WITH_SWSCALE ON CACHE BOOL "Codec colour conversion" FORCE)
set(WITH_VIDEOTOOLBOX ${APPLE} CACHE BOOL "Apple hardware decode integration" FORCE)
# Keep the channels needed for the receiver. No device or audio is forwarded: the device channel is built
# because FreeRDP's client registers it for network auto-detect and the heartbeat, which the desktop requires,
# and the sound channel because the client registers it beside the device channel, with its "fake" backend.
file(GLOB channel_options "${FREERDP_SOURCE_DIR}/channels/*/ChannelOptions.cmake")
foreach(options IN LISTS channel_options)
  get_filename_component(channel_dir "${options}" DIRECTORY)
  get_filename_component(channel "${channel_dir}" NAME)
  string(TOUPPER "${channel}" channel)
  set(enabled OFF)
  if(channel MATCHES "^(DRDYNVC|RDPGFX|DISP|CLIPRDR|RDPDR|RDPSND)$")
    set(enabled ON)
  endif()
  set(CHANNEL_${channel} ${enabled} CACHE BOOL "Receiver channel set" FORCE)
  set(CHANNEL_${channel}_CLIENT ${enabled} CACHE BOOL "Receiver client channel" FORCE)
  set(CHANNEL_${channel}_SERVER OFF CACHE BOOL "No server channels" FORCE)
endforeach()
add_subdirectory("${FREERDP_SOURCE_DIR}" freerdp)
add_executable(core-link-check CoreLinkCheck.c)
target_include_directories(core-link-check PRIVATE
  "${FREERDP_SOURCE_DIR}/include" "${FREERDP_SOURCE_DIR}/winpr/include"
  "${CMAKE_CURRENT_BINARY_DIR}/freerdp/include" "${CMAKE_CURRENT_BINARY_DIR}/freerdp/winpr/include"
  "${OPENSSL_INCLUDE_DIR}" "${AVCODEC_INCLUDE_DIRS}")
target_link_libraries(core-link-check PRIVATE freerdp-client freerdp winpr)
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/core-link-path.txt"
  CONTENT "$<TARGET_FILE:core-link-check>\n")
if(APPLE)
  target_link_options(core-link-check PRIVATE -Wl,-no_adhoc_codesign)
  set_target_properties(core-link-check PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
else()
  enable_testing()
  add_test(NAME core-lifecycle COMMAND core-link-check)
endif()

if(NOT APPLE)
  find_package(Threads REQUIRED)
  find_package(OpenSSL REQUIRED COMPONENTS SSL Crypto)
  add_executable(pairing-test ../Pairing/Pairing.cpp ../Tests/PairingTest.cpp)
  target_compile_features(pairing-test PRIVATE cxx_std_17)
  target_compile_options(pairing-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
  target_include_directories(pairing-test PRIVATE "${OPENSSL_INCLUDE_DIR}")
  target_link_libraries(pairing-test PRIVATE OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
  add_test(NAME pairing COMMAND pairing-test)
  add_executable(core-ntlm-test ../Tests/NTLMTest.c
    "${FREERDP_SOURCE_DIR}/winpr/libwinpr/sspi/test/TestSspiNTLM.c")
  target_include_directories(core-ntlm-test PRIVATE
    "${FREERDP_SOURCE_DIR}/winpr/include" "${CMAKE_CURRENT_BINARY_DIR}/freerdp/winpr/include"
    "${OPENSSL_INCLUDE_DIR}")
  target_link_libraries(core-ntlm-test PRIVATE winpr OpenSSL::Crypto)
  add_test(NAME core-ntlm COMMAND core-ntlm-test)
endif()

if(NOT APPLE)
  add_executable(session-test ../Session/Frames.cpp ../Session/SessionControl.cpp ../Session/SessionLog.cpp ../Session/RdpSession.cpp
    ../Session/HeadsetVideo.cpp ../Session/HevcDecoder.cpp ../Session/Pose.cpp ../Session/PoseLink.cpp ../Pairing/Pairing.cpp ../Tests/SessionTest.cpp)
  target_compile_features(session-test PRIVATE cxx_std_17)
  # Exactly C++17, as the Xcode project builds it: Session/PoseLink.cpp uses std::atomic_load on a shared_ptr, which C++20
  # deprecates, and a compiler whose default is newer (GCC 16) stops on it under -Werror.
  set_target_properties(session-test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
  target_compile_options(session-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
  target_include_directories(session-test SYSTEM PRIVATE
    "${FREERDP_SOURCE_DIR}/include" "${FREERDP_SOURCE_DIR}/winpr/include"
    "${CMAKE_CURRENT_BINARY_DIR}/freerdp/include" "${CMAKE_CURRENT_BINARY_DIR}/freerdp/winpr/include" "${OPENSSL_INCLUDE_DIR}" ${FFMPEG_INCLUDE_DIRS})
  target_link_libraries(session-test PRIVATE freerdp-client freerdp winpr ${FFMPEG_LIBRARIES} OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
  add_test(NAME paired-session COMMAND session-test)
  # The headset video channel's receiver side, driven by messages and by a channel recorded from KRdp in the rig.
  # Linux has no VideoToolbox: the test decodes with FFmpeg's software HEVC decoder, which the app never builds.
  add_executable(headset-video-test ../Session/Frames.cpp ../Session/SessionLog.cpp ../Session/HeadsetVideo.cpp ../Session/HevcDecoder.cpp
    ../Tests/HeadsetVideoTest.cpp)
  target_compile_features(headset-video-test PRIVATE cxx_std_17)
  target_compile_options(headset-video-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
  target_compile_definitions(headset-video-test PRIVATE FH_HEVC_SOFTWARE_FOR_TESTS)
  target_include_directories(headset-video-test SYSTEM PRIVATE ${FFMPEG_INCLUDE_DIRS})
  # Static archives in dependency order (FFMPEG_LIBRARIES lists libswscale after libavutil).
  target_link_libraries(headset-video-test PRIVATE "${AVCODEC_LIBRARIES}" "${SWSCALE_LIBRARIES}" "${AVUTIL_LIBRARIES}" Threads::Threads m)
  add_test(NAME headset-video COMMAND headset-video-test "${CMAKE_CURRENT_SOURCE_DIR}/../Tests/headset-video.rec")
  # The H.264 path's fit of a desktop of another size (row 1034): each eye into its half, area or linear, fixed point.
  add_executable(eye-scaler-test ../Tests/EyeScalerTest.cpp)
  target_compile_features(eye-scaler-test PRIVATE cxx_std_17)
  target_compile_options(eye-scaler-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
  add_test(NAME eye-scaler COMMAND eye-scaler-test)
  add_executable(gdi-frames-test ../Session/Frames.cpp ../Tests/GdiFramesTest.cpp)
  target_compile_features(gdi-frames-test PRIVATE cxx_std_17)
  target_compile_options(gdi-frames-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
  target_include_directories(gdi-frames-test SYSTEM PRIVATE
    "${FREERDP_SOURCE_DIR}/include" "${FREERDP_SOURCE_DIR}/winpr/include"
    "${CMAKE_CURRENT_BINARY_DIR}/freerdp/include" "${CMAKE_CURRENT_BINARY_DIR}/freerdp/winpr/include")
  target_link_libraries(gdi-frames-test PRIVATE freerdp-client freerdp winpr Threads::Threads)
  add_test(NAME gdi-frames COMMAND gdi-frames-test)
  add_executable(decoder-choice-test ../Session/Frames.cpp ../Tests/DecoderChoiceTest.cpp)
  target_compile_features(decoder-choice-test PRIVATE cxx_std_17)
  target_compile_options(decoder-choice-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
  target_include_directories(decoder-choice-test SYSTEM PRIVATE
    "${FREERDP_SOURCE_DIR}/include" "${FREERDP_SOURCE_DIR}/winpr/include"
    "${CMAKE_CURRENT_BINARY_DIR}/freerdp/include" "${CMAKE_CURRENT_BINARY_DIR}/freerdp/winpr/include")
  target_link_libraries(decoder-choice-test PRIVATE freerdp-client freerdp winpr Threads::Threads)
  add_test(NAME decoder-choice COMMAND decoder-choice-test "${CMAKE_CURRENT_SOURCE_DIR}/../Tests/eye-pair.h264")
endif()
