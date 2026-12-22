// SPDX-License-Identifier: GPL-3.0-or-later
#include "Pose.hpp"
#include "SessionLog.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace flatheadset::pose {
namespace {
std::uint64_t get(const std::uint8_t* p,std::size_t n){std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::uint64_t(p[i])<<(8*i);return v;}
void put(std::vector<std::uint8_t>& p,std::size_t at,std::uint64_t v,std::size_t n){for(std::size_t i=0;i<n;++i)p[at+i]=static_cast<std::uint8_t>(v>>(8*i));}
void putFloat(std::vector<std::uint8_t>& p,std::size_t at,float f){std::uint32_t v;std::memcpy(&v,&f,4);put(p,at,v,4);}
// Strict UTF-8, as PoseWire decodes a status text with REPORT on malformed input.
bool utf8(const std::uint8_t* p,std::size_t n) {
    std::size_t i=0;
    while(i<n) {
        const std::uint8_t lead=p[i++];if(lead<0x80)continue;
        unsigned count;std::uint32_t cp;
        if(lead>=0xc2 && lead<=0xdf){count=1;cp=lead&0x1f;}else if(lead>=0xe0 && lead<=0xef){count=2;cp=lead&0x0f;}
        else if(lead>=0xf0 && lead<=0xf4){count=3;cp=lead&7;}else return false;
        const unsigned length=count;if(i+count>n)return false;
        while(count--){const auto c=p[i++];if((c&0xc0)!=0x80)return false;cp=(cp<<6)|(c&0x3f);}
        if((length==2 && cp<0x800) || (length==3 && cp<0x10000) || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff))return false;
    }
    return true;
}
}
std::vector<std::uint8_t> encode(Type type,std::uint32_t epoch,std::uint64_t sequence,std::uint64_t timeNs,const std::vector<std::uint8_t>& payload) {
    if(payload.size()>MaxMessage-32)throw std::invalid_argument("Message exceeds v1 limit");
    std::vector<std::uint8_t> out(32+payload.size());
    std::memcpy(out.data(),"SDP1",4);put(out,4,1,2);put(out,6,static_cast<std::uint16_t>(type),2);put(out,8,out.size(),4);
    put(out,12,epoch,4);put(out,16,sequence,8);put(out,24,timeNs,8);
    if(!payload.empty())std::memcpy(out.data()+32,payload.data(),payload.size());
    return out;
}
bool Framer::feed(const std::uint8_t* data,std::size_t size,std::vector<Message>& out,bool& unsupported) {
    unsupported=false;
    if(failed_)return false;
    std::size_t pos=0,count=0;
    while(pos<size) {
        const std::size_t n=std::min(expected_-used_,size-pos);
        std::memcpy(storage_.data()+used_,data+pos,n);used_+=n;pos+=n;
        if(used_!=expected_)continue;
        const auto* h=storage_.data();
        if(expected_==32) {
            if(std::memcmp(h,"SDP1",4)!=0){failed_=true;return false;}
            if(get(h+4,2)!=1){failed_=unsupported=true;return false;}
            expected_=static_cast<std::size_t>(get(h+8,4));
            if(expected_<32 || expected_>MaxMessage){failed_=true;return false;}
            if(expected_>32)continue;
        }
        const auto type=static_cast<std::uint16_t>(get(h+6,2));
        const std::size_t length=expected_-32;const auto* p=h+32;
        const bool menuKey=menuKeys_ && type==MenuKeyType;
        const bool direction=type==2 || type==4 || type==6 || menuKey;
        const bool sized=(type==2 && length==64) || (type==4 && length==8) || (type==6 && length>=8 && length<=520) || (menuKey && length==MenuKeyPayloadSize);
        if(!direction || !sized){failed_=true;return false;}
        if(menuKey && !menuKeyValid(p,length)){failed_=true;return false;}
        if(type==6 && (get(p,2)>5 || get(p+2,2)>12 || get(p+4,4)!=length-8 || !utf8(p+8,length-8))){failed_=true;return false;}
        out.push_back({static_cast<Type>(type),static_cast<std::uint32_t>(get(h+12,4)),get(h+16,8),get(h+24,8),std::vector<std::uint8_t>(p,p+length)});
        used_=0;expected_=32;
        if(++count>128){failed_=true;return false;}
    }
    return true;
}
bool validQuaternion(const std::array<float,4>& q) {
    double sum=0;for(float f:q){if(!std::isfinite(f))return false;sum+=double(f)*f;}
    return sum>=.99*.99 && sum<=1.01*1.01;
}
StatusText statusText(State state,Reason reason) {
    switch(reason) {
        case Reason::NoSensor:return StatusText::NoSensor;
        case Reason::UnsupportedVersion:return StatusText::Version;
        case Reason::PermissionDenied:return StatusText::Denied;
        case Reason::TrackerUnavailable:return StatusText::PcMissing;
        case Reason::TimingUnavailable:return StatusText::Timing;
        case Reason::StaleInput:return state==State::Unavailable?StatusText::Lost:StatusText::Stale;
        case Reason::InvalidMessage:return StatusText::Invalid;
        case Reason::CalibrationRequired: case Reason::SensorRestarted:return StatusText::Recenter;
        // "PC disconnected" only when the RDP session ended (PoseLink::connected(false), Unavailable); the pose channel
        // ending while the picture may go on is "Head tracking stopped" (row 762i, continuation 12, settled points 3, 5).
        case Reason::PeerDisconnected:return state==State::Unavailable?StatusText::Disconnected:StatusText::Stopped;
        default:break;
    }
    switch(state) {
        case State::Active:return StatusText::Active;
        case State::Paused:return StatusText::Paused;
        case State::Unavailable: case State::Error:return StatusText::Unavailable;
        case State::Stopped:return StatusText::Stopped;
        default:return StatusText::Pending;
    }
}
Client::Client(Sensor& sensor,Writer writer,Listener listener,Clock clock,std::array<std::uint8_t,16> nonce,std::array<std::uint8_t,16> bootNonce)
    :sensor_(sensor),writer_(std::move(writer)),listener_(std::move(listener)),clock_(std::move(clock)),nonce_(nonce),bootNonce_(bootNonce) {}
Client::~Client(){close();}
bool Client::send(Type type,const std::vector<std::uint8_t>& payload,std::uint64_t timeNs) {
    if(stopped_)return false;
    const bool written=writer_(encode(type,epoch_,sequence_++,timeNs,payload));
    // The channel's write failed (its close came first, or FreeRDP refused it): head tracking stopped. When the RDP session
    // itself ended, PoseLink::connected(false) says "PC disconnected" (continuation 12, settled point 3).
    if(!written){listener_(State::Stopped,Reason::PeerDisconnected);closeLocked();}
    return written;
}
void Client::status(State state,Reason reason) {
    listener_(state,reason);
    std::vector<std::uint8_t> p(8);put(p,0,static_cast<std::uint16_t>(state),2);put(p,2,static_cast<std::uint16_t>(reason),2);
    send(Type::Status,p,clock_());
}
void Client::acceptMenuKeys(MenuKeys keys) {
    std::lock_guard<std::mutex> lock(mutex_);
    menuKeys_=std::move(keys);framer_.acceptMenuKeys(static_cast<bool>(menuKeys_));
}
void Client::onRecenterCancelled(Cancelled cancelled){std::lock_guard<std::mutex> lock(mutex_);recenterCancelled_=std::move(cancelled);}
void Client::open() {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto s=sensor_.sources();
    const std::uint32_t mask=(s.game?1u:0u)|(s.compass?2u:0u);
    // Capabilities: head pose when a fused source exists (today's bit 0), and the menu keys when the menu takes them.
    const std::uint64_t capabilities=(mask?CapabilityHeadPose:0)|(menuKeys_?CapabilityMenuKeys:0);
    std::vector<std::uint8_t> p(64);
    std::memcpy(p.data(),nonce_.data(),16);put(p,16,capabilities,8);put(p,24,mask,4);
    put(p,28,mask?std::min<std::uint16_t>(s.maximumHz,120):0,2);put(p,30,s.displayRotation&3,2);put(p,32,mask?s.periodMicroseconds:0,4);
    put(p,36,MaxMessage,4);put(p,40,s.platformVersion,4);put(p,44,0,2);put(p,46,0,2);std::memcpy(p.data()+48,bootNonce_.data(),16);
    listener_(State::Pending,Reason::None);
    send(Type::Hello,p,clock_());
    SessionLog::shared().write("head tracking: HELLO sources="+std::to_string(mask)+" maximumHz="+std::to_string(mask?s.maximumHz:0)
        +" capabilities="+std::to_string(capabilities)+(menuKeys_?" (menu keys offered)":""));
    if(!mask)listener_(State::Unavailable,Reason::NoSensor);
}
bool Client::receive(const std::uint8_t* data,std::size_t size,std::uint64_t receivedNs) {
    std::lock_guard<std::mutex> lock(mutex_);
    if(stopped_)return false;
    std::vector<Message> messages;bool unsupported=false;
    if(!framer_.feed(data,size,messages,unsupported)) {
        protocolReason_=unsupported?Reason::UnsupportedVersion:Reason::InvalidMessage;protocolFailed_=true;return false;
    }
    for(auto& m:messages) {
        if(controls_.size()>=16){protocolReason_=Reason::InvalidMessage;protocolFailed_=true;return false;} // Control queue full.
        controls_.push_back({std::move(m),receivedNs});
    }
    return true;
}
void Client::select(const Message& m) {
    const auto* p=m.payload.data();
    const auto hz=static_cast<std::uint16_t>(get(p+40,2)),source=static_cast<std::uint16_t>(get(p+42,2));
    const auto mounting=static_cast<std::uint16_t>(get(p+48,2));
    // Capabilities: head pose, as today; with the menu keys too only when this phone offered them.
    const auto capabilities=get(p+32,8);
    const bool capable=capabilities==CapabilityHeadPose || (menuKeys_ && capabilities==(CapabilityHeadPose|CapabilityMenuKeys));
    if(selected_ || m.epoch==0 || get(p+52,4)!=m.epoch || std::memcmp(p+16,nonce_.data(),16)!=0 || !capable || get(p+44,2)!=100
       || get(p+46,2)!=250 || mounting>3 || get(p+50,2)!=1 || get(p+56,8)!=0 || (hz!=30 && hz!=60 && hz!=90 && hz!=120)
       || (source!=GameRotationVector && source!=RotationVector))throw std::invalid_argument("Invalid selection");
    epoch_=m.epoch;
    const auto s=sensor_.sources();
    const bool present=source==GameRotationVector?s.game:s.compass;
    if(!present || s.maximumHz<hz){status(State::Unavailable,Reason::NoSensor);closeLocked();return;}
    rate_=hz;source_=source;mounting_=mounting;selected_=true;lifecycleChanged_=true;menuKeysSelected_=(capabilities&CapabilityMenuKeys)!=0;
    rateNow_=hz;sourceNow_=source;selectedNow_=true;
    SessionLog::shared().write("head tracking: SELECT epoch="+std::to_string(epoch_)+" source="+std::to_string(source_)+" rate="+std::to_string(rate_)+" mount="+std::to_string(mounting_)
        +" capabilities="+std::to_string(capabilities)+(menuKeys_?(menuKeysSelected_?" (the computer sends menu keys)":" (the computer sends no menu keys)"):""));
    status(resumed_?State::Active:State::Paused,Reason::None);
}
void Client::control(const Control& c) {
    const auto& m=c.message;
    if(haveIncoming_ && m.sequence<=lastIncoming_)throw std::invalid_argument("Sequence replay");
    lastIncoming_=m.sequence;haveIncoming_=true;
    if(m.type==Type::Select){select(m);return;}
    if(m.type==Type::Status && !selected_ && m.epoch==0) {
        const auto state=static_cast<State>(get(m.payload.data(),2));const auto reason=static_cast<Reason>(get(m.payload.data()+2,2));
        listener_(endsHeadTracking(state,reason)?state:State::Stopped,reason);closeLocked();return;
    }
    if(!selected_ || m.epoch!=epoch_)throw std::invalid_argument("Epoch mismatch");
    if(m.type==Type::ClockRequest) {
        const std::uint64_t t2=clock_();
        std::vector<std::uint8_t> p(24);put(p,0,get(m.payload.data(),8),8);put(p,8,c.received,8);put(p,16,t2,8);
        send(Type::ClockResponse,p,t2);
    } else if(m.type==Type::Status) {
        const auto state=static_cast<State>(get(m.payload.data(),2));const auto reason=static_cast<Reason>(get(m.payload.data()+2,2));
        receiverUnavailable_=state==State::Unavailable && reason==Reason::TrackerUnavailable;
        // Even if the receiver is back in the same batch of messages (the Android arm's rule).
        if(receiverUnavailable_ && recenterRequested_) {
            recenterRequested_=false;
            SessionLog::shared().write("menu: recenter cancelled before it was sent: PC pose receiver unavailable");
            if(recenterCancelled_)recenterCancelled_();
        }
        listener_(state,reason);
        if(state==State::Error || state==State::Stopped)closeLocked();
    } else if(m.type==Type::MenuKey) {
        menuKey(c);
    }
}
// A MENU_KEY under the session's epoch (checked above): only in a session whose SELECT chose the menu keys, each key's
// pressed and released in turn. The menu times holds itself, from these arrivals.
void Client::menuKey(const Control& c) {
    const auto* p=c.message.payload.data();
    if(!menuKeysSelected_)throw std::invalid_argument("Menu key in a session that did not choose them");
    const auto key=menuKeyCode(p);const auto state=menuKeyState(p);
    if(!keyOrder_.accept(key,state))throw std::invalid_argument("Menu key pressed twice, or released or cancelled when not pressed");
    ++menuKeysReceived_;
    const bool pressed=state==MenuKeyState::Pressed,cancelled=state==MenuKeyState::Cancelled;
    SessionLog::shared().write(std::string("head tracking: menu key ")+(key==MenuKeyCode::Up?"up":"down")
        +(pressed?" pressed":cancelled?" cancelled (no press, no hold)":" released")+" (from the computer)");
    menuKeys_({key,pressed,cancelled,c.received});
}
void Client::startSensor() {
    stopSensor();
    const std::uint32_t source=++sourceEpoch_;
    {std::lock_guard<std::mutex> lock(latestMutex_);latest_.reset();}
    if(!sensor_.start(source_,rate_,source)){status(State::Unavailable,Reason::NoSensor);closeLocked();return;}
    sensorRunning_=true;
    SessionLog::shared().write("head tracking: sensor started, source "+std::to_string(source_)+", epoch "+std::to_string(source)+", "+std::to_string(rate_)+" Hz");
}
void Client::stopSensor() {
    if(sensorRunning_)sensor_.stop();
    sensorRunning_=false;
    std::lock_guard<std::mutex> lock(latestMutex_);latest_.reset();
}
void Client::pump() {
    std::lock_guard<std::mutex> lock(mutex_);
    if(stopped_)return;
    if(invalidReading_.exchange(false)){protocolFailed_=true;protocolReason_=Reason::InvalidMessage;}
    if(protocolFailed_){status(State::Error,protocolReason_);closeLocked();return;}
    try {
        for(int i=0;i<16 && !controls_.empty() && !stopped_;++i){const auto c=std::move(controls_.front());controls_.pop_front();control(c);}
        if(stopped_)return;
        if(selected_ && lifecycleChanged_) {
            lifecycleChanged_=false;
            if(resumed_ && (!wasResumed_ || !sensorRunning_)){startSensor();if(stopped_)return;status(State::Active,Reason::None);}
            else if(!resumed_ && wasResumed_){stopSensor();status(State::Paused,Reason::None);}
            wasResumed_=resumed_;
        }
        if(stopped_)return;
        if(selected_ && recenterRequested_){recenterRequested_=false;status(State::Pending,Reason::CalibrationRequired);}
        const std::uint64_t now=clock_();
        if(selected_ && resumed_ && !stopped_ && now>=nextPublish_) {
            std::optional<Reading> reading;
            {std::lock_guard<std::mutex> hold(latestMutex_);reading.swap(latest_);}
            // Android's test as written: fresh when at most 100 ms old (a reading stamped after NOW counts as fresh there too).
            if(reading && (!lastPublished_ || reading->timeNs>*lastPublished_) && (now<reading->timeNs || now-reading->timeNs<=100000000ULL)
               && reading->sourceEpoch==sourceEpoch_) {
                std::vector<std::uint8_t> p(32);
                for(int i=0;i<4;++i)putFloat(p,i*4,reading->xyzw[i]);
                put(p,16,source_,2);put(p,18,static_cast<std::uint16_t>(reading->accuracy),2);
                put(p,20,source_==GameRotationVector?3:1,4);put(p,24,reading->sourceEpoch,4);put(p,28,mounting_,4);
                if(send(Type::Pose,p,reading->timeNs)) {
                    lastPublished_=reading->timeNs;
                    // The next pose is due one period after this one was due, not after it went out: the worker's 2 ms
                    // wait and the scheduler would otherwise add to every period (row 1091: the rig's receiver sent
                    // 1,618 poses in a 30 s row for 60 selected). A pose a period or more late starts the schedule
                    // again from now, so a late worker never sends a burst.
                    const std::uint64_t period=1000000000ULL/rate_,due=nextPublish_?nextPublish_:now;
                    nextPublish_=now-due<period?due+period:now+period;
                    meter_.published(now,due);
                    if(++published_%300==0)SessionLog::shared().write(meter_.line(rate_,replaced_.load()));
                }
            } else if(starvedDue_!=nextPublish_) {
                starvedDue_=nextPublish_;meter_.starved();
            }
        }
    } catch(const std::exception& error) {
        SessionLog::shared().write(std::string("head tracking: the channel failed: ")+error.what());
        status(State::Error,Reason::InvalidMessage);closeLocked();
    }
}
void Client::setResumed(bool resumed) {
    std::lock_guard<std::mutex> lock(mutex_);
    resumed_=resumed;lifecycleChanged_=true;
    if(!resumed)stopSensor(); // Released at once, even if the worker is late.
}
RecenterAnswer Client::requestRecenter() {
    std::lock_guard<std::mutex> lock(mutex_);
    if(stopped_)return RecenterAnswer::Closed;
    if(!selected_)return RecenterAnswer::NotSelected;
    if(receiverUnavailable_)return RecenterAnswer::ReceiverUnavailable;
    recenterRequested_=true;return RecenterAnswer::Requested;
}
const char* recenterAnswerName(RecenterAnswer answer) {
    switch(answer) {
        case RecenterAnswer::Requested:return "requested";
        case RecenterAnswer::NoChannel:return "no pose channel is live";
        case RecenterAnswer::Closed:return "the pose channel's client closed";
        case RecenterAnswer::NotSelected:return "the computer has not selected the stream yet";
        case RecenterAnswer::ReceiverUnavailable:return "the computer's pose receiver is unavailable";
    }
    return "unknown";
}
void Client::offer(const Reading& reading) {
    // An invalid reading clears the slot and fails the channel at the next pump (Android: latest.clear, protocolFailed).
    std::lock_guard<std::mutex> lock(latestMutex_);
    if(!validQuaternion(reading.xyzw) || reading.accuracy< -1 || reading.accuracy>3){latest_.reset();invalidReading_=true;return;}
    if(latest_)++replaced_; // The handler's newer reading takes the slot of one not sent yet.
    latest_=reading;
}
void Client::closeLocked() {
    if(stopped_)return;
    stopped_=true;stopSensor();controls_.clear();
    // A key the computer pressed and never released acts neither as a press nor as a hold.
    for(const auto key:{MenuKeyCode::Up,MenuKeyCode::Down})
        if(menuKeys_ && keyOrder_.down(key)){menuKeys_({key,false,true,clock_()});SessionLog::shared().write("head tracking: a menu key pressed on the computer was cancelled with the channel");}
    keyOrder_.reset();
    if(meter_.count())SessionLog::shared().write(meter_.line(rate_,replaced_.load()));
    SessionLog::shared().write("head tracking: channel stopped, sensor released, "+std::to_string(published_)+" poses sent");
}
void Client::close(){std::lock_guard<std::mutex> lock(mutex_);closeLocked();}
bool Client::closed() const {std::lock_guard<std::mutex> lock(mutex_);return stopped_;}
Client::Facts Client::facts() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return {selected_,source_,rate_,mounting_,epoch_,sourceEpoch_,published_,static_cast<bool>(menuKeys_),menuKeysSelected_,menuKeysReceived_};
}
}
