# SPDX-License-Identifier: GPL-3.0-or-later
# Built inside the rig image, which carries the desktop's Qt.
cmake_minimum_required(VERSION 3.16)
project(FlatHeadsetRigPicture LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Gui OpenGL)
add_executable(rig-picture Fixture.cpp)
target_compile_features(rig-picture PRIVATE cxx_std_17)
target_link_libraries(rig-picture PRIVATE Qt6::Gui Qt6::OpenGL)
