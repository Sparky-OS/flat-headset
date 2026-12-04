// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "SessionControl.hpp"
#include "DecoderChoice.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
namespace flatheadset {
class RdpSession {
public:
    enum class State { Idle, Connecting, Connected, CertificateRejected, Refused, Failed, Stopped };
    // Why a session ended in Failed: each value has its own sentence for the person.
    enum class Failure { None, Unreachable, Security, Timeout, Size, Closed, Other };
    explicit RdpSession(std::unique_ptr<SessionGrant> grant);
    ~RdpSession();
    RdpSession(const RdpSession&)=delete;
    void start();
    void stop();
    std::shared_ptr<Frames> frames() const {return frames_;}
    std::shared_ptr<DecoderChoice> decoderChoice() const {return decoderChoice_;}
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
    std::mutex mutex_;
    std::thread worker_;
    std::atomic<bool> stopped_{false};
    std::atomic<State> status_{State::Idle};
    std::atomic<Failure> failure_{Failure::None};
    std::atomic<std::uint32_t> error_{0};
    std::atomic<bool> sizeRefused_{false};
    void run();
};
}
