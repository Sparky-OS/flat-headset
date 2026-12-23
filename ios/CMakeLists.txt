cmake_minimum_required(VERSION 3.16)
project(FlatHeadsetPattern LANGUAGES CXX)
enable_testing()
add_library(pattern Sources/Pattern.cpp)
target_include_directories(pattern PUBLIC Sources)
target_compile_features(pattern PUBLIC cxx_std_17)
target_compile_options(pattern PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_executable(pattern-test Tests/PatternTest.cpp)
target_link_libraries(pattern-test PRIVATE pattern)
target_compile_options(pattern-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME pattern COMMAND pattern-test)

find_package(Threads REQUIRED)
add_executable(frames-test Session/Frames.cpp Tests/FramesTest.cpp)
target_compile_features(frames-test PRIVATE cxx_std_17)
target_compile_options(frames-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
target_link_libraries(frames-test PRIVATE Threads::Threads)
add_test(NAME decoded-frames COMMAND frames-test)

# iStereoVR's entry: the link and the Home Screen quick action, on cold start and on return.
add_executable(launch-test Tests/LaunchTest.cpp)
target_compile_features(launch-test PRIVATE cxx_std_17)
target_compile_options(launch-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME launch-routing COMMAND launch-test)

# Row 762i, continuation 16: the computer last linked, kept across starts and linked again without a tap.
add_executable(last-computer-test Tests/LastComputerTest.cpp)
target_compile_features(last-computer-test PRIVATE cxx_std_17)
target_compile_options(last-computer-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME last-computer COMMAND last-computer-test)
add_executable(computers-page-test Tests/ComputersPageTest.cpp)
target_compile_features(computers-page-test PRIVATE cxx_std_17)
target_compile_options(computers-page-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME computers-page COMMAND computers-page-test)
add_executable(viewer-menu-test Tests/ViewerMenuTest.cpp)
target_compile_features(viewer-menu-test PRIVATE cxx_std_17)
target_compile_options(viewer-menu-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME viewer-menu COMMAND viewer-menu-test)

# Row 1079: the hidden Catch settings (the fit's curve and the picture's size in each eye) and the test picture.
add_executable(catch-settings-test Sources/CatchSettings.cpp Tests/CatchSettingsTest.cpp)
target_link_libraries(catch-settings-test PRIVATE pattern)
target_compile_features(catch-settings-test PRIVATE cxx_std_17)
target_compile_options(catch-settings-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
add_test(NAME catch-settings COMMAND catch-settings-test)

# Row 1078: every 2D element for the person in the viewer is in both eyes at the same place.
add_executable(eye-layout-test Tests/EyeLayoutTest.cpp)
target_compile_features(eye-layout-test PRIVATE cxx_std_17)
target_compile_options(eye-layout-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME eye-layout COMMAND eye-layout-test)

# The pose channel client (Sparky.StereoDroid.Pose.1) and the Core Motion mapping, against the contract's own bytes.
add_executable(pose-test Session/Pose.cpp Session/PoseLink.cpp Session/SessionLog.cpp Tests/PoseTest.cpp)
target_compile_features(pose-test PRIVATE cxx_std_17)
# Exactly C++17, as the Xcode project builds it: Session/PoseLink.cpp uses std::atomic_load on a shared_ptr, which C++20
# deprecates, and a compiler whose default is newer (GCC 16) stops on it under -Werror.
set_target_properties(pose-test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(pose-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
target_link_libraries(pose-test PRIVATE Threads::Threads)
add_test(NAME pose-channel COMMAND pose-test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/head-motion.rec)

# Row 1091: the client's pose rate with a worker that pumps as PoseLink's does, and sensors at 100, 60 and 33.3 a second.
add_executable(pose-rate-test Session/Pose.cpp Session/SessionLog.cpp Tests/PoseRateTest.cpp)
set_target_properties(pose-rate-test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(pose-rate-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
target_link_libraries(pose-rate-test PRIVATE Threads::Threads)
add_test(NAME pose-rate COMMAND pose-rate-test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/head-motion.rec)
# Row 1090: nothing drawn over the picture while head tracking works, every other state said.
add_executable(tracked-overlay-test Session/Pose.cpp Session/SessionLog.cpp Tests/TrackedOverlayTest.cpp)
set_target_properties(tracked-overlay-test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(tracked-overlay-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
target_link_libraries(tracked-overlay-test PRIVATE Threads::Threads)
add_test(NAME tracked-overlay COMMAND tracked-overlay-test)
# Continuation 8: MENU_KEY, the computer's menu keys on the pose channel (docs/pose-channel-menu-keys.md), against the
# phone's client and PoseLink, byte for byte.
add_executable(pose-menu-key-test Session/Pose.cpp Session/PoseLink.cpp Session/SessionLog.cpp Tests/PoseMenuKeyTest.cpp)
set_target_properties(pose-menu-key-test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(pose-menu-key-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
target_link_libraries(pose-menu-key-test PRIVATE Threads::Threads)
add_test(NAME pose-menu-keys COMMAND pose-menu-key-test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/head-motion.rec)
add_executable(rate-meter-test Tests/RateMeterTest.cpp)
target_compile_features(rate-meter-test PRIVATE cxx_std_17)
target_compile_options(rate-meter-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME rate-meter COMMAND rate-meter-test)

# The same client against KRdp's own tracking session (src/stereotracking of the KRdp source named here).
set(FH_KRDP_SOURCE "" CACHE PATH "KRdp source tree with src/stereotracking, for the pose loopback test")
if(FH_KRDP_SOURCE)
  add_executable(pose-loopback-test Session/Pose.cpp Session/SessionLog.cpp Tests/PoseLoopbackTest.cpp
    ${FH_KRDP_SOURCE}/src/stereotracking/Protocol.cpp ${FH_KRDP_SOURCE}/src/stereotracking/ClockSync.cpp
    ${FH_KRDP_SOURCE}/src/stereotracking/Geometry.cpp ${FH_KRDP_SOURCE}/src/stereotracking/PoseState.cpp
    ${FH_KRDP_SOURCE}/src/stereotracking/Session.cpp)
  target_compile_features(pose-loopback-test PRIVATE cxx_std_20)
  target_compile_options(pose-loopback-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
  target_include_directories(pose-loopback-test PRIVATE ${FH_KRDP_SOURCE}/src)
  target_link_libraries(pose-loopback-test PRIVATE Threads::Threads)
  add_test(NAME pose-loopback-krdp COMMAND pose-loopback-test ${CMAKE_CURRENT_SOURCE_DIR}/Tests/head-motion.rec)
endif()

add_subdirectory(Viewer)
# Row 1106: the Custom viewer (geometry, touch, sampling, the calibration scene, the saved profile); row 1104's tray rule.
add_executable(custom-viewer-test Tests/CustomViewerTest.cpp)
target_link_libraries(custom-viewer-test PRIVATE viewer)
target_compile_features(custom-viewer-test PRIVATE cxx_std_17)
target_compile_options(custom-viewer-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
add_test(NAME custom-viewer COMMAND custom-viewer-test)
# The profiles file against what a person can make, and the pages at the editor's limits (round 5).
add_executable(profile-file-test Tests/ProfileFileTest.cpp)
target_link_libraries(profile-file-test PRIVATE viewer)
target_compile_features(profile-file-test PRIVATE cxx_std_17)
target_compile_options(profile-file-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
add_test(NAME profile-file COMMAND profile-file-test)

add_executable(page-touch-test Tests/PageTouchTest.cpp)
target_link_libraries(page-touch-test PRIVATE viewer)
target_compile_features(page-touch-test PRIVATE cxx_std_17)
target_compile_options(page-touch-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
add_test(NAME page-touch COMMAND page-touch-test)

add_executable(osd-menu-test Tests/OsdMenuTest.cpp)
target_compile_features(osd-menu-test PRIVATE cxx_std_17)
target_compile_options(osd-menu-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME osd-menu COMMAND osd-menu-test)
# Continuation 8: the volume buttons as the menu's keys, from the observed output volume (Sources/VolumeKeys.hpp).
add_executable(volume-keys-test Tests/VolumeKeysTest.cpp)
target_compile_features(volume-keys-test PRIVATE cxx_std_17)
target_compile_options(volume-keys-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME volume-keys COMMAND volume-keys-test)
# Row 762i, continuation 19: the phone's volume kept and given back (Sources/VolumeKeeper.hpp).
add_executable(volume-keeper-test Tests/VolumeKeeperTest.cpp)
target_compile_features(volume-keeper-test PRIVATE cxx_std_17)
target_compile_options(volume-keeper-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME volume-keeper COMMAND volume-keeper-test)
# Row 762i, continuation 20: when it is read, kept, given back and let go (Sources/VolumeWatch.hpp).
add_executable(volume-watch-test Tests/VolumeWatchTest.cpp)
target_compile_features(volume-watch-test PRIVATE cxx_std_17)
target_compile_options(volume-watch-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME volume-watch COMMAND volume-watch-test)
# Row 762i, continuation 21: the volume of each audio output, across the app's screens and its end (Sources/VolumeMemory.hpp).
add_executable(volume-outputs-test Tests/VolumeOutputsTest.cpp)
target_compile_features(volume-outputs-test PRIVATE cxx_std_17)
target_compile_options(volume-outputs-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME volume-outputs COMMAND volume-outputs-test)
# Round 9: the press-or-hold rule over a table of iOS repeat timings (first delay and cadence), clicks and holds.
add_executable(volume-timing-test Tests/VolumeTimingTest.cpp)
target_compile_features(volume-timing-test PRIVATE cxx_std_17)
target_compile_options(volume-timing-test PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
add_test(NAME volume-timing COMMAND volume-timing-test)
add_executable(viewer-test Tests/ViewerTest.cpp)
target_link_libraries(viewer-test PRIVATE viewer)
target_compile_options(viewer-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
add_test(NAME viewer COMMAND viewer-test)

option(FH_VIEWER_GLES_TEST "Compare Android's GLES shader on a headless Linux renderer" OFF)
if(FH_VIEWER_GLES_TEST)
  add_executable(viewer-gles-test Tests/ViewerGlesTest.cpp)
  target_compile_features(viewer-gles-test PRIVATE cxx_std_17)
  target_compile_options(viewer-gles-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
  target_link_libraries(viewer-gles-test PRIVATE EGL GLESv2)
  add_test(NAME viewer-android-gles COMMAND viewer-gles-test ${CMAKE_CURRENT_SOURCE_DIR}/../android/src/main/assets/headset_fitted.frag)
  set_tests_properties(viewer-android-gles PROPERTIES ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;LP_NUM_THREADS=4;GALLIUM_DRIVER=llvmpipe")
endif()

option(FH_VIEWER_SESSION_TEST "Check paired viewer descriptors with host OpenSSL" OFF)
if(FH_VIEWER_SESSION_TEST)
  find_package(OpenSSL REQUIRED)
  add_executable(viewer-session-test Tests/ViewerSessionTest.cpp Session/SessionControl.cpp Pairing/Pairing.cpp)
  target_compile_features(viewer-session-test PRIVATE cxx_std_17)
  target_compile_options(viewer-session-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
  target_link_libraries(viewer-session-test PRIVATE OpenSSL::SSL OpenSSL::Crypto)
  add_test(NAME viewer-paired-panel COMMAND viewer-session-test)
endif()

if(FH_VIEWER_SESSION_TEST)
  add_executable(shared-trust-test Tests/SharedTrustTest.cpp Tests/PairingTest.cpp Pairing/Pairing.cpp)
  target_compile_definitions(shared-trust-test PRIVATE FH_PAIRING_TEST_NO_MAIN)
  target_compile_features(shared-trust-test PRIVATE cxx_std_17)
  target_compile_options(shared-trust-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
  target_link_libraries(shared-trust-test PRIVATE OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
  add_test(NAME kdeconnect-shared-trust COMMAND shared-trust-test)
endif()
