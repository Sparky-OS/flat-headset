// SPDX-License-Identifier: GPL-3.0-or-later
#include "Frames.hpp"
#include "PictureFit.hpp"
#include <cstring>
#include <limits>
#include <stdexcept>
namespace flatheadset {
Frames::Frames(uint32_t w,uint32_t h):width_(w),height_(h) {
    if(w<2 || w%2 || h<1 || w>7680 || h>4320)throw std::runtime_error("Invalid native frame extent");
}
bool Frames::publish(const uint8_t* p,size_t size,size_t stride,uint32_t w,uint32_t h,uint64_t* published) noexcept {
    try {
        if(published)*published=0;
        const size_t row=static_cast<size_t>(width_)*4;
        // A desktop of another size than the panel (a server whose stream follows a mode change, row 1034): each eye is
        // fitted in its half by one factor, centred, black around it, as the HEVC path does (PictureFit.hpp).
        if(p && (w!=width_ || h!=height_))return publishFitted(p,size,stride,w,h,published);
        if(!p || w!=width_ || h!=height_ || stride<row || stride>std::numeric_limits<size_t>::max()/height_ || size<stride*height_)return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!active_)return false;
        if(paused_)return true;
        auto frame=std::make_shared<Frame>();frame->width=w;frame->height=h;frame->sequence=++sequence_;
        frame->pixels.resize(row*height_);
        for(size_t y=0;y<height_;++y)std::memcpy(frame->pixels.data()+y*row,p+y*stride,row);
        // One pending complete frame. Replacing it cannot mutate a frame already in use.
        if(published)*published=frame->sequence;
        pending_=std::move(frame);return true;
    }catch(...){return false;}
}
bool Frames::publishFitted(const uint8_t* p,size_t size,size_t stride,uint32_t w,uint32_t h,uint64_t* published) noexcept {
    try {
        EyeFit fit;
        if(!fitEye(w,h,width_,height_,fit) || stride<static_cast<size_t>(w)*4 || stride>std::numeric_limits<size_t>::max()/h || size<stride*h)return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!active_)return false;
        if(paused_)return true;
        const size_t row=static_cast<size_t>(width_)*4;const uint32_t eye=w/2,half=width_/2;
        auto frame=std::make_shared<Frame>();frame->width=width_;frame->height=height_;frame->sequence=++sequence_;
        frame->pixels.assign(row*height_,0);
        for(size_t i=3;i<frame->pixels.size();i+=4)frame->pixels[i]=255;
        for(uint32_t e=0;e<2;++e)for(int y=0;y<fit.height;++y) {
            const uint32_t sy=std::min(h-1,static_cast<uint32_t>((y+0.5)/fit.scale));
            const uint8_t* from=p+sy*stride+static_cast<size_t>(e)*eye*4;
            uint8_t* to=frame->pixels.data()+static_cast<size_t>(fit.y+y)*row+(static_cast<size_t>(e)*half+fit.x)*4;
            for(int x=0;x<fit.width;++x)std::memcpy(to+static_cast<size_t>(x)*4,from+static_cast<size_t>(std::min(eye-1,static_cast<uint32_t>((x+0.5)/fit.scale)))*4,4);
        }
        if(published)*published=frame->sequence;
        pending_=std::move(frame);return true;
    }catch(...){return false;}
}
std::shared_ptr<const Frame> Frames::take(){
    std::lock_guard<std::mutex> lock(mutex_);
    if(pending_){taken_=pending_->sequence;takenChanged_.notify_all();}
    return std::move(pending_);
}
bool Frames::waitTaken(uint64_t sequence,std::chrono::milliseconds limit){
    std::unique_lock<std::mutex> lock(mutex_);
    return takenChanged_.wait_for(lock,limit,[&]{return !active_ || taken_>=sequence;}) && active_;
}
void Frames::pause(){std::lock_guard<std::mutex> lock(mutex_);paused_=true;pending_.reset();}
void Frames::resume(){std::lock_guard<std::mutex> lock(mutex_);if(active_)paused_=false;}
void Frames::close(){std::lock_guard<std::mutex> lock(mutex_);active_=false;pending_.reset();takenChanged_.notify_all();}
bool Frames::active() const {std::lock_guard<std::mutex> lock(mutex_);return active_;}
}
