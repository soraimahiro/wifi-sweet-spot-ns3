#pragma once
#include "arrival-window.h"
#include <map>
#include <array>
#include <algorithm>
#include <cstdint>
#include <limits>
namespace sweetspot {
struct LocalPolicy {
    using Key=std::array<uint8_t,13>;
    static constexpr int64_t open=std::numeric_limits<int64_t>::max();
    struct History {
        ArrivalWindow window;
        int64_t last=-1, next=open, early=open;
        std::array<int64_t,9> t{};
        unsigned n=0;
        void Add(int64_t now,int64_t budget) {
            // Start a new window after silence. Never infer missing sequence numbers.
            if(last>=0 && (now-last>=200000000 ||
                (next!=open && now-last>3*(next-last)))) n=0;
            last=now;
            next=early=open;
            if(n==t.size()) {
                std::move(t.begin()+1,t.end(),t.begin());
                --n;
            }
            t[n++]=now;
            if(n<2) return;
            // Median pair slope estimates spacing despite a delayed reception.
            std::array<int64_t,36> slopes{};
            unsigned count=0;
            for(unsigned i=0;i<n;i++) for(unsigned j=i+1;j<n;j++)
                slopes[count++]=(t[j]-t[i])/(j-i);
            std::sort(slopes.begin(),slopes.begin()+count);
            int64_t period=(slopes[(count-1)/2]+slopes[count/2])/2;
            if(period<=budget || period>=200000000) return;
            std::array<int64_t,9> phase{};
            for(unsigned i=0;i<n;i++) phase[i]=t[i]+(n-i)*period;
            std::sort(phase.begin(),phase.begin()+n);
            auto center=(phase[(n-1)/2]+phase[n/2])/2;
            if(center<=now || center-now>2*period) return;
            next=center;
            early=std::max(center-budget/2,phase[(n-1)/4]);
        }
    };
    std::map<Key,History> seen;
    bool predict;
    bool useWindow=false;
    int64_t budget;
    uint64_t up=0,down=0,unmarked=0,builds=0,reacted=0,forecast=0;
    void Observe(const Key& k,bool marked,int64_t now) {
        if(k.back()) ++down; else ++up;
        if(!marked) ++unmarked;
        auto& h=seen[k];
        if(useWindow) {
            h.window.Add(now,budget);
            h.last=now;
            h.next=h.window.center?h.window.center:open;
            h.early=h.next==open?open:h.next-h.window.radius;
        } else h.Add(now,budget);
    }
    int64_t Limit(uint8_t tid,int64_t now) {
        ++builds;
        if(tid>=6) return open;
        auto cap=open;
        for(auto& [k,h]:seen) {
            if(k.back() && now-h.last<budget/2) { ++reacted; return 0; }
            if(useWindow) {
                // Local timestamps already include the wired hop on downlink.
                // Keep v2's uplink lead, without inferring remote pending events.
                cap=std::min(cap,h.window.Cap(now,k.back()?0:-budget/4,budget));
            } else if(predict && h.next!=open && now<h.next+budget/2) {
                auto target=k.back()?h.next:h.early-budget/4;
                cap=std::min(cap,std::max<int64_t>(0,target-now));
            }
        }
        if(cap!=open) ++forecast;
        return cap;
    }
};
}
