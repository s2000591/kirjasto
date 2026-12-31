#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cmath>

namespace kfx {
// SPSC. A busy display may miss a block, but cannot delay processing or read
// half a block. Write input before in-place effects and commit after mixing.
struct EffectTrace {
    struct Frame { float in, left, right, key, rawL, rawR; };
    static constexpr unsigned size = 16384, mask = size - 1;
    std::array<Frame,size> data {};
    std::atomic<unsigned> head{0}, tail{0};
    std::atomic<bool> enabled{false};
    unsigned start=0, count=0;
    void begin(const float* l,const float* r,int n,const float* key=nullptr) noexcept {
        count=0;
        if(!enabled.load(std::memory_order_relaxed)) return;
        start=head.load(std::memory_order_relaxed);
        count=std::min(unsigned(n), size-(start-tail.load(std::memory_order_acquire)));
        for(unsigned i=0;i<count;i++){
            auto& v=data[(start+i)&mask];
            v.rawL=l[i];v.rawR=r[i];v.in=.5f*(l[i]+r[i]); v.key=key?key[i]:0;
        }
    }
    void end(const float* l,const float* r) noexcept {
        for(unsigned i=0;i<count;i++){
            auto& v=data[(start+i)&mask]; v.left=l[i]; v.right=r[i];
        }
        if(count)head.store(start+count,std::memory_order_release);
        count=0;
    }
    template<class F> void drain(F f){
        auto t=tail.load(std::memory_order_relaxed),h=head.load(std::memory_order_acquire);
        while(t!=h)f(data[t++&mask]);
        tail.store(h,std::memory_order_release);
    }
};
}
