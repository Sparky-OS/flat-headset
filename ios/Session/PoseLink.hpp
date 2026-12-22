// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Pose.hpp"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <thread>
namespace flatheadset {
// iStereoVR's head tracking for one desktop session: the pose channel's client, the phone's sensor and one worker,
// as the Android arm's StereoPoseController runs them (one latest sample, one network worker, one write in flight).
// The channel's open, data and close come from FreeRDP's dynamic channel thread, the readings from the sensor's queue,
// the person's resume, pause and recenter from the screen; the worker pumps the client every 2 ms.
class PoseLink {
public:
    // What the person is told: the state and reason, with the selected source and rate for the second line.
    using Listener=std::function<void(pose::State,pose::Reason,std::uint16_t source,std::uint16_t rate)>;
    using Writer=std::function<bool(const std::vector<std::uint8_t>&)>;
    PoseLink(std::shared_ptr<pose::Sensor> sensor,pose::Client::Clock clock,Listener listener);
    virtual ~PoseLink();
    PoseLink(const PoseLink&)=delete;
    // The on-screen menu takes the computer's menu keys (MENU_KEY, PoseMenuKeys.hpp): set before the channel opens, the
    // next channel's HELLO offers them and each key goes to KEYS from the worker, under the client's lock.
    void setMenuKeys(pose::Client::MenuKeys keys);
    // A recenter chosen and cancelled before it was sent (Client::onRecenterCancelled), told from the worker: set before the
    // channel opens.
    void setRecenterCancelled(pose::Client::Cancelled cancelled);
    // FreeRDP's channel thread; CHANNEL names the channel. A second channel while one is live is ignored (the Android
    // plugin marks it failed): opened returns false, and its data and close change nothing. Virtual only so the rig's
    // stand-in for the computer's menu-key sender (Tests/MenuKeyStandIn.hpp) can sit between the channel and the client.
    virtual bool opened(const void* channel,Writer writer);
    virtual void received(const void* channel,const std::uint8_t* data,std::size_t size);
    virtual void closed(const void* channel);
    // The desktop connected or ended. Connected without a channel for 5 s: the phone's own Unavailable, "Head tracking
    // unavailable" (row 762i, continuation 11: both phones say the generic sentence; the computer's TrackerUnavailable
    // keeps "PC pose receiver unavailable").
    void connected(bool value);
    void setResumed(bool resumed);
    // The person chose Recenter: the live channel's client answers (continuation 12, settled point 1); NoChannel when none.
    pose::RecenterAnswer requestRecenter();
    // The sensor's queue: the newest reading goes to the live channel's client.
    void offer(const pose::Reading& reading);
    // The session ends: the channel's client and the sensor stop, the worker ends.
    void stop();
    pose::Client::Facts facts() const;
    std::uint64_t now() const {return clock_();}
private:
    std::shared_ptr<pose::Sensor> sensor_;
    pose::Client::Clock clock_;
    Listener listener_;
    mutable std::mutex mutex_;
    std::mutex writeMutex_;
    Writer writer_;
    pose::Client::MenuKeys menuKeys_;
    pose::Client::Cancelled recenterCancelled_;
    std::shared_ptr<pose::Client> client_;
    std::atomic<const void*> channel_{nullptr};
    std::condition_variable wake_;
    std::thread worker_;
    bool stopped_=false,resumed_=false,connected_=false,channelSeen_=false;
    std::uint64_t deadline_=0;
    std::array<std::uint8_t,16> bootNonce_{};
    void run();
};
}
