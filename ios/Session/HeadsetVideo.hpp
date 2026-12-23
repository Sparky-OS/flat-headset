// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Frames.hpp"
#include "HevcDecoder.hpp"
#include "RateMeter.hpp"
#include <chrono>
#include <functional>
#include <mutex>
#include <utility>
namespace flatheadset {
// The receiver's side of KRdp's headset video channel, org.sparky.Headset.Video1: HEVC Main access units on
// the paired RDP session, as the Android receiver speaks it. Every message starts with nine little-endian
// 32-bit words: 1, kind, width, height, refresh in millihertz, sequence, flags, payload bytes, 2.
// Kinds: 1 the computer's offer, 2 ready, 3 one access unit (flag 1: key frame), 4 acknowledged, 5 stop.
// Three codec entries (row 1077, Daniel: "HVEC when possible, since it's higher quality"):
// Automatic, the default: HEVC when the computer offers it and this phone decodes it in hardware; otherwise the offer
//   is declined or the stream stopped, the graphics pipeline's H.264 shows, the person is told once, and the session
//   goes on. Never HEVC in software.
// Hevc: as built before, a failure ends the session with its reason (the person may then choose Use H.264).
// H264: every offer is declined and the graphics pipeline carries the picture.
class HeadsetVideo {
public:
    static constexpr std::size_t HeaderSize=36;
    static constexpr std::size_t MaxPayload=8*1024*1024;
    // The offer's flag: the computer may send pictures of another size, each new size from a key frame, every frame's
    // header carrying its picture's size (KRdp's HeadsetPicture.h). The ready answer says this app takes them.
    static constexpr std::uint32_t OfferAnySize=2,Ready=1,ReadyAnySize=3;
    // A stop (kind 5) to a computer whose offer carried OfferAnySize carries its reason after the header: UTF-8, at most
    // MaxStopReason bytes, what was asked and what this phone takes (KRdp +stereo3d17 logs it). An older computer gets
    // the header alone, as it reads it.
    static constexpr std::size_t MaxStopReason=1024;
    static constexpr std::int64_t OfferDeadlineMs=5000;
    enum class Codec { Automatic, Hevc, H264 };
    // Declined: Automatic only, HEVC was offered and this phone could not use it; H.264 shows and the person is told.
    enum class State { H264Chosen, WaitingForOffer, Streaming, NoOffer, Declined, Failed, Closed };
    using DecoderFactory=std::function<std::unique_ptr<HevcDecoder>()>;
    HeadsetVideo(Codec codec,std::shared_ptr<Frames> frames,std::uint32_t width,std::uint32_t height,DecoderFactory decoders);
    // HEVC_CHOSEN true is the Hevc entry, false the H264 entry.
    HeadsetVideo(bool hevcChosen,std::shared_ptr<Frames> frames,std::uint32_t width,std::uint32_t height,DecoderFactory decoders)
        :HeadsetVideo(hevcChosen?Codec::Hevc:Codec::H264,std::move(frames),width,height,std::move(decoders)) {}
    static const char* codecName(Codec codec){return codec==Codec::Automatic?"Automatic":codec==Codec::Hevc?"HEVC":"H.264";}
    // The person's stored choice (row 1077). CODEC is the "codec" key, empty when absent: "automatic", "hevc" or
    // "h264". Without it the earlier key "hevc" keeps its meaning (HEVC_KEY 1: HEVC chosen; 0: H.264 chosen, by the
    // menu or by "Use H.264" after a failure; -1: absent). Neither key: Automatic, the default. An unknown CODEC value
    // gives Automatic with KNOWN false, for the log.
    static Codec storedCodec(const std::string& codec,int hevcKey,bool& known) {
        known=true;
        if(codec=="automatic")return Codec::Automatic;
        if(codec=="hevc")return Codec::Hevc;
        if(codec=="h264")return Codec::H264;
        if(!codec.empty()){known=false;return Codec::Automatic;}
        if(hevcKey>=0)return hevcKey?Codec::Hevc:Codec::H264;
        return Codec::Automatic;
    }
    static const char* storedName(Codec codec){return codec==Codec::Automatic?"automatic":codec==Codec::Hevc?"hevc":"h264";}
    // One message from the computer. Returns the reply to send (empty: none). A false result ends the session:
    // the reason is in failure(), and nothing falls back to H.264 behind the person's back.
    bool receive(const std::uint8_t* data,std::size_t size,std::vector<std::uint8_t>& reply);
    // The desktop's graphics pipeline confirmed its capabilities. KRdp sets its encoder for the graphics pipeline
    // at that moment, over an HEVC stream already answered, so the ready reply waits for it; REPLY receives it
    // when an accepted offer was waiting.
    void graphicsConfirmed(std::vector<std::uint8_t>& reply);
    // The desktop connected at NOW; with HEVC chosen the offer must come within OfferDeadlineMs.
    void connected(std::int64_t nowMilliseconds);
    // True once, when HEVC was chosen or Automatic and no offer came in time: the person is told while H.264 shows.
    bool offerMissing(std::int64_t nowMilliseconds);
    // True once, when Automatic declined an offer or stopped a stream this phone could not decode in hardware;
    // REASON is the decoder's sentence for the person.
    bool declinedNotice(std::string& reason);
    // What the person is told of the codec at NOW, once a session (row 762i, continuation 20): Automatic, or HEVC chosen, and no offer;
    // Automatic, and declined with REASON. HEVC chosen and not offered is offered again as a question after going back (stays()).
    enum class Tell { Nothing, AutomaticNoOffer, HevcNoOffer, AutomaticDeclined };
    Tell tell(std::int64_t nowMilliseconds,std::string& reason);
    static bool stays(Tell t){return t==Tell::HevcNoOffer;}
    // After receive() returned false: the stop the computer is sent for that message (DATA's header), with the failure's
    // reason after an any-size offer.
    void failedStop(const std::uint8_t* data,std::vector<std::uint8_t>& reply) const;
    void close();
    State state() const;
    std::string failure() const;
    bool hevcChosen() const {return codec_==Codec::Hevc;}
    Codec codec() const {return codec_;}
    std::string decoderName() const;
    // The size of the pictures the computer sends now (0x0 before the offer); the panel shows them fitted.
    std::pair<std::uint32_t,std::uint32_t> pictureSize() const;
    // Pictures decoded and acknowledged; their decode and presentation times, for the log and the rig.
    struct Timing { std::uint64_t frames=0; double sumMilliseconds=0, maxMilliseconds=0; };
    Timing timing() const;
    // The rig records the channel exactly as received, to drive this class later from a file.
    void record(std::function<void(const std::uint8_t*,std::size_t)> recorder);
    // How long the presentation may take to pick a picture up before it is acknowledged.
    static std::chrono::milliseconds presentationWait(bool first){return std::chrono::milliseconds(first?2000:500);}
private:
    bool told_=false; // The main thread's alone.
    const Codec codec_;
    const std::shared_ptr<Frames> frames_;
    const std::uint32_t width_,height_;
    DecoderFactory decoders_;
    std::unique_ptr<HevcDecoder> decoder_;
    mutable std::mutex mutex_;
    State state_;
    std::string failure_;
    std::uint32_t rate_=0,sequence_=0,pictureWidth_=0,pictureHeight_=0,shownWidth_=0,shownHeight_=0;
    std::int64_t deadline_=-1;
    bool offered_=false,graphicsConfirmed_=false,declinedPending_=false,anySizeOffer_=false;
    std::string declinedReason_;
    std::vector<std::uint8_t> pendingReady_;
    std::vector<std::uint8_t> picture_;
    Timing timing_;
    // Row 1091, where this channel's thread spends a frame (it is FreeRDP's dynamic channel thread, which also brings
    // the pose channel's SELECT and clock requests): decoding with the copy and conversion, then waiting for the
    // presentation's take; and the time between frames. A line every 300 frames.
    meter::Durations decodeMs_,waitMs_,betweenMs_;
    std::chrono::steady_clock::time_point lastFrame_{};
    std::function<void(const std::uint8_t*,std::size_t)> recorder_;
    bool fail(const std::string& reason);
    // The stop message for DATA's header, with REASON and what this phone takes after an any-size offer.
    void stop(const std::uint8_t* data,const std::string& reason,std::vector<std::uint8_t>& reply) const;
    // Automatic: HEVC cannot be used here; tell the computer to stop it (REPLY) and the person once.
    bool decline(const std::uint8_t* data,const std::string& reason,std::vector<std::uint8_t>& reply);
};
}
