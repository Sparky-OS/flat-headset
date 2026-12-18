// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ProfileParams.hpp"
#include "CustomViewer.hpp"
#include <cstdint>
#include <memory>
namespace flatheadset {
// Custom (row 1106): the person's own geometry and curve, saved per viewer and phone (CustomViewer.hpp).
enum class LensMode { None=0, ShineconFitD=1, Cardboard=2, Custom=3 };
struct LensVertex { float x,y,u,v; };
struct EyeMesh { std::vector<LensVertex> vertices; std::vector<uint32_t> indices; };
struct Viewer {
    LensMode mode;
    int width, height;
    std::array<EyeMesh,2> eyes;
    FHCustom custom{};       // Custom only: what Metal draws each eye's picture with.
    std::string customName;  // Custom only: the viewer's name the person saved it under.
    const char* profileId() const;
};
float phoneDpi(const std::string& model);
cardboard::DeviceParams parseViewer(const std::vector<uint8_t>& bytes);
std::vector<uint8_t> viewerBytes(const std::string& fullQrUrl);
std::shared_ptr<const Viewer> makeViewer(LensMode mode,const std::string& fullQrUrl,
                                       int width,int height,float dpi);
// The Custom viewer for this panel from a saved profile; throws std::runtime_error with the reason when the profile does
// not fit this panel or its geometry cannot be shown (custom::problem).
std::shared_ptr<const Viewer> makeCustomViewer(const custom::Profile& profile,int width,int height);
}
