// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>
namespace flatheadset {
struct Frame {
    uint32_t width, height;
    uint64_t sequence;
    std::vector<uint8_t> pixels; // tightly packed BGRA, complete native panel
};
class Frames {
public:
    Frames(uint32_t width,uint32_t height);
    // PUBLISHED, when given, receives the new picture's sequence (0 while paused: nothing is shown).
    bool publish(const uint8_t* pixels,size_t size,size_t stride,uint32_t width,uint32_t height,uint64_t* published=nullptr) noexcept;
    std::shared_ptr<const Frame> take();
    // Waits until the presentation took picture SEQUENCE or a later one; false after LIMIT or once closed.
    bool waitTaken(uint64_t sequence,std::chrono::milliseconds limit);
    void pause();
    void resume();
    void close();
    bool active() const;
private:
    bool publishFitted(const uint8_t* pixels,size_t size,size_t stride,uint32_t width,uint32_t height,uint64_t* published) noexcept;
    const uint32_t width_,height_;
    mutable std::mutex mutex_;
    bool active_=true, paused_=false;
    uint64_t sequence_=0, taken_=0;
    std::condition_variable takenChanged_;
    std::shared_ptr<const Frame> pending_;
};
}
