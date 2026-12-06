// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SessionControl.hpp"
#include "DecoderChoice.hpp"
#include "HeadsetVideo.hpp"
#include "PoseLink.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
namespace flatheadset {
class RdpSession {
public:
    enum class State { Idle, Connecting, Connected, CertificateRejected, Refused, Failed, Stopped };
    // Why a session ended in Failed: each value has its own sentence for the person.
    // Codec: HEVC was chosen and could not be used; codecFailure() gives the reason.
    enum class Failure { None, Unreachable, Security, Timeout, Size, Closed, Codec, Other };
    // CODEC: the person's entry for the headset video channel (the app's default is Automatic; this constructor's
    // default, H.264, serves the tests). DECODERS makes the HEVC decoder; empty means VideoToolbox, as on the phone.
    // POSE: iStereoVR's head tracking; when given, the session offers the pose channel Sparky.StereoDroid.Pose.1.
    explicit RdpSession(std::unique_ptr<SessionGrant> grant,HeadsetVideo::Codec codec=HeadsetVideo::Codec::H264,
                        HeadsetVideo::DecoderFactory decoders={},std::shared_ptr<PoseLink> pose={});
    ~RdpSession();
    RdpSession(const RdpSession&)=delete;
    void start();
    void stop();
    std::shared_ptr<Frames> frames() const {return frames_;}
    std::shared_ptr<DecoderChoice> decoderChoice() const {return decoderChoice_;}
    std::shared_ptr<HeadsetVideo> headsetVideo() const {return headset_;}
    // The desktop's size on the graphics pipeline (H.264), width in the high 32 bits; 0 before the first. A size other than
    // the panel's is fitted to it, each eye by one factor (row 1034).
    std::uint64_t desktopSize() const {return desktopSize_.load();}
    std::shared_ptr<PoseLink> pose() const {return pose_;}
    // Why HEVC could not be used, in the words the person reads; empty unless the failure is Codec.
    std::string codecFailure() const;
    // The headset video channel ended the session (called from FreeRDP's channel thread).
    void headsetFailed();
    State state() const {return status_.load();}
    Failure failure() const {return failure_.load();}
    // FreeRDP's own name of the error behind a failure, for the person to quote; empty when it reported none.
    std::string failureName() const;
    // The sentence a failed session gets, from FreeRDP's error, a refused desktop size and whether it had connected (tests read it).
    static Failure classify(std::uint32_t error,bool sizeRefused,bool wasConnected);
    // The FreeRDP callback and offline certificate tests use the same entry point.
    bool verifyPeer(const std::string& pem,const std::string& host,unsigned port,unsigned flags);
    // True when this session offers the message channel for the link measurement and names no second transport (tests read it).
    bool carriesLinkMeasurement() const;
private:
    struct Native;
    std::unique_ptr<Native> native_;
    std::unique_ptr<SessionGrant> grant_;
    std::shared_ptr<Frames> frames_;
    std::shared_ptr<DecoderChoice> decoderChoice_;
    std::shared_ptr<HeadsetVideo> headset_;
    std::shared_ptr<PoseLink> pose_;
    std::atomic<bool> codecFailed_{false};
    std::mutex mutex_;
    std::thread worker_;
    std::atomic<bool> stopped_{false};
    std::atomic<State> status_{State::Idle};
    std::atomic<Failure> failure_{Failure::None};
    std::atomic<std::uint32_t> error_{0};
    std::atomic<bool> sizeRefused_{false};
    std::atomic<std::uint64_t> desktopSize_{0};
    void run();
};
}
