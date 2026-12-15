#include "local-vaaa.h"
#include "local-policy.h"
#include "ns3/wifi-net-device.h"
#include "ns3/wifi-mac.h"
#include "ns3/simulator.h"
#include <fstream>
#include <dlfcn.h>
using namespace ns3;
namespace sweetspot {
struct LocalVaaa::Radio {
    LocalPolicy policy;
    std::ofstream audit;
    Ptr<WifiMac> mac;
    uint32_t id;
    bool bridge;
    using Hook=int64_t(*)(void*,uint32_t,const uint8_t*,uint8_t,uint64_t,int64_t,uint32_t,uint32_t);
    static int64_t Build(void* ctx,uint32_t,const uint8_t*,uint8_t tid,uint64_t,int64_t now,uint32_t,uint32_t) noexcept {
        return static_cast<Radio*>(ctx)->policy.Limit(tid,now);
    }
    void Inspect(Ptr<const Packet> p,bool tx) {
        // Fixed IPv4 header only. Never copy bytes beyond the UDP header.
        unsigned offset=tx||!bridge ? 8:0;
        uint8_t b[36];
        if(p->GetSize()<offset+28) return;
        p->CopyData(b,offset+20);
        auto ip=b+offset;
        if(offset && (b[6]!=8 || b[7]!=0)) return;
        if(ip[0]!=0x45 || ip[9]!=17 || (ip[6]&63) || ip[7]) return;
        unsigned len=ip[2]*256+ip[3];
        if(len<28 || len>284 || len+offset!=p->GetSize()) return;
        p->CopyData(b,offset+28);
        LocalPolicy::Key k{};
        std::copy(ip+12,ip+24,k.begin());
        k.back()=tx;
        auto now=Simulator::Now().GetNanoSeconds();
        policy.Observe(k,(ip[1]>>5)>=6,now);
        // Output only. Each row forecasts the following observation at this AP.
        for(auto octet:k) audit<<unsigned(octet)<<'.';
        const auto& h=policy.seen.at(k);
        audit<<','<<tx<<','<<now<<','<<h.next<<','<<h.early<<'\n';
    }
    void Rx(Ptr<const Packet> p){ Inspect(p,false); }
    void Tx(Ptr<const Packet> p){ Inspect(p,true); }
    const char* trace() const {return bridge?"MacPromiscRx":"MacRx";}
};
using Clear=int(*)(uint32_t);
LocalVaaa::LocalVaaa(AssociationTracker& tracker,std::string name,bool predict,bool bridge,int64_t budget,bool window):prefix(name) {
    auto version=(uint32_t(*)())dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_limit_abi_version");
    auto set=(int(*)(uint32_t,uint8_t,Radio::Hook,void*))dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_airtime_set_v1");
    if(!version||version()!=1||!set||!dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_limit_clear_v1")||budget<=0)
        throw std::runtime_error("airtime ABI/budget");
    for(uint32_t i=0;i<tracker.GetNAps();++i){
        const auto& ap=tracker.GetAp(i);
        if(!ap.controlled) continue;
        for(uint32_t j=0;j<ap.node->GetNDevices();++j){
            auto dev=DynamicCast<WifiNetDevice>(ap.node->GetDevice(j));
            if(!dev) continue;
            auto r=std::make_unique<Radio>();
            r->policy.useWindow=window; r->policy.predict=predict; r->policy.budget=budget;
            r->bridge=bridge; r->mac=dev->GetMac(); r->id=ap.node->GetId();
            r->audit.open(prefix+"_pred_"+std::to_string(r->id)+".csv");
            if(!r->mac->TraceConnectWithoutContext(r->trace(),MakeCallback(&Radio::Rx,r.get())) ||
               !r->mac->TraceConnectWithoutContext("MacTx",MakeCallback(&Radio::Tx,r.get())) ||
               set(r->id,15,&Radio::Build,r.get())) throw std::runtime_error("local hook");
            radios.push_back(std::move(r));
        }
    }
    if(radios.empty()) throw std::runtime_error("no local radio");
}
LocalVaaa::~LocalVaaa()=default;
void LocalVaaa::Finish(){
    std::ofstream out(prefix+"_local.csv");
    out<<"ap,up,down,unmarked,streams,builds,reacted,forecast,window,forecasts,hits,restarts\n";
    auto clear=(Clear)dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_limit_clear_v1");
    for(auto& r:radios){
        auto& p=r->policy;
        uint64_t count=0,hits=0,restarts=0;
        for(const auto& [key,h]:p.seen){
            count+=h.window.forecasts;
            hits+=h.window.hits;
            restarts+=h.window.restarts;
        }
        out<<r->id<<','<<p.up<<','<<p.down<<','<<p.unmarked<<','<<p.seen.size()<<','<<p.builds<<','<<p.reacted<<','<<p.forecast<<','<<p.useWindow<<','<<count<<','<<hits<<','<<restarts<<"\n";
        r->audit.close();
        if(!r->audit) throw std::runtime_error("prediction log");
        if(clear(r->id)) throw std::runtime_error("clear");
        r->mac->TraceDisconnectWithoutContext(r->trace(),MakeCallback(&Radio::Rx,r.get()));
        r->mac->TraceDisconnectWithoutContext("MacTx",MakeCallback(&Radio::Tx,r.get()));
    }
    out.close();
    if(!out) throw std::runtime_error("audit");
}
}
