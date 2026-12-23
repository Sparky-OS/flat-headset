// SPDX-License-Identifier: GPL-3.0-or-later
// The headset video channel on the receiver: every rule of the exchange with a stand-in decoder, then the channel
// recorded from KRdp in the rig (ios/Tests/Rig) through the real decoding code with FFmpeg's software HEVC decoder.
#include "../Session/HeadsetVideo.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
using namespace flatheadset;
namespace {
int failures=0;
void check(bool condition,const std::string& what){if(!condition){std::fprintf(stderr,"FAIL %s\n",what.c_str());++failures;}}
std::uint32_t word(const std::vector<std::uint8_t>& m,int i){return m[i*4]|(m[i*4+1]<<8)|(m[i*4+2]<<16)|(static_cast<std::uint32_t>(m[i*4+3])<<24);}
std::vector<std::uint8_t> message(std::uint32_t kind,std::uint32_t w,std::uint32_t h,std::uint32_t rate,std::uint32_t sequence,std::uint32_t flags,std::size_t payload) {
    std::vector<std::uint8_t> m(HeadsetVideo::HeaderSize+payload,0x5a);
    const std::uint32_t words[9]={1,kind,w,h,rate,sequence,flags,static_cast<std::uint32_t>(payload),2};
    for(int i=0;i<9;++i)for(int b=0;b<4;++b)m[i*4+b]=static_cast<std::uint8_t>(words[i]>>(8*b));
    return m;
}
struct FakeDecoder : HevcDecoder {
    bool openOk=true,decodeOk=true;std::uint32_t w=0,h=0,ow=0,oh=0,refuseWidth=0,failDecodeWidth=0,calls=0,changeAtCall=0,changeWidth=0;
    bool open(std::uint32_t width,std::uint32_t height,std::uint32_t,std::string& reason) override {
        w=width;h=height;if(!openOk || width==refuseWidth){reason="the stand-in decoder refused to open";return false;}return true;
    }
    void setOutput(std::uint32_t width,std::uint32_t height) override {ow=width;oh=height;}
    // changeAtCall: that call's access unit carries new parameter sets of width changeWidth, as an encoder that
    // changed its size under a server that does not announce it.
    bool decode(const std::uint8_t*,std::size_t,bool keyFrame,std::vector<std::uint8_t>& bgra,std::string& reason) override {
        if(++calls==changeAtCall){if(!keyFrame){reason="the decoder changed the picture size outside a key frame";return false;}w=changeWidth;}
        if(!decodeOk || w==failDecodeWidth){reason="the stand-in decoder failed";return false;}bgra.assign(static_cast<std::size_t>(ow?ow:w)*(oh?oh:h)*4,0x80);return true;
    }
    std::string name() const override {return "stand-in";}
    std::pair<std::uint32_t,std::uint32_t> pictureSize() const override {return {w,h};}
};
void confirm(HeadsetVideo& v){std::vector<std::uint8_t> none;v.graphicsConfirmed(none);}
HeadsetVideo::DecoderFactory fake(bool openOk=true,bool decodeOk=true,std::uint32_t refuseWidth=0,std::uint32_t failDecodeWidth=0,std::uint32_t changeAtCall=0,std::uint32_t changeWidth=0){
    return [=]{auto d=std::make_unique<FakeDecoder>();d->openOk=openOk;d->decodeOk=decodeOk;d->refuseWidth=refuseWidth;d->failDecodeWidth=failDecodeWidth;
        d->changeAtCall=changeAtCall;d->changeWidth=changeWidth;
        return std::unique_ptr<HevcDecoder>(std::move(d));};
}
// The presentation: takes every published picture, as the renderer does at each display refresh.
struct Presenter {
    std::shared_ptr<Frames> frames;std::atomic<bool> run{true};std::atomic<int> taken{0};std::thread thread;
    std::function<void(const Frame&)> look;
    explicit Presenter(std::shared_ptr<Frames> f,std::function<void(const Frame&)> l={}):frames(std::move(f)),look(std::move(l)) {
        thread=std::thread([this]{while(run){if(auto frame=frames->take()){++taken;if(look)look(*frame);}else std::this_thread::sleep_for(std::chrono::microseconds(200));}});
    }
    // The picture is acknowledged when it is taken; this thread counts it a moment later, on a loaded machine after receive() returned.
    bool took(int n) const {for(int i=0;i<2000 && taken<n;++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));return taken==n;}
    ~Presenter(){run=false;thread.join();}
};
void rules() {
    const std::uint32_t W=64,H=32,R=60000;
    {   // H.264 chosen: the offer is declined at once, so the computer keeps the graphics pipeline's H.264.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(false,frames,W,H,fake());std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && reply.size()==36 && word(reply,1)==5 && word(reply,7)==0,"H.264 chosen declines the offer");
        auto stop=message(5,W,H,R,0,0,0);
        check(v.receive(stop.data(),stop.size(),reply) && reply.empty() && v.state()==HeadsetVideo::State::H264Chosen,"the computer's stop after a decline needs nothing");
        v.connected(0);check(!v.offerMissing(10000),"no missing-offer notice while H.264 is chosen");
    }
    {   // HEVC chosen, offer accepted, frames acknowledged only after the presentation took them.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,1)==2 && word(reply,6)==1 && v.state()==HeadsetVideo::State::Streaming,"the offer is answered ready");
        for(std::uint32_t s=1;s<=3;++s){auto f=message(3,W,H,R,s,s==1,100);check(v.receive(f.data(),f.size(),reply) && word(reply,1)==4 && word(reply,5)==s,"frame "+std::to_string(s)+" acknowledged");}
        check(p.took(3) && v.timing().frames==3,"three pictures presented");
        auto gap=message(3,W,H,R,5,0,100);check(!v.receive(gap.data(),gap.size(),reply) && v.failure().find("order")!=std::string::npos,"a sequence gap fails with its reason");
        check(!v.receive(offer.data(),offer.size(),reply),"nothing is accepted after a failure");
    }
    {   // KRdp sets its graphics encoder when it confirms the graphics capabilities: the ready reply waits for it.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && reply.empty() && v.state()==HeadsetVideo::State::Streaming,"an offer before the graphics confirmation is accepted without a reply yet");
        v.graphicsConfirmed(reply);check(reply.size()==36 && word(reply,1)==2 && word(reply,6)==1 && word(reply,5)==0,"the ready reply goes with the graphics confirmation");
        v.graphicsConfirmed(reply);check(reply.empty(),"the ready reply goes once");
    }
    {   // The first frame must be a key frame.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        auto f=message(3,W,H,R,1,0,100);check(!v.receive(f.data(),f.size(),reply) && v.failure().find("key frame")!=std::string::npos,"a first frame that is not a key frame fails");
    }
    {   // An offer at another size than the panel is taken and the picture fitted to the panel (row 1034); an older
        // computer's offer has no OfferAnySize flag and gets the plain ready answer.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W*2,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,1)==2 && word(reply,6)==HeadsetVideo::Ready && word(reply,2)==W*2,"an offer of another size is taken");
        auto f=message(3,W*2,H,R,1,1,100);
        check(v.receive(f.data(),f.size(),reply) && word(reply,1)==4 && word(reply,2)==W*2 && p.took(1),"its picture is presented at the panel's size and acknowledged with its own size");
        check(v.pictureSize()==std::make_pair(W*2,H),"the picture size is the offered one");
    }
    {   // A picture that cannot be split into two eyes is refused with both sizes named; nothing falls back behind the person's back.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W*2+1,H,R,0,0,0);
        check(!v.receive(offer.data(),offer.size(),reply) && v.failure().find("129x32")!=std::string::npos && v.failure().find("64x32")!=std::string::npos,"an offer with no two eyes names both sizes");
    }
    {   // The computer that sends pictures of any size: ready with ReadyAnySize, then a new size from a key frame goes on.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,HeadsetVideo::OfferAnySize,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,6)==HeadsetVideo::ReadyAnySize,"an offer with OfferAnySize is answered ReadyAnySize");
        auto f1=message(3,W,H,R,1,1,100);v.receive(f1.data(),f1.size(),reply);
        auto f2=message(3,W*2,H,R,2,1,100);
        check(v.receive(f2.data(),f2.size(),reply) && word(reply,1)==4 && word(reply,2)==W*2 && word(reply,5)==2,"a new size at a key frame is decoded and acknowledged with its size");
        auto f3=message(3,W/2,H/2,R,3,1,100);
        check(v.receive(f3.data(),f3.size(),reply) && word(reply,2)==W/2 && v.pictureSize()==std::make_pair(W/2,H/2),"a smaller size at the next key frame too");
        check(p.took(3) && v.state()==HeadsetVideo::State::Streaming,"three pictures presented at three sizes, the session goes on");
        auto f4=message(3,W,H,R,4,0,100);
        check(!v.receive(f4.data(),f4.size(),reply) && v.failure().find("outside a key frame")!=std::string::npos,"a new size outside a key frame fails with its reason");
    }
    {   // Automatic: a new size the decoder cannot open stops HEVC with the reason, H.264 shown and said, the session kept.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake(true,true,W*4));confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,HeadsetVideo::OfferAnySize,0);v.receive(offer.data(),offer.size(),reply);
        auto f1=message(3,W,H,R,1,1,100);v.receive(f1.data(),f1.size(),reply);
        auto f2=message(3,W*4,H,R,2,1,100);std::string reason;
        check(v.receive(f2.data(),f2.size(),reply) && word(reply,1)==5 && word(reply,2)==W*4 && v.state()==HeadsetVideo::State::Declined,"Automatic: a size the decoder refuses stops HEVC and names the size to the computer");
        check(v.declinedNotice(reason) && reason.find("256x32")!=std::string::npos && reason.find("refused to open")!=std::string::npos,"Automatic: the person is told the size and the decoder's reason");
        // The computer offered any size, so its stop carries the reason and what this phone takes after the header.
        const std::string said(reply.begin()+36,reply.end());
        check(word(reply,7)==reply.size()-36 && said.find("256x32")!=std::string::npos && said.find("refused to open")!=std::string::npos &&
              said.find("this phone's panel is 64x32")!=std::string::npos && said.find("it decoded 64x32 in this session")!=std::string::npos,
              "after an any-size offer the stop says what was asked, why, and what this phone takes ("+said+")");
    }
    {   // The same refusal from a computer that did not offer any size (KRdp +stereo3d16): the stop is the header alone.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake(true,true,W*4));confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        auto f1=message(3,W,H,R,1,1,100);v.receive(f1.data(),f1.size(),reply);
        auto f2=message(3,W*4,H,R,2,1,100);
        check(v.receive(f2.data(),f2.size(),reply) && word(reply,1)==5 && reply.size()==36 && word(reply,7)==0,"an older computer's stop is the header alone, as it reads it");
    }
    {   // HEVC chosen, an offer that does not split into two eyes: the session ends; after an any-size offer the
        // computer's stop names the offer and the panel, after an older one it is the header alone.
        for(const std::uint32_t flags:{HeadsetVideo::OfferAnySize,0u}) {
            auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
            auto offer=message(1,W+1,H,R,0,flags,0);
            check(!v.receive(offer.data(),offer.size(),reply) && reply.empty(),"an offer this panel cannot show fails the session");
            v.failedStop(offer.data(),reply);
            const std::string said(reply.size()>36?std::string(reply.begin()+36,reply.end()):std::string());
            if(flags)check(word(reply,1)==5 && word(reply,7)==said.size() && said.find("offered HEVC at 65x32")!=std::string::npos && said.find("this phone's panel is 64x32")!=std::string::npos,
                           "the failed session's stop says why to a computer that offered any size ("+said+")");
            else check(word(reply,1)==5 && reply.size()==36,"the failed session's stop is the header alone for an older computer");
        }
    }
    {   // A long reason is cut at MaxStopReason bytes, on a whole UTF-8 character.
        auto frames=std::make_shared<Frames>(W,H);std::string longer(2000,'x');longer[1022]='\xc3';longer[1023]='\xa9';longer[1024]='\xc3';longer[1025]='\xa9';
        HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,[longer]{struct D:FakeDecoder{std::string why;bool open(std::uint32_t,std::uint32_t,std::uint32_t,std::string& r)override{r=why;return false;}};
            auto d=std::make_unique<D>();d->why=longer;return std::unique_ptr<HevcDecoder>(std::move(d));});confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,HeadsetVideo::OfferAnySize,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,1)==5,"a decoder that cannot open declines the any-size offer");
        check(reply.size()-36<=HeadsetVideo::MaxStopReason && word(reply,7)==reply.size()-36 && reply.size()-36==1024 && reply[36+1022]==0xc3 && reply[36+1023]==0xa9,
              "the reason is cut at 1024 bytes after a whole character ("+std::to_string(reply.size()-36)+")");
        std::string shorter(2000,'x');shorter[1023]='\xc3';shorter[1024]='\xa9';
        HeadsetVideo w(HeadsetVideo::Codec::Automatic,frames,W,H,[shorter]{struct D:FakeDecoder{std::string why;bool open(std::uint32_t,std::uint32_t,std::uint32_t,std::string& r)override{r=why;return false;}};
            auto d=std::make_unique<D>();d->why=shorter;return std::unique_ptr<HevcDecoder>(std::move(d));});confirm(w);
        check(w.receive(offer.data(),offer.size(),reply) && reply.size()-36==1023,"a character across the limit is left out whole");
    }
    {   // A server before KRdp +stereo3d17 (no OfferAnySize): its encoder's new size arrives in a key frame under the old header.
        // The picture is taken as decoded and fitted, and acknowledged with the header the server sent.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake(true,true,0,0,2,W*2));confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        check(word(reply,6)==HeadsetVideo::Ready,"an offer without the flag gets the plain ready answer");
        auto f1=message(3,W,H,R,1,1,100);v.receive(f1.data(),f1.size(),reply);
        auto f2=message(3,W,H,R,2,1,100);
        check(v.receive(f2.data(),f2.size(),reply) && word(reply,1)==4 && word(reply,2)==W && v.pictureSize()==std::make_pair(W*2,H),"an unannounced new size at a key frame is shown, acknowledged with the server's header");
        auto f3=message(3,W,H,R,3,0,100);
        check(v.receive(f3.data(),f3.size(),reply) && word(reply,1)==4 && p.took(3),"the stream goes on at the new size");
    }
    {   // The same change outside a key frame is refused with its reason.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake(true,true,0,0,2,W*2));confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        auto f1=message(3,W,H,R,1,1,100);v.receive(f1.data(),f1.size(),reply);
        auto f2=message(3,W,H,R,2,0,100);
        check(!v.receive(f2.data(),f2.size(),reply) && v.failure().find("outside a key frame")!=std::string::npos,"an unannounced new size outside a key frame fails with its reason");
    }
    {   // Automatic: a new size that opens but does not decode: told with the size asked and the size decoded before.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake(true,true,0,W*2));confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,HeadsetVideo::OfferAnySize,0);v.receive(offer.data(),offer.size(),reply);
        auto f1=message(3,W,H,R,1,1,100);v.receive(f1.data(),f1.size(),reply);
        auto f2=message(3,W*2,H,R,2,1,100);std::string reason;
        check(v.receive(f2.data(),f2.size(),reply) && word(reply,1)==5 && word(reply,2)==W*2 && v.state()==HeadsetVideo::State::Declined,"Automatic: a size that does not decode stops HEVC, the session kept");
        check(v.declinedNotice(reason) && reason.find("at 128x32")!=std::string::npos && reason.find("decoded 64x32 before")!=std::string::npos,"Automatic: told with both sizes ("+reason+")");
    }
    {   // A decoder that cannot open: its reason is the person's.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake(false));confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);
        check(!v.receive(offer.data(),offer.size(),reply) && v.failure()=="the stand-in decoder refused to open","the decoder's own reason is kept");
    }
    {   // A decode failure during the stream ends it with the reason.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake(true,false));confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        auto f=message(3,W,H,R,1,1,100);check(!v.receive(f.data(),f.size(),reply) && v.failure().find("the stand-in decoder failed")!=std::string::npos && v.failure().find("at 64x32")!=std::string::npos,"a decode failure is told with the size asked");
    }
    {   // Malformed messages: a short one, a wrong end word, a payload size that disagrees.
        for(int variant=0;variant<3;++variant) {
            auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
            auto m=message(1,W,H,R,0,0,0);
            if(variant==0){m.resize(20);}
            if(variant==1){m[32]=3;}
            if(variant==2){m[28]=7;}
            check(!v.receive(m.data(),m.size(),reply) && v.failure().find("malformed")!=std::string::npos,"malformed message "+std::to_string(variant));
        }
    }
    {   // A frame before the offer, and the computer stopping the chosen stream.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        auto f=message(3,W,H,R,1,1,100);check(!v.receive(f.data(),f.size(),reply),"a frame before the offer fails");
        auto frames2=std::make_shared<Frames>(W,H);HeadsetVideo v2(true,frames2,W,H,fake());confirm(v2);
        auto offer=message(1,W,H,R,0,0,0);v2.receive(offer.data(),offer.size(),reply);
        auto stop=message(5,W,H,R,0,0,0);check(!v2.receive(stop.data(),stop.size(),reply) && v2.failure().find("stopped")!=std::string::npos,"the computer's stop of the chosen stream is told");
    }
    {   // HEVC chosen and no offer within five seconds: told once, H.264 keeps showing, a late offer is declined.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        v.connected(1000);
        check(!v.offerMissing(5999),"no notice before five seconds");
        check(v.offerMissing(6000) && !v.offerMissing(7000) && v.state()==HeadsetVideo::State::NoOffer,"the notice comes once at five seconds");
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,1)==5,"a late offer is declined");
    }
    // Automatic, the default (row 1077): HEVC when the computer offers it and the phone decodes it in hardware;
    // otherwise H.264 shows, the person is told once, and the session goes on.
    {   // With an offer: HEVC shown.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake());confirm(v);Presenter p(frames);std::vector<std::uint8_t> reply;
        v.connected(1000);
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,1)==2 && v.state()==HeadsetVideo::State::Streaming,"Automatic: the offer is taken, HEVC shown");
        auto f=message(3,W,H,R,1,1,100);
        check(v.receive(f.data(),f.size(),reply) && word(reply,1)==4 && p.took(1),"Automatic: the HEVC picture is presented and acknowledged");
        std::string reason;check(!v.offerMissing(9000) && !v.declinedNotice(reason),"Automatic with HEVC streaming: nothing to tell");
    }
    {   // Without an offer: H.264 shown and said once; a late offer is declined.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        v.connected(1000);
        check(!v.offerMissing(5999),"Automatic: no notice before five seconds");
        check(v.offerMissing(6000) && !v.offerMissing(7000) && v.state()==HeadsetVideo::State::NoOffer,"Automatic without an offer: told once at five seconds");
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && word(reply,1)==5,"Automatic: a late offer is declined");
    }
    {   // A decoder that cannot open (no hardware HEVC): the offer is declined, H.264 shown and said, the session kept.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake(false));confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);
        check(v.receive(offer.data(),offer.size(),reply) && reply.size()==36 && word(reply,1)==5 && v.state()==HeadsetVideo::State::Declined,"Automatic: an offer the decoder cannot open is declined, the session kept");
        std::string reason;
        check(v.declinedNotice(reason) && reason.find("refused to open")!=std::string::npos && !v.declinedNotice(reason),"Automatic: told once, with the decoder's reason");
        auto again=message(1,W,H,R,0,0,0);
        check(v.receive(again.data(),again.size(),reply) && word(reply,1)==5,"Automatic: a second offer is declined too");
        auto stop=message(5,W,H,R,0,0,0);check(v.receive(stop.data(),stop.size(),reply) && reply.empty(),"Automatic: the computer's stop after the decline needs nothing");
        check(v.failure().empty(),"Automatic: no session failure");
    }
    {   // A decoder failing during the stream: the computer is told to stop HEVC, H.264 shown and said, the session kept.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake(true,false));confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        auto f=message(3,W,H,R,1,1,100);
        check(v.receive(f.data(),f.size(),reply) && reply.size()==36 && word(reply,1)==5 && v.state()==HeadsetVideo::State::Declined,"Automatic: a failing decoder stops HEVC, the session kept");
        std::string reason;check(v.declinedNotice(reason) && reason.find("stand-in decoder failed")!=std::string::npos,"Automatic: the decoder failure is told");
        auto late=message(3,W,H,R,2,0,100);check(v.receive(late.data(),late.size(),reply) && reply.empty(),"Automatic: a frame already on its way is dropped without another stop");
    }
    {   // The computer stopping HEVC by itself (KRdp's fallback): H.264 shown and said, the session kept.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        auto stop=message(5,W,H,R,0,0,0);std::string reason;
        check(v.receive(stop.data(),stop.size(),reply) && v.state()==HeadsetVideo::State::Declined && v.declinedNotice(reason) && reason.find("stopped")!=std::string::npos,
              "Automatic: the computer's own stop is told and the session kept");
    }
    {   // Row 762i, continuation 20: what the person is told of it, once a session, and what stays to be asked after going back.
        using Tell=HeadsetVideo::Tell;std::string reason;std::vector<std::uint8_t> reply;const auto offer=message(1,W,H,R,0,0,0);
        for(const auto codec:{HeadsetVideo::Codec::Automatic,HeadsetVideo::Codec::Hevc}) {
            auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(codec,frames,W,H,fake());confirm(v);v.connected(1000);const Tell due=codec==HeadsetVideo::Codec::Automatic?Tell::AutomaticNoOffer:Tell::HevcNoOffer;
            check(v.tell(5999,reason)==Tell::Nothing && v.tell(6000,reason)==due && v.tell(7000,reason)==Tell::Nothing && HeadsetVideo::stays(due)==(due==Tell::HevcNoOffer),std::string(due==Tell::HevcNoOffer?"HEVC chosen":"Automatic")+", no offer: told once, in its own words; only HEVC chosen is asked about after going back");
        }
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Automatic,frames,W,H,fake(false));confirm(v);v.connected(1000);v.receive(offer.data(),offer.size(),reply);
        check(v.tell(1500,reason)==Tell::AutomaticDeclined && reason.find("refused to open")!=std::string::npos && v.tell(9000,reason)==Tell::Nothing,"Automatic, an offer that cannot be decoded: told once, with the reason, and not a missing offer after it");
        check(!HeadsetVideo::stays(Tell::AutomaticDeclined) && !HeadsetVideo::stays(Tell::AutomaticNoOffer) && !HeadsetVideo::stays(Tell::Nothing),"   and it is not asked again after going back: only HEVC chosen and not offered is");
        auto more=std::make_shared<Frames>(W,H);HeadsetVideo good(HeadsetVideo::Codec::Automatic,more,W,H,fake());confirm(good);good.connected(1000);good.receive(offer.data(),offer.size(),reply);check(good.tell(9000,reason)==Tell::Nothing,"Automatic with HEVC streaming: nothing is told");
    }
    {   // HEVC chosen keeps its built behaviour: a decoder that cannot open ends the session with its reason.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(HeadsetVideo::Codec::Hevc,frames,W,H,fake(false));confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);std::string reason;
        check(!v.receive(offer.data(),offer.size(),reply) && v.state()==HeadsetVideo::State::Failed && !v.declinedNotice(reason),"HEVC chosen: a decoder that cannot open still ends the session");
    }
    {   // A picture the presentation never takes is not acknowledged.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        {Presenter p(frames);auto f=message(3,W,H,R,1,1,100);v.receive(f.data(),f.size(),reply);}
        const auto start=std::chrono::steady_clock::now();
        auto f=message(3,W,H,R,2,0,100);
        check(!v.receive(f.data(),f.size(),reply) && v.failure().find("not presented in time")!=std::string::npos,"an untaken picture is not acknowledged");
        const auto waited=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
        check(waited>=450 && waited<1500,"the wait is bounded at half a second ("+std::to_string(waited)+" ms)");
    }
    {   // The desktop closing while a frame waits ends quietly: the session is ending, not failing.
        auto frames=std::make_shared<Frames>(W,H);HeadsetVideo v(true,frames,W,H,fake());confirm(v);std::vector<std::uint8_t> reply;
        auto offer=message(1,W,H,R,0,0,0);v.receive(offer.data(),offer.size(),reply);
        std::thread closer([&]{std::this_thread::sleep_for(std::chrono::milliseconds(100));frames->close();});
        auto f=message(3,W,H,R,1,1,100);const bool kept=v.receive(f.data(),f.size(),reply);closer.join();
        check(kept && reply.empty() && v.state()==HeadsetVideo::State::Closed,"a closed desktop is not an HEVC failure");
    }
}
// The rig's moving picture carries its frame number in four grey blocks (3 bits each) on a one-eye view of
// 960x1080 that KWin draws into both eyes of the 1920x1080 panel.
int frameNumber(const Frame& f,int eye) {
    const int ew=static_cast<int>(f.width)/2,side=static_cast<int>(f.height)/10;int number=0;
    for(int i=0;i<4;++i) {
        const int x=eye*ew+static_cast<int>(side*(1+1.5*i)),y=side;double sum=0;int count=0;
        for(int dy=-side/4;dy<=side/4;++dy)for(int dx=-side/4;dx<=side/4;++dx){sum+=f.pixels[((y+dy)*f.width+(x+dx))*4+1];++count;}
        const int level=static_cast<int>(std::lround(sum/count/36.0));
        if(level<0 || level>7)return -1;
        number|=level<<(3*i);
    }
    return number;
}
// The recorded stream says full range and BT.709 (range 2, matrix 1); Debian's own libavcodec decodes the
// background corner to Y 29, U 131, V 126, which BT.709 full-range arithmetic turns into RGB 25.85, 29.38, 34.57.
// Read as limited range it would come out near 12, 17, 26. (The rig paints 20, 24, 28: the brighter dark tones
// are already in what KRdp encodes, not the receiver's.)
bool backgroundColour(const Frame& f,int eye) {
    const int ew=static_cast<int>(f.width)/2;const std::size_t at=(static_cast<std::size_t>(10)*f.width+eye*ew+ew-10)*4;
    const int b=f.pixels[at],g=f.pixels[at+1],r=f.pixels[at+2];
    if(std::getenv("FH_SHOW_COLOUR"))std::printf("eye %d background r %d g %d b %d\n",eye,r,g,b);
    return std::abs(r-26)<=1 && std::abs(g-29)<=1 && std::abs(b-35)<=1;
}
void recorded(const char* path,std::uint32_t panelScaleNumerator=1,std::uint32_t panelScaleDenominator=1) {
    std::ifstream in(path,std::ios::binary);
    check(static_cast<bool>(in),std::string("the recorded channel ")+path+" opens");
    if(!in)return;
    std::vector<std::vector<std::uint8_t>> messages;
    for(;;){std::uint8_t l[4];if(!in.read(reinterpret_cast<char*>(l),4))break;const std::uint32_t n=l[0]|(l[1]<<8)|(l[2]<<16)|(static_cast<std::uint32_t>(l[3])<<24);
        if(n>HeadsetVideo::HeaderSize+HeadsetVideo::MaxPayload)break;
        std::vector<std::uint8_t> m(n);
        if(!in.read(reinterpret_cast<char*>(m.data()),n))break;
        messages.push_back(std::move(m));}
    check(messages.size()>=2 && word(messages[0],1)==1,"the recording starts with the computer's offer");
    if(messages.size()<2)return;
    const auto W=word(messages[0],2)*panelScaleNumerator/panelScaleDenominator,H=word(messages[0],3)*panelScaleNumerator/panelScaleDenominator;
    auto frames=std::make_shared<Frames>(W,H);
    HeadsetVideo v(true,frames,W,H,makeSoftwareHevcDecoderForTests);confirm(v);
    std::atomic<int> matched{0},unmatched{0},last{-1},backwards{0},colourOff{0};
    Presenter p(frames,[&](const Frame& f){const int l=frameNumber(f,0),r=frameNumber(f,1);if(l>=0 && l==r){++matched;if(last>=0 && l<last && last-l<2048)++backwards;last=l;}else ++unmatched;
        if(!backgroundColour(f,0) || !backgroundColour(f,1))++colourOff;});
    std::vector<std::uint8_t> reply;std::size_t acknowledged=0;
    for(std::size_t i=0;i<messages.size();++i) {
        const auto kind=word(messages[i],1);if(kind!=1 && kind!=3)continue;
        const bool kept=v.receive(messages[i].data(),messages[i].size(),reply);
        check(kept,"recorded message "+std::to_string(i)+" is decoded: "+v.failure());
        if(!kept)break;
        check(reply.size()==36 && word(reply,1)==(kind==1?2u:4u) && word(reply,5)==word(messages[i],5),"recorded message "+std::to_string(i)+" gets its reply");
        if(kind==3)++acknowledged;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::printf("recorded channel: %ux%u, %zu frames acknowledged, %d pictures with both eyes on one frame number, %d not, decoded by %s, %.1f ms mean, %.1f ms max\n",
        W,H,acknowledged,matched.load(),unmatched.load(),v.decoderName().c_str(),v.timing().frames?v.timing().sumMilliseconds/v.timing().frames:0.0,v.timing().maxMilliseconds);
    check(acknowledged+1==messages.size() || acknowledged>=messages.size()-2,"every recorded frame is acknowledged");
    check(matched>0 && unmatched==0 && backwards==0,"every decoded picture shows one frame number in both eyes, in order");
    check(colourOff==0,"the background decodes to the stream's full-range BT.709 colour in both eyes ("+std::to_string(colourOff.load())+" pictures off)");
}
}
int main(int argc,char** argv) {
    rules();
    if(argc>1){recorded(argv[1]);recorded(argv[1],2,1);recorded(argv[1],1,2);recorded(argv[1],3,4);recorded(argv[1],4,3);}else check(false,"the recorded channel's path is given");
    // The stored choice (row 1077): nothing stored is Automatic; the earlier "hevc" key keeps its meaning; "codec" wins.
    {
        using C=HeadsetVideo::Codec;bool known=false;
        check(HeadsetVideo::storedCodec("",-1,known)==C::Automatic && known,"nothing stored: Automatic, the default");
        check(HeadsetVideo::storedCodec("",1,known)==C::Hevc && known,"earlier hevc=true: HEVC as chosen");
        check(HeadsetVideo::storedCodec("",0,known)==C::H264 && known,"earlier hevc=false: H.264 as chosen");
        check(HeadsetVideo::storedCodec("automatic",1,known)==C::Automatic && HeadsetVideo::storedCodec("h264",1,known)==C::H264
              && HeadsetVideo::storedCodec("hevc",0,known)==C::Hevc && known,"the codec key wins over the earlier key");
        check(HeadsetVideo::storedCodec("hvec",1,known)==C::Automatic && !known,"an unknown stored value: Automatic, told to the log");
        for(const auto c:{C::Automatic,C::Hevc,C::H264})check(HeadsetVideo::storedCodec(HeadsetVideo::storedName(c),-1,known)==c,"stored name round trip");
    }
    if(failures){std::fprintf(stderr,"%d failed\n",failures);return 1;}
    std::puts("headset video: all checks passed");return 0;
}
