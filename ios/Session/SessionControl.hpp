// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../Pairing/Pairing.hpp"
#include <atomic>
#include <memory>
namespace flatheadset {
// TRACKED: iStereoVR, the tracked mode. The panel asks KRdp for head orientation ("tracking": "orientation", which
// KRdp's panel service accepts only over KDE Connect from the paired identity) and is named "iStereoVR".
struct PanelSize { int width, height, refreshMilliHz; std::string lensProfile="none"; bool tracked=false; };
// Asking and NoAnswer (row 762i, continuation 10): a request made before the computer has said what it offers is kept,
// and the computer is asked again until it answers (Asking); with no answer in the request's time, NoAnswer. Unavailable
// is said only for an answer that says so.
enum class SessionStatus { Untrusted, Unavailable, Idle, Waiting, Permission, Starting,
    Connecting, Connected, Refused, Invalid, Certificate, Failed, Timeout, Stopped, Asking, NoAnswer };
// The status in plain English, for the receiver's log.
const char* statusName(SessionStatus status);
class RdpSession;
class SessionControl;
// Only a matching reply on the paired control connection can create a grant.
// Revocation invalidates every copy of its lease, including a running RDP client.
class SessionGrant {
    friend class SessionControl;
    friend class RdpSession;
    SessionGrant() = default;
    std::string host_, username_, password_, fingerprint_;
    int port_=0, width_=0, height_=0;
    std::shared_ptr<std::atomic<bool>> live_;
public:
    ~SessionGrant();
    SessionGrant(const SessionGrant&)=delete;
    bool valid() const { return live_ && live_->load(); }
};
class SessionControl {
public:
    // Values come from the verified KDE Connect connection, never a received host field.
    SessionControl(std::string peerId,std::string peerPin,std::string localPin,
                   std::string connectedAddress,PanelSize panel);
    ~SessionControl();
    void authorize(const std::string& storedPin);
    void revoke();
    Json capabilities() const;
    Json capabilityRequest() const;
    // The person asks for the desktop. Before the computer has answered what it offers, the ask is kept (Asking) and the
    // question is sent again now; poll() sends it again every AskSeconds and sends the request by itself when the answer
    // says yes.
    Json request(int64_t now);
    // Called at every turn of the control loop: what is due now (the question again, or the kept request once the answer
    // says yes), or null.
    Json poll(int64_t now);
    void receive(const Json& value,int64_t now);
    std::unique_ptr<SessionGrant> takeGrant();
    Json connected();
    Json stop(SessionStatus reason=SessionStatus::Stopped);
    bool expire(int64_t now);
    void waitingForDecoderChoice(int64_t now);
    SessionStatus status() const { return status_; }
    const Json& panel() const { return panel_; }
    // The pace of the question while a kept ask waits for the answer (ours, row 762i, continuation 10). On 2026-12-19 the
    // computer answered 20 s after the link, 18 s after the person's ask; why is not known on the phone (the station's
    // KDE Connect carries upstream's two fixes for packets that come with the link, 0a0da9a5 and 580f7de2).
    // Stop, an invalid packet, an unpairing or the end of the request's time ends the ask (continuation 11): nothing is
    // asked or requested again until the person's next Catch.
    static constexpr int64_t AskSeconds=2;
    // How long a kept ask, and a request, waits for the computer (the request's own time).
    static constexpr int64_t RequestSeconds=45;
private:
    bool trusted_=false, available_=false, answered_=false, asked_=false;
    std::string peerId_,peerPin_,localPin_,address_,sessionId_;
    Json panel_;
    SessionStatus status_=SessionStatus::Untrusted;
    int64_t deadline_=0, nextAsk_=0;
    std::unique_ptr<SessionGrant> grant_;
    std::shared_ptr<std::atomic<bool>> live_;
    void invalidate();
    void fail(SessionStatus reason);
    Json command(const char* action) const;
};
}
