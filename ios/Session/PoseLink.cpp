// SPDX-License-Identifier: GPL-3.0-or-later
#include "PoseLink.hpp"
#include "SessionLog.hpp"
#include <chrono>
#include <random>
#ifdef __APPLE__
#include <pthread.h>
#endif
namespace flatheadset {
namespace {
std::array<std::uint8_t,16> randomBytes() {
    std::random_device device;std::array<std::uint8_t,16> out{};
    for(auto& b:out)b=static_cast<std::uint8_t>(device());
    return out;
}
}
PoseLink::PoseLink(std::shared_ptr<pose::Sensor> sensor,pose::Client::Clock clock,Listener listener)
    :sensor_(std::move(sensor)),clock_(std::move(clock)),listener_(std::move(listener)),bootNonce_(randomBytes()) {
    listener_(pose::State::Pending,pose::Reason::None,pose::GameRotationVector,60);
    worker_=std::thread([this]{run();});
}
PoseLink::~PoseLink(){stop();}
void PoseLink::setMenuKeys(pose::Client::MenuKeys keys){std::lock_guard<std::mutex> lock(mutex_);menuKeys_=std::move(keys);}
void PoseLink::setRecenterCancelled(pose::Client::Cancelled cancelled){std::lock_guard<std::mutex> lock(mutex_);recenterCancelled_=std::move(cancelled);}
bool PoseLink::opened(const void* channel,Writer writer) {
    std::shared_ptr<pose::Client> client;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(stopped_ || !channel)return false;
        if(channel_.load() && client_ && !client_->closed()){SessionLog::shared().write("head tracking: a second pose channel was ignored");return false;}
        channelSeen_=true;channel_=channel;
        {std::lock_guard<std::mutex> write(writeMutex_);writer_=std::move(writer);}
        auto sent=[this](const std::vector<std::uint8_t>& m){std::lock_guard<std::mutex> write(writeMutex_);return writer_ && writer_(m);};
        auto told=[this](pose::State s,pose::Reason r){
            std::uint16_t source=pose::GameRotationVector,rate=60;
            // Called under the client's lock: only its lock-free selection may be read here.
            if(auto c=std::atomic_load(&client_)){const auto f=c->selection();if(f.selected){source=f.source;rate=f.rate;}}
            listener_(s,r,source,rate);
        };
        client=std::make_shared<pose::Client>(*sensor_,sent,told,clock_,randomBytes(),bootNonce_);
        if(menuKeys_)client->acceptMenuKeys(menuKeys_);
        if(recenterCancelled_)client->onRecenterCancelled(recenterCancelled_);
        client->setResumed(resumed_);
        std::atomic_store(&client_,client);
    }
    SessionLog::shared().write("head tracking: the computer opened the pose channel");
    client->open();
    wake_.notify_all();
    return true;
}
void PoseLink::received(const void* channel,const std::uint8_t* data,std::size_t size) {
    if(!channel || channel!=channel_.load())return;
    if(auto c=std::atomic_load(&client_))c->receive(data,size,clock_());
}
void PoseLink::closed(const void* channel) {
    if(!channel || channel!=channel_.load())return;
    // The channel is about to be freed: no write may reach it after this.
    {std::lock_guard<std::mutex> write(writeMutex_);writer_=nullptr;channel_=nullptr;}
    auto c=std::atomic_load(&client_);
    // The phone's own: head tracking stopped (State Stopped; continuation 11); the menu stays usable (continuation 12).
    if(c && !c->closed()){c->close();listener_(pose::State::Stopped,pose::Reason::PeerDisconnected,c->facts().source,c->facts().rate);}
    SessionLog::shared().write("head tracking: the pose channel closed");
}
void PoseLink::connected(bool value) {
    std::lock_guard<std::mutex> lock(mutex_);
    connected_=value;
    if(value){deadline_=clock_()+5000000000ULL;}
    else if(!stopped_){listener_(pose::State::Unavailable,pose::Reason::PeerDisconnected,pose::GameRotationVector,60);}
    wake_.notify_all();
}
void PoseLink::setResumed(bool resumed) {
    {std::lock_guard<std::mutex> lock(mutex_);resumed_=resumed;}
    if(auto c=std::atomic_load(&client_))c->setResumed(resumed);
}
pose::RecenterAnswer PoseLink::requestRecenter() {
    if(auto c=std::atomic_load(&client_))return c->requestRecenter();
    return pose::RecenterAnswer::NoChannel;
}
void PoseLink::offer(const pose::Reading& reading){if(auto c=std::atomic_load(&client_))c->offer(reading);}
pose::Client::Facts PoseLink::facts() const {auto c=std::atomic_load(&client_);return c?c->facts():pose::Client::Facts{};}
void PoseLink::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if(stopped_ && !worker_.joinable())return;
        stopped_=true;
    }
    wake_.notify_all();
    if(worker_.joinable() && worker_.get_id()!=std::this_thread::get_id())worker_.join();
    {std::lock_guard<std::mutex> write(writeMutex_);writer_=nullptr;}
    if(auto c=std::atomic_load(&client_))c->close();
}
void PoseLink::run() {
#ifdef __APPLE__
    // Row 1091: this worker sends the head's position at the rate the computer selected, work the person waits on; a
    // thread the app starts says so itself (Apple, "Prioritize Work with Quality of Service Classes", Listing 4-9).
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE,0);
#endif
    std::unique_lock<std::mutex> lock(mutex_);
    while(!stopped_) {
        wake_.wait_for(lock,std::chrono::milliseconds(2));
        if(stopped_)break;
        // Connected for 5 s and the computer opened no pose channel. The phone cannot tell why, so the band says the
        // generic "Head tracking unavailable", on both phones (REVIEW-c10); "PC pose receiver unavailable" stays for the
        // computer's own state 3 reason 6.
        if(connected_ && !channelSeen_ && deadline_ && clock_()>=deadline_) {
            deadline_=0;
            SessionLog::shared().write("head tracking: no pose channel 5 s after the desktop connected");
            listener_(pose::State::Unavailable,pose::Reason::None,pose::GameRotationVector,60);
        }
        auto c=std::atomic_load(&client_);
        if(!c)continue;
        lock.unlock();c->pump();lock.lock();
    }
}
}
