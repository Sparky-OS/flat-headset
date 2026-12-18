// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
// The counters the app's own log prints so a real try shows the rate and where the time goes (row 1091: on the
// iPhone 8 Plus 33 head positions a second reached the computer where 60 were selected, and Core Motion's own count
// was 33.5). Each line is written by the thread that measures; nothing here locks.
namespace flatheadset::meter {
// A window of the last Max durations in milliseconds, and their nearest-rank percentiles.
class Durations {
public:
    static constexpr std::size_t Max=600;
    void add(double ms){if(values_.size()<Max)values_.push_back(ms);else values_[next_++%Max]=ms;}
    std::size_t count() const {return values_.size();}
    void clear(){values_.clear();next_=0;}
    // P from 0 to 100; 0 for an empty window.
    double percentile(double p) const {
        if(values_.empty())return 0;
        std::vector<double> sorted(values_);std::sort(sorted.begin(),sorted.end());
        const auto rank=static_cast<std::size_t>(std::ceil(p/100.0*static_cast<double>(sorted.size())));
        return sorted[std::min(sorted.size(),std::max<std::size_t>(rank,1))-1];
    }
    double max() const {return values_.empty()?0:*std::max_element(values_.begin(),values_.end());}
    // "a/b/c" for p10/p50/p90 (or the three percentiles named), one decimal.
    std::string three(double a=10,double b=50,double c=90) const {
        char text[64];std::snprintf(text,sizeof(text),"%.1f/%.1f/%.1f",percentile(a),percentile(b),percentile(c));return text;
    }
    std::string p50p95max() const {
        char text[64];std::snprintf(text,sizeof(text),"%.1f/%.1f/%.1f",percentile(50),percentile(95),max());return text;
    }
private:
    std::vector<double> values_;
    std::size_t next_=0;
};
// Core Motion's side: what the system granted for the interval asked, read from the readings' own timestamps (Apple,
// "deviceMotionUpdateInterval": "check the timestamps of the delivered CMDeviceMotion instances to determine the
// true update interval"), and how late the handler ran after each reading (a starved queue shows there: Apple's queue
// keeps every update, so a busy app delays readings rather than losing them).
class Readings {
public:
    explicit Readings(double askedSeconds=0):asked_(askedSeconds){}
    // STAMP is the reading's timestamp, HANDLER the phone's clock when the handler ran; both in ns of one clock.
    void add(std::uint64_t stamp,std::uint64_t handler) {
        if(count_ && stamp>last_)gaps_.add((stamp-last_)/1e6);
        if(!count_)first_=stamp;
        last_=stamp;++count_;
        if(handler>=stamp)late_.add((handler-stamp)/1e6);
    }
    std::uint64_t count() const {return count_;}
    double perSecond() const {return count_>1 && last_>first_?(count_-1)/((last_-first_)/1e9):0;}
    // "head tracking: Core Motion asked every 10.0 ms; 600 readings, 33.5 a second by their own timestamps; gaps p10/p50/p90
    // 29.9/30.0/30.1 ms; the handler ran p50/p95/max 0.8/2.0/6.1 ms after the reading" and EXTRA when given.
    std::string line(const std::string& extra={}) const {
        char text[400];
        std::snprintf(text,sizeof(text),"head tracking: Core Motion asked every %.1f ms; %llu readings, %.1f a second by their own timestamps; gaps p10/p50/p90 %s ms; the handler ran p50/p95/max %s ms after the reading",
            asked_*1000,static_cast<unsigned long long>(count_),perSecond(),gaps_.three().c_str(),late_.p50p95max().c_str());
        return extra.empty()?std::string(text):std::string(text)+"; "+extra;
    }
private:
    double asked_;
    std::uint64_t count_=0,first_=0,last_=0;
    Durations gaps_,late_;
};
// The publisher's side: poses sent a second for the rate selected, the time between poses, how late each went out
// after it was due (the worker's wait and the scheduler), readings the handler replaced before one was sent, and the
// turns a pose was due while no newer reading had come.
class Poses {
public:
    void published(std::uint64_t now,std::uint64_t due) {
        if(count_ && now>last_)between_.add((now-last_)/1e6);
        if(!count_)first_=now;
        last_=now;++count_;
        if(now>=due)late_.add((now-due)/1e6);
    }
    void starved(){++starved_;}
    std::uint64_t count() const {return count_;}
    double perSecond() const {return count_>1 && last_>first_?(count_-1)/((last_-first_)/1e9):0;}
    // "head tracking: 300 poses sent, 59.9 a second for 60 selected; between poses p10/p50/p90 16.6/16.7/16.8 ms; sent
    // p50/p95/max 0.9/1.9/2.3 ms after due; 200 readings replaced unsent; due without a newer reading 2 times"
    // REPLACED is counted by the sensor's thread (Client::offer) and handed in.
    std::string line(std::uint16_t selected,std::uint64_t replaced) const {
        char text[400];
        std::snprintf(text,sizeof(text),"head tracking: %llu poses sent, %.1f a second for %u selected; between poses p10/p50/p90 %s ms; sent p50/p95/max %s ms after due; %llu readings replaced unsent; due without a newer reading %llu times",
            static_cast<unsigned long long>(count_),perSecond(),static_cast<unsigned>(selected),between_.three().c_str(),late_.p50p95max().c_str(),
            static_cast<unsigned long long>(replaced),static_cast<unsigned long long>(starved_));
        return text;
    }
private:
    std::uint64_t count_=0,first_=0,last_=0,starved_=0;
    Durations between_,late_;
};
}
