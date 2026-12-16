#include "../lib/arrival-window.h"
#include <cassert>
using sweetspot::ArrivalWindow;
int main(){
    for(int64_t gap:{11000,17000,31000}){
        ArrivalWindow w;
        w.Add(0,3000);
        assert(w.Cap(1,0,3000)==w.open);
        for(int i=1;i<=20;i++)w.Add(i*gap,3000);
        assert(w.period==gap && w.center==21*gap && w.radius==0);
        assert(w.Cap(w.center-2000,1000,3000)==3000);
        assert(w.Cap(w.center+1,0,3000)==w.open);
        auto resume=w.center+100000;
        w.Add(resume,3000);
        assert(w.restarts==1 && w.n==1 && w.center==resume+gap);
        for(int i=1;i<20;i++) w.Add(resume+i*gap+(i%2?1200:-1200),3000);
        assert(w.radius>750 && w.radius<=4500);
        assert(w.Cap(w.center,0,3000)==500);
        assert(w.Cap(w.center+w.radius+1,0,3000)==w.open);
    }
}
