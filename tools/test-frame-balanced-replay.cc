#include "frame-deadline-engine.h"
#include "frame-batch-floor.h"
#include <iostream>
#include <map>
#include <cassert>
using namespace sweetspot;
constexpr FrameTime MS=1000000;
FrameMac Mac(unsigned x){return {0,0,0,0,uint8_t(x>>8),uint8_t(x)};}
struct Event {bool ack;uint64_t flow,seq;FrameTime tx;uint32_t sender;FrameMac peer;};
void Print(const FrameBuildDecision& d){
 std::cout<<"D "<<d.limitNs<<' '<<d.apNode<<' '<<d.tasks<<' '<<d.protectedFlows<<' '<<d.suppressedFlows<<' '<<d.physicallyIgnored<<' '<<d.unsalvageableSkipped<<' '<<d.fallbackServiceTasks<<' '<<d.limitingPrefix<<' '<<d.limitingAdjustedDeadlineNs<<' '<<d.prefixServiceNs<<' '<<d.radioServedOmitted;
 for(const auto& g:d.guardUses)std::cout<<" G "<<g.flow<<' '<<g.sourceIsSta<<' '<<int(g.priority)<<' '<<g.observedNode<<' '<<int(g.observedPeer[5])<<' '<<unsigned(g.observedTid)<<' '<<g.storedGuardNs<<' '<<g.appliedGuardNs<<' '<<int(g.reason)<<' '<<g.tasks;
 const auto& b=d.releaseBridge;std::cout<<" B "<<b.limitNs<<' '<<b.requestedSpanNs<<' '<<b.estimatedRadioReleaseNs<<' '<<b.uncertaintyNs<<' '<<b.guardedLimitNs<<' '<<b.deadlineServiceCeilingNs<<' '<<b.hardPpduCeilingNs<<' '<<b.selectedFlow<<' '<<b.eligibleVoiceFlows<<' '<<b.pendingRadioUnserved<<' '<<b.allowanceRaised<<' '<<int(b.reason)<<'\n';
}
int main(int argc,char**argv){
 assert(argc==3);const unsigned n=std::stoul(argv[1]),variant=std::stoul(argv[2]);
 assert(n==4||n==20||n==40);
 const bool priority=variant>=1,radio=variant>=2,node=variant>=2,bridge=variant>=3;
 FrameDeadlineEngine e(variant?FrameMode::VoiceAndGame:FrameMode::VoiceOnly,variant!=3,true,priority,radio,node);
 e.SetReleaseBridgeEnabled(bridge);
 std::vector<FrameAp> aps{{10,Mac(10),true},{20,Mac(20),true}};
 std::vector<FrameSta> stas;std::map<uint64_t,FrameFlowSpec> specs;
 for(unsigned i=0;i<n;++i){
  stas.push_back({100+i,Mac(100+i),int64_t(i%2?20:10),true});
  for(unsigned game=0;game<2;++game){
   const uint64_t id=1+2*i+game;
   FrameFlowSpec f{id,100+i,bool(i%2),game?FrameTrafficKind::Game:FrameTrafficKind::Voice,game?30*MS:4*MS,MS};
   if(variant==0&&game&&i==0)f.deadlineNs=MS;
   e.RegisterFlow(f);specs.emplace(id,f);
  }
 }
 e.SetMembership(aps,stas,0);
 std::multimap<unsigned,Event> events;uint64_t builds=0,raised=0,omitted=0,fallbacks=0;
 for(unsigned step=0;step<3000;++step){
  const FrameTime now=1000*MS+step*MS;
  if(step==800||step==1600){for(unsigned i=0;i<n;i+=3)stas[i].apNode=stas[i].apNode==10?20:10;e.SetMembership(aps,stas,now);}
  if(step==2200){aps[1].controlled=false;e.SetMembership(aps,stas,now);}
  while(!events.empty()&&events.begin()->first<=step){
   auto event=events.begin()->second;events.erase(events.begin());
   if(event.ack){auto a=e.RecordRadioAck(event.flow,event.seq,event.tx,event.sender,event.peer,now);std::cout<<"A "<<int(a.status)<<' '<<a.marked<<' '<<a.appReceived<<' '<<a.attemptEpoch<<' '<<a.currentEpoch<<' '<<a.deadlineNs<<'\n';}
   else e.RecordRx(event.flow,event.seq,event.tx,now);
  }
  if(step%20==0)for(const auto& [id,f]:specs){
   const unsigned i=(id-1)/2;
   if(variant==4&&step>1200&&i%3==0)continue; // stale cadence/rate evidence
   const auto& sta=stas[i];uint32_t sender=f.sourceIsSta?sta.node:uint32_t(sta.apNode);
   const auto peer=f.sourceIsSta?Mac(sta.apNode):sta.mac;const uint64_t seq=step/20;
   e.RecordTx(id,seq,now,now,f.kind==FrameTrafficKind::Voice?160:80);
   if(i%11==0)e.RecordTx(id,seq,now,now,160); // duplicate identity
   const uint8_t tid=variant>=3?6:(i%3==0?255:(i%2?0:6));
   if(variant!=4||step<100)e.ObserveRealtimeAttemptPhy(id,seq,now,sender,peer,65000000,now,tid);
   if(i%4!=0)events.emplace(step+1,Event{true,id,seq,now,sender,peer});
   if(i%7!=0)events.emplace(step+(i%3==0?6:1),Event{false,id,seq,now,sender,peer});
  }
  if(step%17==0){
   for(unsigned query=0;query<3;++query){
    const auto& sta=stas[(step+query)%n];const uint32_t sender=query==2?sta.node:aps[query].node;
    const auto peer=query==2?Mac(sta.apNode):sta.mac;
    auto d=e.DecideBuild(sender,peer,step%19==0?6:uint8_t(query),65000000,now,65535,1536);
    Print(d);++builds;raised+=d.releaseBridge.allowanceRaised;omitted+=d.radioServedOmitted;fallbacks+=d.fallbackServiceTasks;
    std::cout<<"L "<<ApplyFrameBatchFloor(d.limitNs,65000000,1600).returnedNs<<'\n';
   }
   for(const auto& f:e.DrainFeedback())std::cout<<"F "<<f.nowNs<<' '<<f.flow<<' '<<f.apNode<<' '<<f.matured<<' '<<f.onTime<<' '<<f.misses<<' '<<f.discardedMixed<<' '<<f.guardNs<<' '<<f.consecutiveMisses<<' '<<f.physicallyInfeasible<<'\n';
  }
 }
 e.Advance(4200*MS);
 for(const auto& [id,f]:e.GetStats())std::cout<<"S "<<id<<' '<<f.created<<' '<<f.matured<<' '<<f.onTime<<' '<<f.misses<<' '<<f.discardedMixed<<' '<<f.duplicateTx<<' '<<f.duplicateRx<<' '<<f.invalidFuture<<' '<<f.unsalvageableSkipped<<' '<<f.guardNs<<' '<<f.consecutiveMisses<<' '<<f.physicallyInfeasible<<' '<<f.radioAckPending<<' '<<f.radioAckAfterAppRx<<' '<<f.radioAckDuplicates<<' '<<f.radioDemandOmissions<<' '<<unsigned(f.observedTid)<<' '<<f.observedTidNs<<' '<<int(f.currentPriority)<<'\n';
 std::cout<<"C "<<builds<<' '<<raised<<' '<<omitted<<' '<<fallbacks<<'\n';
}
