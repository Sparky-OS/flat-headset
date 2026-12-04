// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace flatheadset {
// Decodes the headset video channel's HEVC Main access units into complete BGRA pictures.
// On the phone it is VideoToolbox; a decoder that cannot use VideoToolbox fails with its reason,
// never decoding in software behind the person's back.
class HevcDecoder {
public:
    virtual ~HevcDecoder()=default;
    // Opens for exactly this picture size; false with the reason the person reads.
    virtual bool open(std::uint32_t width,std::uint32_t height,std::uint32_t refreshMilliHz,std::string& reason)=0;
    // One access unit in Annex B form gives exactly one picture of the opened size, tightly packed BGRA.
    virtual bool decode(const std::uint8_t* data,std::size_t size,bool keyFrame,std::vector<std::uint8_t>& bgra,std::string& reason)=0;
    // What decodes, for the receiver's log: "VideoToolbox" or the test stand-in's name.
    virtual std::string name() const=0;
};
// The phone's decoder: FFmpeg's HEVC parser with its VideoToolbox hwaccel, hardware frames only.
std::unique_ptr<HevcDecoder> makeVideoToolboxHevcDecoder();
#ifdef FH_HEVC_SOFTWARE_FOR_TESTS
// Host tests only (no VideoToolbox on Linux): the same code with FFmpeg's software HEVC decoder.
// Never built into the app.
std::unique_ptr<HevcDecoder> makeSoftwareHevcDecoderForTests();
#endif
}
