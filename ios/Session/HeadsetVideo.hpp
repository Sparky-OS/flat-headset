// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Frames.hpp"
#include "HevcDecoder.hpp"
#include <chrono>
#include <functional>
#include <mutex>
namespace flatheadset {
// The receiver's side of KRdp's headset video channel, org.sparky.Headset.Video1: HEVC Main access units on
// the paired RDP session, as the Android receiver speaks it. Every message starts with nine little-endian
// 32-bit words: 1, kind, width, height, refresh in millihertz, sequence, flags, payload bytes, 2.
// Kinds: 1 the computer's offer, 2 ready, 3 one access unit (flag 1: key frame), 4 acknowledged, 5 stop.
// H.264 stays the default: with H.264 chosen the offer is declined and the graphics pipeline carries the picture.
class HeadsetVideo {
public:
    static constexpr std::size_t HeaderSize=36;
    static constexpr std::size_t MaxPayload=8*1024*1024;
    static constexpr std::int64_t OfferDeadlineMs=5000;
    enum class State { H264Chosen, WaitingForOffer, Streaming, NoOffer, Failed, Closed };
    using DecoderFactory=std::function<std::unique_ptr<HevcDecoder>()>;
    HeadsetVideo(bool hevcChosen,std::shared_ptr<Frames> frames,std::uint32_t width,std::uint32_t height,DecoderFactory decoders);
    // One message from the computer. Returns the reply to send (empty: none). A false result ends the session:
    // the reason is in failure(), and nothing falls back to H.264 behind the person's back.
    bool receive(const std::uint8_t* data,std::size_t size,std::vector<std::uint8_t>& reply);
    // The desktop's graphics pipeline confirmed its capabilities. KRdp sets its encoder for the graphics pipeline
    // at that moment, over an HEVC stream already answered, so the ready reply waits for it; REPLY receives it
    // when an accepted offer was waiting.
    void graphicsConfirmed(std::vector<std::uint8_t>& reply);
    // The desktop connected at NOW; with HEVC chosen the offer must come within OfferDeadlineMs.
    void connected(std::int64_t nowMilliseconds);
    // True once, when HEVC was chosen and no offer came in time: the person is told while H.264 shows.
    bool offerMissing(std::int64_t nowMilliseconds);
    void close();
    State state() const;
    std::string failure() const;
    bool hevcChosen() const {return hevcChosen_;}
    std::string decoderName() const;
    // Pictures decoded and acknowledged; their decode and presentation times, for the log and the rig.
    struct Timing { std::uint64_t frames=0; double sumMilliseconds=0, maxMilliseconds=0; };
    Timing timing() const;
    // The rig records the channel exactly as received, to drive this class later from a file.
    void record(std::function<void(const std::uint8_t*,std::size_t)> recorder);
    // How long the presentation may take to pick a picture up before it is acknowledged.
    static std::chrono::milliseconds presentationWait(bool first){return std::chrono::milliseconds(first?2000:500);}
private:
    const bool hevcChosen_;
    const std::shared_ptr<Frames> frames_;
    const std::uint32_t width_,height_;
    DecoderFactory decoders_;
    std::unique_ptr<HevcDecoder> decoder_;
    mutable std::mutex mutex_;
    State state_;
    std::string failure_;
    std::uint32_t rate_=0,sequence_=0;
    std::int64_t deadline_=-1;
    bool offered_=false,graphicsConfirmed_=false;
    std::vector<std::uint8_t> pendingReady_;
    std::vector<std::uint8_t> picture_;
    Timing timing_;
    std::function<void(const std::uint8_t*,std::size_t)> recorder_;
    bool fail(const std::string& reason);
};
}
