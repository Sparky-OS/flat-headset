// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The host's stand-in for Core Motion: a motion file (make_head_motion.py) replayed on the host's clock through the
// same mapping the phone uses (Session/Motion.hpp). Faults for the red controls: quaternions sent w first, or turned
// the other way (reference to device).
#include "../Session/Motion.hpp"
#include "../Session/Pose.hpp"
#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace flatheadset::test {
struct MotionSample { double t; motion::Quaternion attitude; std::array<double,3> gravity; motion::Quaternion canonical; };
inline std::vector<MotionSample> readMotion(const std::string& path) {
    std::ifstream in(path);if(!in)throw std::runtime_error("cannot read "+path);
    std::vector<MotionSample> out;std::string line;
    while(std::getline(in,line)) {
        if(line.empty() || line[0]=='#')continue;
        std::istringstream fields(line);MotionSample s{};
        fields>>s.t>>s.attitude[0]>>s.attitude[1]>>s.attitude[2]>>s.attitude[3]>>s.gravity[0]>>s.gravity[1]>>s.gravity[2]
              >>s.canonical[0]>>s.canonical[1]>>s.canonical[2]>>s.canonical[3];
        if(!fields)throw std::runtime_error("malformed motion line: "+line);
        out.push_back(s);
    }
    if(out.size()<2)throw std::runtime_error("motion file too short: "+path);
    return out;
}
enum class Fault { None, WFirst, Inverse };
class FixtureSensor : public pose::Sensor {
public:
    FixtureSensor(std::vector<MotionSample> samples,Fault fault=Fault::None,pose::Sources offered={true,false,100,10000,3,17})
        :samples_(std::move(samples)),fault_(fault),offered_(offered) {}
    pose::Sources sources() const override {return offered_;}
    bool start(std::uint16_t source,std::uint16_t,std::uint32_t epoch) override {
        std::lock_guard<std::mutex> lock(mutex_);
        if(source!=pose::GameRotationVector)return false;
        // One timeline for the whole run, as a head keeps moving: a restart skips to the samples due from now on.
        running_=true;epoch_=epoch;resync_=started_;++starts_;return true;
    }
    void stop() override {std::lock_guard<std::mutex> lock(mutex_);running_=false;}
    // Offer every sample due by NOW (the phone's clock): the newest one ends in the client's slot, as Core Motion's
    // handler would overwrite it. The file repeats; its first sample is stamped when the sensor starts.
    // TARGET is the pose client itself (tests) or the session's PoseLink (the rig).
    template<class Target> void feed(Target& client,std::uint64_t now) {
        std::lock_guard<std::mutex> lock(mutex_);
        if(!running_)return;
        if(!started_){started_=true;origin_=now;}
        const double period=samples_.back().t+(samples_[1].t-samples_[0].t);
        const double step=samples_[1].t-samples_[0].t;
        if(resync_){resync_=false;next_=static_cast<std::uint64_t>(std::ceil((now-origin_)/1e9/step));}
        for(;;) {
            const auto& s=samples_[next_%samples_.size()];
            const std::uint64_t at=origin_+static_cast<std::uint64_t>(std::llround((s.t+period*static_cast<double>(next_/samples_.size()))*1e9));
            if(at>now)break;
            pose::Reading r;r.timeNs=at;r.accuracy=motion::accuracy(motion::Frame::XArbitraryZVertical);r.sourceEpoch=epoch_;
            auto q=s.attitude;
            if(fault_==Fault::Inverse)q=motion::conjugate(q);
            r.xyzw=motion::toWire(q,motion::Frame::XArbitraryZVertical);
            if(fault_==Fault::WFirst)r.xyzw={r.xyzw[3],r.xyzw[0],r.xyzw[1],r.xyzw[2]};
            client.offer(r);++next_;++offered_count_;
        }
    }
    // The canonical head orientation the file says belongs to a reading stamped AT (nanoseconds on the phone's clock).
    const MotionSample* sampleAt(std::uint64_t at) const {
        std::lock_guard<std::mutex> lock(mutex_);
        if(!started_ || at<origin_)return nullptr;
        const double step=samples_[1].t-samples_[0].t;
        const auto index=static_cast<std::size_t>(std::llround((at-origin_)/1e9/step));
        return &samples_[index%samples_.size()];
    }
    unsigned starts() const {std::lock_guard<std::mutex> lock(mutex_);return starts_;}
    std::uint64_t offered() const {std::lock_guard<std::mutex> lock(mutex_);return offered_count_;}
    bool running() const {std::lock_guard<std::mutex> lock(mutex_);return running_;}
private:
    std::vector<MotionSample> samples_;
    Fault fault_;
    pose::Sources offered_;
    mutable std::mutex mutex_;
    bool running_=false,started_=false,resync_=false;
    std::uint32_t epoch_=0;
    std::uint64_t origin_=0,next_=0,offered_count_=0;
    unsigned starts_=0;
};
// The angle in degrees between two orientations (sign of the quaternion ignored).
inline double angleBetween(const motion::Quaternion& a,const motion::Quaternion& b) {
    double d=std::fabs(a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3]);
    return 2*std::acos(std::min(1.0,d))*180.0/M_PI;
}
}
