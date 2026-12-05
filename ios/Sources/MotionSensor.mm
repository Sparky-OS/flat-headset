// SPDX-License-Identifier: GPL-3.0-or-later
#import "MotionSensor.h"
#import <CoreMotion/CoreMotion.h>
#include "../Session/Motion.hpp"
#include "../Session/SessionLog.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <time.h>
namespace flatheadset {
std::uint64_t motionClock(){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);}
namespace {
// Apple, "startDeviceMotionUpdates(using:to:withHandler:)": "Call availableAttitudeReferenceFrames() to determine
// which reference frames are currently available."
bool frameAvailable(CMAttitudeReferenceFrame frame){return ([CMMotionManager availableAttitudeReferenceFrames]&frame)!=0;}
class MotionSensor final : public pose::Sensor {
public:
    MotionSensor(std::function<void(const pose::Reading&)> offer,std::uint16_t displayRotation,std::string record)
        :offer_(std::move(offer)),record_(std::move(record)),displayRotation_(displayRotation) {
        manager_=[CMMotionManager new];queue_=[NSOperationQueue new];queue_.maxConcurrentOperationCount=1;queue_.name=@"iStereoVR motion";
    }
    ~MotionSensor() override {stop();}
    pose::Sources sources() const override {
        pose::Sources s;
        const bool motion=manager_.deviceMotionAvailable;
        s.game=motion && frameAvailable(CMAttitudeReferenceFrameXArbitraryZVertical);
        s.compass=motion && frameAvailable(CMAttitudeReferenceFrameXMagneticNorthZVertical);
        // "The maximum update frequency is hardware dependent, but is usually at least 100 Hz. If you specify an update
        // frequency greater than what the hardware supports, Core Motion uses the maximum frequency instead." Apple
        // gives no call that reads it, so 100 Hz is offered (our reading); the log measures the real rate.
        s.maximumHz=100;s.periodMicroseconds=10000;
        s.displayRotation=displayRotation_;
        s.platformVersion=static_cast<std::uint32_t>(NSProcessInfo.processInfo.operatingSystemVersion.majorVersion);
        return s;
    }
    bool start(std::uint16_t source,std::uint16_t rate,std::uint32_t sourceEpoch) override {
        const auto frame=source==pose::RotationVector?motion::Frame::XMagneticNorthZVertical:motion::Frame::XArbitraryZVertical;
        const CMAttitudeReferenceFrame reference=frame==motion::Frame::XMagneticNorthZVertical?CMAttitudeReferenceFrameXMagneticNorthZVertical:CMAttitudeReferenceFrameXArbitraryZVertical;
        if(!manager_.deviceMotionAvailable || !frameAvailable(reference) || !rate)return false;
        stop();
        {std::lock_guard<std::mutex> lock(mutex_);
            if(!record_.empty() && !file_){file_=std::fopen(record_.c_str(),"a");if(file_)std::fputs("# iStereoVR motion recorded on the phone: t, attitude xyzw, gravity xyz (g); no head path\n",file_);}
            count_=0;firstNs_=0;lastNs_=0;minGravity_=180;maxGravity_=0;}
        manager_.deviceMotionUpdateInterval=1.0/rate;
        SessionLog::shared().write("head tracking: Core Motion "+std::string(frame==motion::Frame::XArbitraryZVertical?"xArbitraryZVertical":"xMagneticNorthZVertical")+
            " at "+std::to_string(rate)+" Hz for source "+std::to_string(source)+", epoch "+std::to_string(sourceEpoch));
        auto offer=offer_;
        [manager_ startDeviceMotionUpdatesUsingReferenceFrame:reference toQueue:queue_ withHandler:^(CMDeviceMotion* m,NSError* error){
            if(error || !m)return;
            const auto q=m.attitude.quaternion;const motion::Quaternion attitude{q.x,q.y,q.z,q.w};
            pose::Reading r;r.xyzw=motion::toWire(attitude,frame);r.timeNs=motion::timestampNs(m.timestamp);r.sourceEpoch=sourceEpoch;
            r.accuracy=motion::accuracy(frame,frame==motion::Frame::XMagneticNorthZVertical?static_cast<int>(m.magneticField.accuracy):INT_MIN);
            note(m,attitude);
            offer(r);
        }];
        return true;
    }
    void stop() override {
        if(manager_.deviceMotionActive)[manager_ stopDeviceMotionUpdates];
        std::lock_guard<std::mutex> lock(mutex_);
        if(count_)summary();
        if(file_){std::fclose(file_);file_=nullptr;}
        count_=0;
    }
private:
    std::function<void(const pose::Reading&)> offer_;
    std::string record_;
    std::uint16_t displayRotation_;
    CMMotionManager* manager_;
    NSOperationQueue* queue_;
    std::mutex mutex_;
    std::FILE* file_=nullptr;
    std::uint64_t count_=0,firstNs_=0,lastNs_=0;
    double minGravity_=180,maxGravity_=0;
    // The direction test of Session/Motion.hpp, a result for the log: the same reading's gravity turned into the
    // world must point down, so the angle stays near 0 when the attitude is device to reference.
    void note(CMDeviceMotion* m,const motion::Quaternion& attitude) {
        const motion::Quaternion forLog=attitude;const std::array<double,3> gravity{m.gravity.x,m.gravity.y,m.gravity.z};
        const double angle=motion::gravityAngle(forLog,gravity,true);
        std::lock_guard<std::mutex> lock(mutex_);
        const auto now=motion::timestampNs(m.timestamp);if(!firstNs_)firstNs_=now;lastNs_=now;++count_;
        if(std::isfinite(angle)){minGravity_=std::min(minGravity_,angle);maxGravity_=std::max(maxGravity_,angle);}
        if(file_)std::fprintf(file_,"%.9f %.9f %.9f %.9f %.9f %.9f %.9f %.9f\n",m.timestamp,attitude[0],attitude[1],attitude[2],attitude[3],gravity[0],gravity[1],gravity[2]);
        if(count_%600==0)summary();
    }
    void summary() {
        const double seconds=lastNs_>firstNs_?(lastNs_-firstNs_)/1e9:0;
        char line[256];
        std::snprintf(line,sizeof(line),"head tracking: %llu Core Motion readings, %.1f per second; gravity against the device-to-reference reading %.2f to %.2f degrees",
            static_cast<unsigned long long>(count_),seconds>0?(count_-1)/seconds:0.0,minGravity_,maxGravity_);
        SessionLog::shared().write(line);
    }
};
}
std::shared_ptr<pose::Sensor> makeMotionSensor(std::function<void(const pose::Reading&)> offer,std::uint16_t displayRotation,std::string record) {
    return std::make_shared<MotionSensor>(std::move(offer),displayRotation,std::move(record));
}
}
