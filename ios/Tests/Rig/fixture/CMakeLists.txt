# SPDX-License-Identifier: GPL-3.0-or-later
# Built inside the rig image, which carries the desktop's Qt.
cmake_minimum_required(VERSION 3.16)
project(FlatHeadsetRigPicture LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Gui OpenGL DBus)
add_executable(rig-picture Fixture.cpp)
target_compile_features(rig-picture PRIVATE cxx_std_17)
target_link_libraries(rig-picture PRIVATE Qt6::Gui Qt6::OpenGL)
# The tracked row's stand-in for the computer's KDE Connect plugin: it holds the panel lease (Acquire.cpp).
add_executable(rig-acquire Acquire.cpp)
target_compile_features(rig-acquire PRIVATE cxx_std_17)
target_link_libraries(rig-acquire PRIVATE Qt6::DBus)
# The second clock (Clock.cpp): only the C library, so the same program runs in the rig image and on the host.
add_executable(rig-clock Clock.cpp)
target_compile_features(rig-clock PRIVATE cxx_std_17)
