// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
// The rig's stand-in for the computer's menu-key sender (docs/pose-channel-menu-keys.md; the computer's real sender is the
// computer side's, another lane's). It sits between a computer that knows nothing of the menu keys (KRdp today) and the
// phone's code, and plays a computer that has them: it reads the phone's HELLO, and only when the phone offered the menu
// keys does it mark the computer's SELECT as choosing them and send MENU_KEY under that session's epoch. A computer numbers
// all it sends in one sequence, so every message toward the phone is numbered again here: the computer's own in their
// order, the keys between them. Written from the definition page alone, apart from the phone's code (no phone header is
// included), so the two implementations are checked against each other, and so it builds against an older phone too.
namespace flatheadset::test {
class MenuKeySender {
public:
    static constexpr std::uint16_t Type=7;
    static constexpr std::uint64_t MenuKeys=2;
    enum class Key : std::uint16_t { Up=1, Down=2 };
    // Bytes the phone wrote to the computer: its HELLO says whether it offers the menu keys.
    void fromPhone(const std::uint8_t* data,std::size_t size) {
        for(const auto& m:split(fromPhone_,data,size))
            if(type(m)==1 && m.size()==96)offered_=(get(m,32+16,8)&MenuKeys)!=0;
    }
    // Bytes the computer wrote to the phone, as the phone must receive them: renumbered, and the SELECT choosing the menu
    // keys when the phone offered them. A malformed envelope is passed on unchanged (the phone refuses it as before).
    std::vector<std::uint8_t> toPhone(const std::uint8_t* data,std::size_t size) {
        std::vector<std::uint8_t> out;
        for(auto m:split(toPhone_,data,size)) {
            if(m.size()>=32 && type(m)==2 && m.size()==96) {
                epoch_=static_cast<std::uint32_t>(get(m,12,4));
                if(offered_){put(m,32+32,get(m,32+32,8)|MenuKeys,8);chosen_=true;}
            }
            if(m.size()>=32)put(m,16,next_++,8);
            out.insert(out.end(),m.begin(),m.end());
        }
        return out;
    }
    // A key pressed or released on the computer's controller: the MENU_KEY to deliver, or nothing when this session did not
    // choose the menu keys (the phone did not offer them, or no SELECT yet). REGARDLESS sends it all the same: a computer
    // that breaks the rule, to show what a phone without the capability does with it.
    std::vector<std::uint8_t> key(Key k,bool pressed,std::uint64_t timeNs,bool regardless=false){return message(k,pressed?1:0,timeNs,regardless);}
    // The controller left the computer with K down: state 2, no press and no hold.
    std::vector<std::uint8_t> cancel(Key k,std::uint64_t timeNs){return message(k,2,timeNs,false);}
    bool offered() const {return offered_;}
    bool chosen() const {return chosen_;}
    std::uint64_t sent() const {return sent_;}
    // A new channel: a new session.
    void reset(){*this=MenuKeySender();}
private:
    std::vector<std::uint8_t> message(Key k,std::uint16_t state,std::uint64_t timeNs,bool regardless) {
        if(!chosen_ && !regardless)return {};
        std::vector<std::uint8_t> m(40,0);
        std::memcpy(m.data(),"SDP1",4);put(m,4,1,2);put(m,6,Type,2);put(m,8,40,4);put(m,12,epoch_,4);put(m,16,next_++,8);put(m,24,timeNs,8);
        put(m,32,static_cast<std::uint16_t>(k),2);put(m,34,state,2);
        ++sent_;return m;
    }
    std::vector<std::uint8_t> fromPhone_,toPhone_;
    bool offered_=false,chosen_=false,broken_=false;
    std::uint32_t epoch_=0;
    std::uint64_t next_=0,sent_=0;
    static std::uint64_t get(const std::vector<std::uint8_t>& b,std::size_t at,std::size_t n){std::uint64_t v=0;for(std::size_t i=0;i<n;++i)v|=std::uint64_t(b[at+i])<<(8*i);return v;}
    static void put(std::vector<std::uint8_t>& b,std::size_t at,std::uint64_t v,std::size_t n){for(std::size_t i=0;i<n;++i)b[at+i]=static_cast<std::uint8_t>(v>>(8*i));}
    static std::uint16_t type(const std::vector<std::uint8_t>& m){return static_cast<std::uint16_t>(get(m,6,2));}
    // Whole messages out of a stream; a partial one waits for its rest. An impossible length ends the parsing: the rest goes
    // on as it came.
    std::vector<std::vector<std::uint8_t>> split(std::vector<std::uint8_t>& buffer,const std::uint8_t* data,std::size_t size) {
        std::vector<std::vector<std::uint8_t>> out;
        if(broken_){out.emplace_back(data,data+size);return out;}
        buffer.insert(buffer.end(),data,data+size);
        std::size_t at=0;
        while(buffer.size()-at>=32) {
            const auto length=static_cast<std::size_t>(buffer[at+8]|(buffer[at+9]<<8)|(buffer[at+10]<<16)|(std::uint32_t(buffer[at+11])<<24));
            if(length<32 || length>4096 || std::memcmp(buffer.data()+at,"SDP1",4)!=0){broken_=true;out.emplace_back(buffer.begin()+static_cast<long>(at),buffer.end());buffer.clear();return out;}
            if(buffer.size()-at<length)break;
            out.emplace_back(buffer.begin()+static_cast<long>(at),buffer.begin()+static_cast<long>(at+length));at+=length;
        }
        buffer.erase(buffer.begin(),buffer.begin()+static_cast<long>(at));
        return out;
    }
};
}
