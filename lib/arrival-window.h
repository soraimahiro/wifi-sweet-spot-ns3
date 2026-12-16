#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
namespace sweetspot {
struct ArrivalWindow {
    static constexpr int64_t open=std::numeric_limits<int64_t>::max();
    std::array<int64_t,16> t{};
    unsigned n=0;
    int64_t period=0,center=0,radius=0;
    uint64_t forecasts=0,hits=0,restarts=0;
    void Add(int64_t now,int64_t slack) {
        if(n && now<=t[n-1]) return;
        if(center) {
            ++forecasts;
            if(now>=center-radius && now<=center+radius) ++hits;
        }
        // Keep cadence through a pause, re-anchor phase on the first actual packet.
        if(n>=5 && period>0 && now-t[n-1]>period*5/2) {
            n=0;
            ++restarts;
        }
        if(n==t.size()) {
            std::move(t.begin()+1,t.end(),t.begin());
            --n;
        }
        t[n++]=now;
        if(n==1) {
            center=period ? now+period : 0;
            return;
        }
        std::array<int64_t,120> slopes{};
        unsigned m=0;
        for(unsigned i=0;i<n;i++) for(unsigned j=i+1;j<n;j++)
            slopes[m++]=(t[j]-t[i])/(j-i);
        std::sort(slopes.begin(),slopes.begin()+m);
        auto sample=(slopes[(m-1)/2]+slopes[m/2])/2;
        period=period && n<=4 ? (3*period+sample)/4 : sample;
        std::array<int64_t,16> projected{};
        for(unsigned i=0;i<n;i++) projected[i]=t[i]+(n-i)*period;
        std::sort(projected.begin(),projected.begin()+n);
        center=(projected[(n-1)/2]+projected[n/2])/2;
        auto spread=projected[n-1-n/10]-projected[n/10];
        radius=std::min<int64_t>({std::max(spread*2/3,n<=4?radius:0),period/3,slack*3/2});
        if(center<=now) center=now+period;
    }
    int64_t Cap(int64_t now,int64_t pathBefore,int64_t slack) const {
        // Stop at the upper edge. Actual submissions replace this forecast immediately.
        if(!center || now>center+radius) return open;
        auto floor=radius>slack/4?slack/6:0;
        return std::max(floor,center-radius+pathBefore-now);
    }
};
}
