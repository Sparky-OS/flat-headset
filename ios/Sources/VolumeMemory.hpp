// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <optional>
#include <string>
#include <vector>
// What the app must still know of the phone's volume when the desktop's screen is gone: the step the
// phone showed, for as long as the app runs, and for each audio output the volume the app put there and his own it stands for, kept in
// the app's settings until his own was read back there. So a volume the app was ended with is not taken for his, and
// what belongs to one output is never given to another.
//   An output is iOS's name for it, "KIND|ID" (the audio route's port type and UID; only KIND goes to the log, a Bluetooth ID is an
//   address). One that iOS does not name gets a name for this run ("?1"), known again only by the volume left there, and is not stored.
//   A pair an earlier run stored gives his own back always when that is the quieter; when it is the louder only while it is known that
//   the app was there a short time ago (StoredPairRaises), because he may have put the volume to that very step himself since.
namespace flatheadset::osd {
// How long after it was written a pair of an earlier run may raise a volume (ours: time to open the app again after it was ended; the
// pair is written again every PairWrittenAgain while the app keeps the volume, so its age is the time since the app was there).
inline constexpr double StoredPairRaises=600;
inline constexpr double PairWrittenAgain=60;
class VolumeMemory {
public:
    using Clock=std::function<double()>;
    using Save=std::function<void(const std::string&)>;
    using Log=std::function<void(const std::string&)>;
    // OWN: his. VALUE: the app's last setting there; LEFT: what was last heard there; NEAR: how near the phone comes to a value it is
    // given. AWAY: the sound went to another output while this one was kept, in this run. GIVEN: his own was asked for again.
    // ALSO: what else was heard around the moment it was left, when nothing says of which output it was. PRESSED: those of them that a
    // press on this output explains, within one delivery's steps of where the app had it.
    // GONE: as AWAY, but also after the app was not active for a while (Control Centre): the volume alone tells it then.
    // WRITTEN: when, by the phone's clock; EARLIER: by an earlier run of the app.
    struct Kept { std::string output;double own=0,value=0,left=0,near=0;bool away=false,given=false;std::vector<double> also;std::vector<double> pressed;double written=-1;bool earlier=false,gone=false; };
    bool watched=false; // The desktop's screen is there and answers for the volume; else VolumeHome does.
    double step=0; // The phone's, once it showed it; 0 before.
    VolumeMemory()=default;
    VolumeMemory(const std::string& stored,Save save,Clock clock={}):save_(std::move(save)),clock_(std::move(clock)) {
        for(std::size_t at=0;at<stored.size();) {
            const auto end=std::min(stored.find('\n',at),stored.size());const std::string line=stored.substr(at,end-at);at=end+1;
            const auto tab=line.find('\t');Kept k;k.earlier=true;int whole=-1,timed=-1;
            // Build 17 wrote no time: such a pair never raises a volume.
            if(tab==std::string::npos || !named(line.substr(0,tab)) || std::sscanf(line.c_str()+tab,"\t%lf\t%lf\t%lf\t%lf%n\t%lf%n",&k.own,&k.value,&k.left,&k.near,&whole,&k.written,&timed)<4)continue;
            if(const int all=static_cast<int>(line.size()-tab);whole!=all && timed!=all)continue;
            if(!in(k.own) || !in(k.value) || !in(k.left) || !(k.near>=0 && k.near<=Nearest))continue;
            k.output=line.substr(0,tab);all_.push_back(k);
        }
    }
    static bool named(const std::string& output){return !output.empty() && output[0]!='?';}
    static std::string kind(const std::string& output){return output.empty()?"unnamed":output.substr(0,output.find('|'));}
    Kept* at(const std::string& output) {
        const auto k=std::find_if(all_.begin(),all_.end(),[&](const Kept& a){return a.output==output;});return k==all_.end()?nullptr:&*k;
    }
    // The volume the app left there.
    static bool stands(const Kept& k,double volume){return asSet(k,volume) || std::any_of(k.pressed.begin(),k.pressed.end(),[&](double v){return std::fabs(volume-v)<=std::max(k.near,Exact);});}
    // The same without a press.
    static bool asSet(const Kept& k,double volume){const double off=std::max(k.near,Exact);return std::fabs(volume-k.value)<=off || std::fabs(volume-k.left)<=off;}
    // May K's own be given back where VOLUME stands? Not when it would raise a volume that only an old pair of an earlier run speaks for.
    bool holds(const Kept& k,double volume) const {
        const double age=now()-k.written;return !k.earlier || k.own<=volume+Exact || (age>=0 && age<=StoredPairRaises);
    }
    double now() const {return clock_?clock_():static_cast<double>(std::time(nullptr));}
    // An output iOS does not name: the one left while it was kept where VOLUME stands, not FROM; empty: none.
    std::string left(double volume,const std::string& from) const {
        for(const auto& k:all_)if(k.output!=from && !named(k.output) && k.gone && (stands(k,volume) || std::any_of(k.also.begin(),k.also.end(),[&](double v){return std::fabs(volume-v)<=std::max(k.near,Exact);})))return k.output;
        return {};
    }
    std::string unnamed(double volume,const std::string& from){const std::string known=left(volume,from);return known.empty()?"?"+std::to_string(++unnamed_):known;}
    void put(Kept k) {
        std::replace_if(k.output.begin(),k.output.end(),[](char c){return c=='\t' || c=='\n';},' ');k.written=now();k.earlier=false;
        if(Kept* old=at(k.output))*old=k;else all_.push_back(k);
        if(all_.size()>Most)all_.erase(all_.begin());
        store();
    }
    void erase(const std::string& output) {
        const auto end=std::remove_if(all_.begin(),all_.end(),[&](const Kept& a){return a.output==output;});
        if(end==all_.end())return;
        all_.erase(end,all_.end());store();
    }
    // The volume there is heard as VOLUME.
    void heard(const std::string& output,double volume){if(const Kept* k=at(output);k && std::fabs(k->left-volume)>1e-9){Kept now=*k;now.left=volume;put(now);}}
    // The app is still there and keeps OUTPUT's volume.
    void again(const std::string& output){if(const Kept* k=at(output);k && now()-k->written>=PairWrittenAgain)put(*k);}
    // Nobody sees any more what happens to an output that is not in use: from now on only the volume left there tells it.
    void unwatched(){for(auto& k:all_)k.away=false;}
    // Some time after his own was asked for as he left: is it there? VOLUME is read on OUTPUT (empty: iOS does not name it).
    void look(const std::string& output,double volume,const Log& log) {
        const auto found=std::find_if(all_.begin(),all_.end(),[&](const Kept& a){return a.given && (output.empty()?!named(a.output):a.output==output);});if(found==all_.end())return;
        const Kept was=*found;
        if(std::fabs(volume-was.own)<=std::max(was.near,Exact)){erase(was.output);log("volume: his own "+number(was.own)+" is back"+as(was.own,volume)+" ("+kind(output)+")");}
        else if(stands(was,volume))log("volume: his own "+number(was.own)+" is not back, the volume is "+number(volume)+" ("+kind(output)+"); it is looked at again when the desktop opens there");
        else {erase(was.output);log("volume: the volume is "+number(volume)+", neither his own "+number(was.own)+" nor what the app set: moved since, and left so ("+kind(output)+")");}
    }
    // A phone that rounds what it is given reads as its nearest step.
    static std::string as(double own,double volume){return std::fabs(volume-own)<=Exact?std::string():", read as "+number(volume);}
    static constexpr double Exact=5e-5; // A float the phone kept as it was given.
    static std::string number(double v){char b[16];std::snprintf(b,sizeof(b),"%.4f",v);return b;}
private:
    static constexpr std::size_t Most=8; // Outputs remembered (ours).
    static constexpr double Nearest=0.1;  // No phone's third of a step is more (ours): more is not a pair of ours.
    std::vector<Kept> all_;
    Save save_;
    Clock clock_;
    int unnamed_=0;
    static bool in(double v){return v>=0 && v<=1;} // False for what is no number too.
    void store() const {
        if(!save_)return;
        std::string text;char b[128];
        for(const auto& k:all_)if(named(k.output)){std::snprintf(b,sizeof(b),"\t%.6f\t%.6f\t%.6f\t%.6f\t%.0f\n",k.own,k.value,k.left,k.near,k.written);text+=k.output+b;}
        save_(text);
    }
};
}
