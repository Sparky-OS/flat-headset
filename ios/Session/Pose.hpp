// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "PoseMenuKeys.hpp"
#include "RateMeter.hpp"
// KRdp's pose channel, "Sparky.StereoDroid.Pose.1", as the Android receiver speaks it (StereoPoseController.java and
// PoseWire.java of the Android arm): taken as it is, with one addition behind a capability, MENU_KEY (PoseMenuKeys.hpp,
// docs/pose-channel-menu-keys.md); a phone that does not offer it sends and accepts today's bytes. Every message has a 32-byte
// little-endian envelope: "SDP1", u16 version 1, u16 type, u32 total length, u32 epoch, u64 sequence, u64 time in ns;
// at most 4096 bytes. This is the iPhone's side; the sensor is an interface (Core Motion on the phone, a recorded
// motion file on the host), and every time is the phone's own clock in nanoseconds, the clock its readings carry.
namespace flatheadset::pose {
inline constexpr const char* ChannelName="Sparky.StereoDroid.Pose.1";
inline constexpr std::size_t MaxMessage=4096;
enum class Type : std::uint16_t { Hello=1, Select=2, Pose=3, ClockRequest=4, ClockResponse=5, Status=6, MenuKey=MenuKeyType };
enum class State : std::uint16_t { Pending, Active, Paused, Unavailable, Error, Stopped };
enum class Reason : std::uint16_t { None, NoSensor, UnsupportedVersion, PermissionDenied, CameraUnavailable, EncoderUnavailable,
    TrackerUnavailable, TimingUnavailable, StaleInput, InvalidMessage, CalibrationRequired, PeerDisconnected, SensorRestarted };
// The contract's two fused sources, in Android's sensor numbers.
inline constexpr std::uint16_t GameRotationVector=15, RotationVector=11;
struct Message { Type type; std::uint32_t epoch; std::uint64_t sequence, timeNs; std::vector<std::uint8_t> payload; };
std::vector<std::uint8_t> encode(Type type,std::uint32_t epoch,std::uint64_t sequence,std::uint64_t timeNs,const std::vector<std::uint8_t>& payload);
// The phone receives SELECT, CLOCK_REQUEST and STATUS only, framed across reads, with PoseWire.receive's rules; and
// MENU_KEY with its 8-byte payload, only once the phone has offered the menu keys (acceptMenuKeys), as today otherwise.
class Framer {
public:
    void acceptMenuKeys(bool accept){menuKeys_=accept;}
    // False at the first malformed byte; the framing then stays failed. UNSUPPORTED is set for another version.
    bool feed(const std::uint8_t* data,std::size_t size,std::vector<Message>& out,bool& unsupported);
private:
    std::array<std::uint8_t,MaxMessage> storage_{};
    std::size_t used_=0,expected_=32;
    bool failed_=false,menuKeys_=false;
};
// Finite, and its norm within 1 % of one (KRdp's and PoseWire's bound).
bool validQuaternion(const std::array<float,4>& xyzw);
// One fused reading in the wire's terms: the device-to-world quaternion xyzw, its capture time on the phone's clock,
// the source's accuracy (-1 to 3) and the source epoch it was read under.
struct Reading { std::array<float,4> xyzw{}; std::uint64_t timeNs=0; std::int16_t accuracy=-1; std::uint32_t sourceEpoch=0; };
// What the phone offers, as HELLO tells it.
struct Sources {
    bool game=false,compass=false;
    std::uint16_t maximumHz=0;            // At most 120.
    std::uint32_t periodMicroseconds=0;   // The fastest period; 0 when there is no source.
    std::uint16_t displayRotation=0;      // Android's Surface rotation, 0 to 3.
    std::uint32_t platformVersion=0;      // Android's SDK_INT; the iPhone sends its iOS major version.
};
class Sensor {
public:
    virtual ~Sensor()=default;
    virtual Sources sources() const=0;
    // Start SOURCE (15 or 11) at RATE Hz; its readings reach Client::offer with SOURCEEPOCH. False: it cannot start.
    virtual bool start(std::uint16_t source,std::uint16_t rate,std::uint32_t sourceEpoch)=0;
    virtual void stop()=0;
};
// What the person reads for a state, as the Android arm's PoseStatusView chooses it.
enum class StatusText { Pending, Active, Paused, Unavailable, Stopped, NoSensor, Version, Denied, PcMissing, Timing, Stale, Lost, Invalid, Recenter, Disconnected };
StatusText statusText(State state,Reason reason);
// Row 1090 (Daniel, 2026-12-05, of the band that read "Head tracking active" and stayed: "In the final version no
// texts ok?"): nothing is drawn over the picture while head tracking works. Every other state is still said as the
// Android arm says it: pending, paused, the recenter request, and each failure ("either it works or not and the user
// must know"). The app's band (Desktop.mm) and the rig's tracked row (Tests/Rig) both decide by this.
inline bool drawnOverPicture(State state,Reason reason){return statusText(state,reason)!=StatusText::Active;}
// PeerDisconnected (row 762i, continuation 12, settled points 3 and 5): "PC disconnected" only when the RDP session ended
// (PoseLink::connected(false), State Unavailable). Every other way the pose channel ends while the picture may go on says
// "Head tracking stopped": the channel closed (PoseLink::closed, State Stopped), a write to it failed (Client::send, State
// Stopped), and the computer's Error when the phone's Active has not come within 5 s of its pose session's start (KRdp's
// stereotracking Session::tick, State Error), after which the client closes. None of them turns the menu off: it opens
// and Brightness works whatever the pose state (settled point 1).
// The states after which the phone's client is closed and only a new session brings head tracking back (continuation 14,
// settled point 8; read from Pose.cpp): Error and Stopped with any reason (the computer's status, a malformed message, a
// channel closed, a write that failed) and "no sensor" (Client::select, Client::startSensor). A status that comes before the
// computer selected the stream closes the client too, whatever it says, and is told as Stopped with its own reason. The
// others go on: no channel yet (3/0), the computer's receiver (3/6), no fresh pose (2/8, 3/8); after 3/11 the whole session
// ended, which the end screen says.
inline bool endsHeadTracking(State state,Reason reason) {
    return state==State::Error || state==State::Stopped || (state==State::Unavailable && reason==Reason::NoSensor);
}
// What the person is told after such a state (continuation 15, settled point 2), true for that end. NEWSESSION: a new desktop
// session opens the pose channel again (a malformed message, no clock exchange, no Active in time, the channel closed, an error
// without a reason). UPDATE: another version of the channel ends every session the same way until the app or the computer is
// updated. NONE: the state's own sentence alone: a sensor that is not there (the phone's 3/1, the computer's 4/1), and a
// computer whose pose receiver is not there (4/6, 5/6). Read again in continuation 16 (settled point 5) at the KRdp that is
// installed, 6.7.4-1+stereo3d35: it never ends a session for its receiver. It says Unavailable, TrackerUnavailable (3/6), also
// to a phone that comes while the receiver is not running (Session.cpp 105-107), and tries it again every second
// (PoseState.cpp 172-180), so head tracking comes back by itself. A computer that ends it with 4/6 (KRdp of order762b at
// 2a19c52b) would do so again at the next Catch while its receiver is not running, so nothing is promised. A permission refused
// (4/3): KRdp makes a new grant, for the new connection's own token, at every connection (PanelSessionService.cpp 143-161), so a
// new session has a new permission. The reason decides, also for a refusal before the stream was selected, told as Stopped.
enum class Recovery { None, NewSession, Update };
inline Recovery recovery(State state,Reason reason) {
    if(!endsHeadTracking(state,reason))return Recovery::None;
    if(reason==Reason::NoSensor || reason==Reason::TrackerUnavailable)return Recovery::None;
    return reason==Reason::UnsupportedVersion?Recovery::Update:Recovery::NewSession;
}
// What the pose channel answers when the person chooses Recenter (continuation 12, settled point 1), as the Android arm's
// StereoPoseController.requestRecenter refuses at 16fde51: REQUESTED, the request goes at the worker's next pump; NOCHANNEL,
// no pose channel was opened yet, or none is live; CLOSED, the channel's client has closed (the channel closed, a write
// failed, the computer's Error or Stopped, no sensor); NOTSELECTED, the computer has not selected the stream yet;
// RECEIVERUNAVAILABLE, the computer's last status was Unavailable, TrackerUnavailable (KRdp drops a recenter then).
enum class RecenterAnswer { Requested, NoChannel, Closed, NotSelected, ReceiverUnavailable };
const char* recenterAnswerName(RecenterAnswer answer);
class Client {
public:
    using Writer=std::function<bool(const std::vector<std::uint8_t>&)>;
    using Listener=std::function<void(State,Reason)>;
    using Clock=std::function<std::uint64_t()>;
    using MenuKeys=std::function<void(const MenuKeyEvent&)>;
    Client(Sensor& sensor,Writer writer,Listener listener,Clock clock,std::array<std::uint8_t,16> nonce,std::array<std::uint8_t,16> bootNonce);
    ~Client();
    Client(const Client&)=delete;
    // Before open: the phone has the on-screen menu and takes the computer's menu keys (MENU_KEY). HELLO then offers the
    // capability, and each key the computer sends goes to KEYS from the worker's pump, under the client's lock. Without it
    // HELLO and every rule are today's.
    void acceptMenuKeys(MenuKeys keys);
    // Before open: told when a recenter the person chose was cancelled before it was sent, because the computer's pose
    // receiver became unavailable (3/6; continuation 14, settled point 10, as the Android arm's StereoPoseController), from
    // the worker's pump, under the client's lock.
    using Cancelled=std::function<void()>;
    void onRecenterCancelled(Cancelled cancelled);
    // The channel opened: HELLO goes out (its time is the phone's clock).
    void open();
    // Bytes from the computer, received at RECEIVEDNS on the phone's clock. False: malformed; the next pump tells and closes.
    bool receive(const std::uint8_t* data,std::size_t size,std::uint64_t receivedNs);
    // One step of the worker: up to sixteen controls, the lifecycle, a recenter request, and at most one pose.
    void pump();
    void setResumed(bool resumed);
    RecenterAnswer requestRecenter();
    // The newest reading, from the sensor's thread; only the newest is kept.
    void offer(const Reading& reading);
    // The channel closed or the session ends: the sensor is released.
    void close();
    bool closed() const;
    struct Facts { bool selected=false; std::uint16_t source=0,rate=0,mounting=0; std::uint32_t epoch=0,sourceEpoch=0; std::uint64_t published=0;
        bool menuKeysOffered=false,menuKeysSelected=false; std::uint64_t menuKeys=0; };
    Facts facts() const;
    // The selected source and rate without the client's lock: the listener runs under that lock, so a listener that
    // needs them (the iPhone's status band) reads them here; facts() from a listener would deadlock.
    struct Selection { bool selected=false; std::uint16_t source=GameRotationVector,rate=60; };
    Selection selection() const {return {selectedNow_.load(),sourceNow_.load(),rateNow_.load()};}
private:
    std::atomic<bool> selectedNow_{false};
    std::atomic<std::uint16_t> sourceNow_{GameRotationVector},rateNow_{60};
    struct Control { Message message; std::uint64_t received; };
    Sensor& sensor_;
    Writer writer_;
    Listener listener_;
    Clock clock_;
    const std::array<std::uint8_t,16> nonce_,bootNonce_;
    mutable std::mutex mutex_;
    std::mutex latestMutex_;
    std::optional<Reading> latest_;
    Framer framer_;
    MenuKeys menuKeys_;
    Cancelled recenterCancelled_;
    MenuKeyOrder keyOrder_;
    bool menuKeysSelected_=false;
    std::uint64_t menuKeysReceived_=0;
    std::deque<Control> controls_;
    bool stopped_=false,selected_=false,resumed_=false,wasResumed_=false,lifecycleChanged_=true,recenterRequested_=false,receiverUnavailable_=false;
    bool protocolFailed_=false,sensorRunning_=false,haveIncoming_=false;
    std::atomic<bool> invalidReading_{false};
    Reason protocolReason_=Reason::InvalidMessage;
    std::uint32_t epoch_=0,sourceEpoch_=0;
    std::uint16_t rate_=60,source_=GameRotationVector,mounting_=1;
    std::uint64_t sequence_=0,lastIncoming_=0,nextPublish_=0,published_=0;
    std::optional<std::uint64_t> lastPublished_;
    // The rate line (RateMeter.hpp): poses sent, how late each went out, readings replaced unsent, due times with no
    // newer reading (counted once per due time).
    meter::Poses meter_;
    std::atomic<std::uint64_t> replaced_{0};
    std::uint64_t starvedDue_=0;
    bool send(Type type,const std::vector<std::uint8_t>& payload,std::uint64_t timeNs);
    void status(State state,Reason reason);
    void control(const Control& control);
    void select(const Message& message);
    void startSensor();
    void stopSensor();
    void closeLocked();
    void menuKey(const Control& control);
};
}
