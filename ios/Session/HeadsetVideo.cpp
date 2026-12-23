// SPDX-License-Identifier: GPL-3.0-or-later
#include "HeadsetVideo.hpp"
#include "SessionLog.hpp"
#include "PictureFit.hpp"
#include <algorithm>
namespace flatheadset {
namespace {
std::uint32_t word(const std::uint8_t* p,int index) {
    p+=index*4;return p[0] | (static_cast<std::uint32_t>(p[1])<<8) | (static_cast<std::uint32_t>(p[2])<<16) | (static_cast<std::uint32_t>(p[3])<<24);
}
void put(std::vector<std::uint8_t>& message,int index,std::uint32_t value) {
    for(int i=0;i<4;++i)message[index*4+i]=static_cast<std::uint8_t>(value>>(8*i));
}
// A reply carries the message's own header with its kind, flags and an empty payload (as KRdp checks it).
void answer(const std::uint8_t* data,std::uint32_t kind,std::uint32_t flags,std::vector<std::uint8_t>& reply) {
    reply.assign(data,data+HeadsetVideo::HeaderSize);put(reply,1,kind);put(reply,6,flags);put(reply,7,0);
}
}
HeadsetVideo::HeadsetVideo(Codec codec,std::shared_ptr<Frames> frames,std::uint32_t width,std::uint32_t height,DecoderFactory decoders)
    :codec_(codec),frames_(std::move(frames)),width_(width),height_(height),decoders_(std::move(decoders)),
     state_(codec==Codec::H264?State::H264Chosen:State::WaitingForOffer) {}
bool HeadsetVideo::decline(const std::uint8_t* data,const std::string& reason,std::vector<std::uint8_t>& reply) {
    state_=State::Declined;decoder_.reset();declinedPending_=true;declinedReason_=reason;
    SessionLog::shared().write("headset video: Automatic: HEVC cannot be used on this phone ("+reason+"); the computer is told to stop it, H.264 is shown and the person is told");
    stop(data,reason,reply);
    return true;
}
void HeadsetVideo::stop(const std::uint8_t* data,const std::string& reason,std::vector<std::uint8_t>& reply) const {
    answer(data,5,0,reply);
    if(!anySizeOffer_ || reason.empty())return;
    // What this phone takes: VideoToolbox has no query for the largest picture it decodes, so the panel the pictures are
    // fitted to and the last size it decoded in this session are said.
    std::string text=reason+"; this phone's panel is "+std::to_string(width_)+"x"+std::to_string(height_)+
        (shownWidth_?", it decoded "+std::to_string(shownWidth_)+"x"+std::to_string(shownHeight_)+" in this session":"");
    std::size_t cut=std::min(text.size(),MaxStopReason);
    while(cut && cut<text.size() && (static_cast<unsigned char>(text[cut])&0xC0)==0x80)--cut; // whole UTF-8 characters
    reply.insert(reply.end(),text.begin(),text.begin()+static_cast<std::ptrdiff_t>(cut));
    put(reply,7,static_cast<std::uint32_t>(cut));
}
void HeadsetVideo::failedStop(const std::uint8_t* data,std::vector<std::uint8_t>& reply) const {
    std::lock_guard<std::mutex> lock(mutex_);
    stop(data,failure_,reply);
}
bool HeadsetVideo::declinedNotice(std::string& reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    if(!declinedPending_)return false;
    declinedPending_=false;reason=declinedReason_;return true;
}
HeadsetVideo::Tell HeadsetVideo::tell(std::int64_t now,std::string& reason) {
    if(told_)return Tell::Nothing;
    const Tell what=offerMissing(now)?(codec_==Codec::Automatic?Tell::AutomaticNoOffer:Tell::HevcNoOffer):declinedNotice(reason)?Tell::AutomaticDeclined:Tell::Nothing;
    told_=what!=Tell::Nothing;return what;
}
bool HeadsetVideo::fail(const std::string& reason) {
    state_=State::Failed;failure_=reason;decoder_.reset();
    SessionLog::shared().write("headset video: HEVC failed: "+reason);
    return false;
}
void HeadsetVideo::record(std::function<void(const std::uint8_t*,std::size_t)> recorder){std::lock_guard<std::mutex> lock(mutex_);recorder_=std::move(recorder);}
HeadsetVideo::State HeadsetVideo::state() const {std::lock_guard<std::mutex> lock(mutex_);return state_;}
std::string HeadsetVideo::failure() const {std::lock_guard<std::mutex> lock(mutex_);return failure_;}
HeadsetVideo::Timing HeadsetVideo::timing() const {std::lock_guard<std::mutex> lock(mutex_);return timing_;}
std::string HeadsetVideo::decoderName() const {std::lock_guard<std::mutex> lock(mutex_);return decoder_?decoder_->name():std::string();}
std::pair<std::uint32_t,std::uint32_t> HeadsetVideo::pictureSize() const {
    std::lock_guard<std::mutex> lock(mutex_);return shownWidth_?std::make_pair(shownWidth_,shownHeight_):std::make_pair(pictureWidth_,pictureHeight_);
}
void HeadsetVideo::close() {std::lock_guard<std::mutex> lock(mutex_);if(state_!=State::Failed)state_=State::Closed;decoder_.reset();}
void HeadsetVideo::graphicsConfirmed(std::vector<std::uint8_t>& reply) {
    std::lock_guard<std::mutex> lock(mutex_);
    reply.clear();graphicsConfirmed_=true;
    if(state_==State::Streaming && !pendingReady_.empty()){reply.swap(pendingReady_);SessionLog::shared().write("headset video: ready sent after the graphics pipeline's confirmation");}
    pendingReady_.clear();
}
void HeadsetVideo::connected(std::int64_t now) {
    std::lock_guard<std::mutex> lock(mutex_);
    if(state_==State::WaitingForOffer && deadline_<0)deadline_=now+OfferDeadlineMs;
}
bool HeadsetVideo::offerMissing(std::int64_t now) {
    std::lock_guard<std::mutex> lock(mutex_);
    if(state_!=State::WaitingForOffer || offered_ || deadline_<0 || now<deadline_)return false;
    state_=State::NoOffer;
    SessionLog::shared().write(std::string("headset video: ")+(codec_==Codec::Automatic?"Automatic":"HEVC was chosen")+" and the computer offered no HEVC in "+std::to_string(OfferDeadlineMs/1000)+" s; H.264 is shown and the person is told");
    return true;
}
bool HeadsetVideo::receive(const std::uint8_t* data,std::size_t size,std::vector<std::uint8_t>& reply) {
    reply.clear();
    std::unique_lock<std::mutex> lock(mutex_);
    if(recorder_ && data)recorder_(data,size);
    if(state_==State::Failed)return false;
    if(state_==State::Closed)return true;
    if(!data || size<HeaderSize || size>HeaderSize+MaxPayload || word(data,0)!=1 || word(data,7)!=size-HeaderSize || word(data,8)!=2)
        return fail("the computer sent a malformed headset video message");
    const auto kind=word(data,1),width=word(data,2),height=word(data,3),rate=word(data,4),sequence=word(data,5),flags=word(data,6);
    // H.264 chosen, or the offer came after the person was told it was missing: declined, and the computer
    // keeps the graphics pipeline's H.264. Its stop after that decline needs nothing more.
    if(state_==State::H264Chosen || state_==State::NoOffer) {
        if(kind==5)return true;
        if(kind==1)SessionLog::shared().write(std::string("headset video: HEVC offer declined: ")+(state_==State::H264Chosen?"H.264 is the person's choice":"it came after the person was told it was missing"));
        answer(data,5,0,reply);return true;
    }
    // Automatic, after a decline: the computer's stop needs nothing, frames already on the way are dropped
    // (one stop was sent), and a new offer is declined.
    if(state_==State::Declined) {
        if(kind==1){SessionLog::shared().write("headset video: HEVC offer declined: this phone could not use HEVC earlier in the session");answer(data,5,0,reply);}
        return true;
    }
    if(kind==5) {
        // Automatic: the computer went back to H.264 by itself (KRdp's fallback); the session goes on and the person is told.
        if(codec_==Codec::Automatic) {
            state_=State::Declined;decoder_.reset();declinedPending_=true;declinedReason_="the computer stopped its HEVC stream";
            SessionLog::shared().write("headset video: Automatic: the computer stopped its HEVC stream; H.264 is shown and the person is told");
            return true;
        }
        return fail("the computer stopped the selected HEVC stream");
    }
    if(state_==State::WaitingForOffer) {
        if(kind!=1)return fail("an HEVC frame came before the computer's offer");
        offered_=true;anySizeOffer_=(flags&OfferAnySize)!=0;
        if(sequence!=0 || size!=HeaderSize)return fail("the computer's HEVC offer is malformed");
        // A picture of another size than the panel is taken and fitted, eye by eye (PictureFit.hpp); one that cannot be
        // split into two eyes is refused with both sizes named.
        EyeFit fit;
        if(!fitEye(width,height,width_,height_,fit) || rate<1000 || rate>240000)
            return fail("the computer offered HEVC at "+std::to_string(width)+"x"+std::to_string(height)+" and "+std::to_string(rate)+" mHz for a panel of "+
                        std::to_string(width_)+"x"+std::to_string(height_));
        std::string reason;
        auto decoder=decoders_?decoders_():nullptr;
        if(!decoder)return codec_==Codec::Automatic?decline(data,"no HEVC decoder",reply):fail("no HEVC decoder");
        if(!decoder->open(width,height,rate,reason))return codec_==Codec::Automatic?decline(data,reason,reply):fail(reason);
        decoder->setOutput(width_,height_);
        decoder_=std::move(decoder);rate_=rate;sequence_=0;pictureWidth_=width;pictureHeight_=height;state_=State::Streaming;
        const std::uint32_t ready=(flags&OfferAnySize)?ReadyAnySize:Ready;
        SessionLog::shared().write("headset video: HEVC Main "+std::to_string(width)+"x"+std::to_string(height)+" at "+std::to_string(rate)+" mHz, decoded by "+decoder_->name()+
            (width!=width_ || height!=height_?", fitted to the panel of "+std::to_string(width_)+"x"+std::to_string(height_):std::string())+
            (ready==ReadyAnySize?"; pictures of another size are taken":"")+
            (graphicsConfirmed_?"":"; ready once the desktop's graphics pipeline is confirmed"));
        if(graphicsConfirmed_)answer(data,2,ready,reply);else answer(data,2,ready,pendingReady_);
        return true;
    }
    // Streaming.
    if(kind!=3)return fail(kind==1?"a second HEVC offer came during the stream":"an unknown headset video message ("+std::to_string(kind)+")");
    if(rate!=rate_ || sequence!=sequence_+1 || size==HeaderSize)
        return fail("an HEVC frame changed its rate or order");
    if(sequence_==0 && !(flags&1))return fail("the first HEVC frame is not a key frame");
    if(width!=pictureWidth_ || height!=pictureHeight_) {
        // A new picture size starts at a key frame: the decoder opens again at that size and the picture goes on,
        // fitted to the panel. A size that cannot be shown is told with both sizes, as the offer's is.
        const std::string named=std::to_string(width)+"x"+std::to_string(height);
        if(!(flags&1))return fail("an HEVC frame changed its size to "+named+" outside a key frame");
        EyeFit fit;
        if(!fitEye(width,height,width_,height_,fit))return fail("the computer sent HEVC at "+named+" for a panel of "+std::to_string(width_)+"x"+std::to_string(height_));
        std::string reason;
        const auto opening=std::chrono::steady_clock::now();
        auto decoder=decoders_?decoders_():nullptr;
        if(!decoder || !decoder->open(width,height,rate_,reason)) {
            if(!decoder)reason="no HEVC decoder";
            reason="the decoder could not take the new picture size "+named+" ("+reason+")";
            return codec_==Codec::Automatic?decline(data,reason,reply):fail(reason);
        }
        decoder->setOutput(width_,height_);
        decoder_=std::move(decoder);
        SessionLog::shared().write("headset video: the picture is "+named+" from frame "+std::to_string(sequence)+" (it was "+std::to_string(pictureWidth_)+"x"+
            std::to_string(pictureHeight_)+"), fitted to the panel of "+std::to_string(width_)+"x"+std::to_string(height_)+"; the decoder opened again in "+
            std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-opening).count()/1000.0).substr(0,6)+" ms");
        pictureWidth_=width;pictureHeight_=height;
    }
    const auto started=std::chrono::steady_clock::now();
    std::string reason;
    auto* decoder=decoder_.get();
    lock.unlock(); // The session may read the state while the frame decodes; only this channel's thread writes it.
    const bool decoded=decoder->decode(data+HeaderSize,size-HeaderSize,flags&1,picture_,reason);
    const auto afterDecode=std::chrono::steady_clock::now();
    if(!decoded) {
        lock.lock();
        // The first picture of a size the decoder did not take: told with the size asked and the size it took before.
        if(width!=shownWidth_ || height!=shownHeight_)
            reason="the decoder could not decode HEVC at "+std::to_string(width)+"x"+std::to_string(height)+" ("+reason+")"+
                   (shownWidth_?"; it decoded "+std::to_string(shownWidth_)+"x"+std::to_string(shownHeight_)+" before":"");
        return codec_==Codec::Automatic && state_==State::Streaming?decline(data,reason,reply):fail(reason);
    }
    std::uint64_t published=0;
    const bool handed=frames_->publish(picture_.data(),picture_.size(),static_cast<std::size_t>(width_)*4,width_,height_,&published);
    // Acknowledged only once the presentation took the picture (decoded and handed to the renderer, not
    // scanned out). A paused presentation shows nothing and the frame is acknowledged as decoded.
    const bool taken=handed && (!published || frames_->waitTaken(published,presentationWait(sequence_==0)));
    const auto afterTake=std::chrono::steady_clock::now();
    lock.lock();
    if(!frames_->active()){state_=state_==State::Failed?state_:State::Closed;return true;} // The desktop closed: the session is ending.
    if(!handed)return fail("the decoded HEVC picture could not be handed to the presentation");
    if(!taken)return fail("the decoded HEVC picture was not presented in time");
    if(state_!=State::Streaming)return state_!=State::Failed;
    sequence_=sequence;
    // The picture as decoded: a server before KRdp +stereo3d17 changes the size in the stream without a new header.
    const auto shown=decoder->pictureSize();
    if(shown.first!=shownWidth_ || shown.second!=shownHeight_) {
        if(shownWidth_)SessionLog::shared().write("headset video: the decoder's picture is "+std::to_string(shown.first)+"x"+std::to_string(shown.second)+" from frame "+
            std::to_string(sequence)+" (it was "+std::to_string(shownWidth_)+"x"+std::to_string(shownHeight_)+"), fitted to the panel of "+std::to_string(width_)+"x"+std::to_string(height_));
        shownWidth_=shown.first;shownHeight_=shown.second;
    }
    const double spent=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    ++timing_.frames;timing_.sumMilliseconds+=spent;timing_.maxMilliseconds=std::max(timing_.maxMilliseconds,spent);
    if(sequence<=3 || sequence%300==0)SessionLog::shared().write("headset video: HEVC frame "+std::to_string(sequence)+" decoded and presented in "+std::to_string(static_cast<int>(spent))+" ms");
    decodeMs_.add(std::chrono::duration<double,std::milli>(afterDecode-started).count());
    waitMs_.add(std::chrono::duration<double,std::milli>(afterTake-afterDecode).count());
    if(lastFrame_!=std::chrono::steady_clock::time_point{})betweenMs_.add(std::chrono::duration<double,std::milli>(afterTake-lastFrame_).count());
    lastFrame_=afterTake;
    if(timing_.frames%300==0)SessionLog::shared().write("headset video: "+std::to_string(timing_.frames)+" HEVC frames; on the channel's thread, decoding and conversion p50/p95/max "+
        decodeMs_.p50p95max()+" ms, waiting for the presentation p50/p95/max "+waitMs_.p50p95max()+" ms; between frames p10/p50/p90 "+betweenMs_.three()+" ms");
    answer(data,4,0,reply);return true;
}
}
