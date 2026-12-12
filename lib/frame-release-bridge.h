#ifndef SWEETSPOT_FRAME_RELEASE_BRIDGE_H
#define SWEETSPOT_FRAME_RELEASE_BRIDGE_H
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <vector>
namespace sweetspot {
// Pure optional heuristic: an upper allowance is NOT a reservation or proof
// that the queue/TXOP/BA window will actually produce a PPDU of this duration.
constexpr int64_t FRAME_BRIDGE_VHT_MAX_PPDU_NS=5484000; // fixed 802.11ac frontend scope
enum class FrameBridgeReason {Disabled,InvalidInput,NoVoice,UnknownClass,BeBkClass,StaleClass,
 WrongEpoch,NoCadence,JitteryCadence,StaleCadence,PendingUnserved,FutureEvidence,
 PhysicallyInfeasible,DeadlineCeilingMissing,DeadlineCeilingTooSmall,PhyCeilingTooSmall,
 AlreadySpans,RequestedSpanFeasible};
inline const char* FrameBridgeReasonName(FrameBridgeReason r){switch(r){
 case FrameBridgeReason::Disabled:return "disabled";case FrameBridgeReason::InvalidInput:return "invalid_input";
 case FrameBridgeReason::NoVoice:return "no_voice";case FrameBridgeReason::UnknownClass:return "unknown_class";
 case FrameBridgeReason::BeBkClass:return "be_bk_class";case FrameBridgeReason::StaleClass:return "stale_class";
 case FrameBridgeReason::WrongEpoch:return "wrong_epoch";case FrameBridgeReason::NoCadence:return "no_cadence";
 case FrameBridgeReason::JitteryCadence:return "jittery_cadence";case FrameBridgeReason::StaleCadence:return "stale_cadence";
 case FrameBridgeReason::PendingUnserved:return "pending_radio_unserved";case FrameBridgeReason::FutureEvidence:return "future_evidence";
 case FrameBridgeReason::PhysicallyInfeasible:return "physically_infeasible";case FrameBridgeReason::DeadlineCeilingMissing:return "deadline_service_ceiling_missing";
 case FrameBridgeReason::DeadlineCeilingTooSmall:return "deadline_service_ceiling_too_small";case FrameBridgeReason::PhyCeilingTooSmall:return "physical_ppdu_ceiling_too_small";
 case FrameBridgeReason::AlreadySpans:return "existing_allowance_already_spans";case FrameBridgeReason::RequestedSpanFeasible:return "requested_span_feasible";
 }return "unknown";}
struct FrameBridgePending {
 uint64_t epoch=0;int64_t creationNs=0,deadlineNs=0;
 bool radioServed=false,appReceived=false; // appReceived NEVER grants radio credit
};
struct FrameBridgeEvidence {
 uint64_t flow=0,epoch=0,observedClassEpoch=0;int64_t bss=-1;
 bool voice=true,sourceIsSta=false,observedRouteCurrent=false;
 uint8_t actualTid=255;int64_t classObservedNs=0;
 int64_t deadlineBudgetNs=4000000,totalPathFloorNs=1000000;
 std::vector<FrameBridgePending> pending;
};
struct FrameBridgeRequest {
 int64_t bss=-1,nowNs=0,guardedLimitNs=0,unguardedDeadlineServiceLimitNs=0;
 int64_t hardPpduLimitNs=FRAME_BRIDGE_VHT_MAX_PPDU_NS;
};
struct FrameBridgeDecision {
 int64_t limitNs=0,requestedSpanNs=0,estimatedRadioReleaseNs=0,uncertaintyNs=0;
 int64_t guardedLimitNs=0,deadlineServiceCeilingNs=0,hardPpduCeilingNs=0;
 uint64_t selectedFlow=0;uint32_t eligibleVoiceFlows=0,pendingRadioUnserved=0;
 bool allowanceRaised=false;FrameBridgeReason reason=FrameBridgeReason::Disabled;
};
class FrameReleaseBridge {
public:
 void SetEnabled(bool enabled){if(enabled!=m_enabled)m_cadence.clear();m_enabled=enabled;}
 bool Enabled()const{return m_enabled;}
 void Reset(){m_cadence.clear();}
 void SetMembership(uint64_t flow,int64_t bss,uint64_t epoch){
  if(!m_enabled)return;
  auto& state=m_cadence[flow];
  if(!state.registered||state.bss!=bss||state.epoch!=epoch){state=Cadence{};state.registered=true;state.bss=bss;state.epoch=epoch;}
 }
 // Called only by an EXISTING causal source callback. Does not read a native
 // accepted-send counter, future source schedule or receive result.
 bool ObserveSourceCreation(uint64_t flow,uint64_t epoch,int64_t creationNs,int64_t nowNs){
  if(!m_enabled||creationNs<0||creationNs>nowNs)return false;
  auto it=m_cadence.find(flow);if(it==m_cadence.end()||it->second.epoch!=epoch||it->second.bss<0)return false;
  auto& state=it->second;if(state.hasTx&&creationNs<=state.lastTx)return false;
  if(state.hasTx){const double gap=double(creationNs-state.lastTx);
   if(state.period>0&&gap>3*state.period){state.period=0;state.deviation=0;state.samples=0;}
   else if(state.period<=0){state.period=gap;state.deviation=0;state.samples=1;}
   else{state.deviation=.8*state.deviation+.2*std::abs(gap-state.period);state.period=.8*state.period+.2*gap;++state.samples;}}
  state.hasTx=true;state.lastTx=creationNs;return true;
 }
 FrameBridgeDecision Evaluate(const FrameBridgeRequest& request,const std::vector<FrameBridgeEvidence>& evidence)const{
  FrameBridgeDecision result;result.limitNs=result.guardedLimitNs=request.guardedLimitNs;result.deadlineServiceCeilingNs=request.unguardedDeadlineServiceLimitNs;result.hardPpduCeilingNs=request.hardPpduLimitNs;
  auto unchanged=[&](FrameBridgeReason reason){result.reason=reason;return result;};
  if(!m_enabled)return unchanged(FrameBridgeReason::Disabled);
  if(request.nowNs<0||request.bss<0||request.guardedLimitNs<0||request.hardPpduLimitNs<=0)return unchanged(FrameBridgeReason::InvalidInput);
  int64_t earliestFinish=std::numeric_limits<int64_t>::max();
  for(const auto& flow:evidence){
   if(!flow.voice||flow.bss!=request.bss)continue;
   if(flow.deadlineBudgetNs<=flow.totalPathFloorNs||flow.totalPathFloorNs<0)return unchanged(FrameBridgeReason::PhysicallyInfeasible);
   if(!flow.observedRouteCurrent||flow.actualTid>7)return unchanged(FrameBridgeReason::UnknownClass);
   if(flow.observedClassEpoch!=flow.epoch)return unchanged(FrameBridgeReason::WrongEpoch);
   if(flow.classObservedNs<0)return unchanged(FrameBridgeReason::InvalidInput);
   if(flow.classObservedNs>request.nowNs)return unchanged(FrameBridgeReason::FutureEvidence);
   if(request.nowNs-flow.classObservedNs>1000000000)return unchanged(FrameBridgeReason::StaleClass);
   if(flow.actualTid<=3)return unchanged(FrameBridgeReason::BeBkClass);
   for(const auto& pending:flow.pending){
    if(pending.epoch!=flow.epoch)continue;
    if(pending.creationNs<0||pending.deadlineNs<pending.creationNs)return unchanged(FrameBridgeReason::InvalidInput);
    if(pending.creationNs>request.nowNs)return unchanged(FrameBridgeReason::FutureEvidence);
    // Strictly expired deadlines only: equality remains pending regardless of
    // event ordering. App delivery alone is deliberately insufficient here.
    if(pending.deadlineNs>=request.nowNs&&!pending.radioServed)++result.pendingRadioUnserved;
   }
   auto it=m_cadence.find(flow.flow);
   if(it==m_cadence.end()||it->second.epoch!=flow.epoch||it->second.bss!=flow.bss)return unchanged(FrameBridgeReason::WrongEpoch);
   const auto& state=it->second;
   if(!state.hasTx||state.samples<4||!std::isfinite(state.period)||state.period<=0)return unchanged(FrameBridgeReason::NoCadence);
   if(!std::isfinite(state.deviation)||state.deviation>.15*state.period)return unchanged(FrameBridgeReason::JitteryCadence);
   if(state.lastTx>request.nowNs)return unchanged(FrameBridgeReason::FutureEvidence);
   if(double(request.nowNs-state.lastTx)>2.5*state.period)return unchanged(FrameBridgeReason::StaleCadence);
   long double next=static_cast<long double>(state.lastTx)+state.period;
   if(next<request.nowNs)next+=std::ceil((static_cast<long double>(request.nowNs)-next)/state.period)*state.period;
   // DL path is BEFORE radio, UL configured path is AFTER. This is a known
   // propagation-plan lower bound, NEVER evidence of actual AP queue readiness.
   const long double release=next+(flow.sourceIsSta?0:flow.totalPathFloorNs);
   const long double uncertainty=std::ceil(3*state.deviation); // same causal EWMA heuristic; not a CI
   const long double finish=std::ceil(release+uncertainty)+1; // strict spanning across a same-time release tie
   if(finish>std::numeric_limits<int64_t>::max())return unchanged(FrameBridgeReason::InvalidInput);
   ++result.eligibleVoiceFlows;
   if(finish<earliestFinish){earliestFinish=int64_t(finish);result.selectedFlow=flow.flow;result.estimatedRadioReleaseNs=int64_t(std::ceil(release));result.uncertaintyNs=int64_t(uncertainty);}
  }
  if(!result.eligibleVoiceFlows)return unchanged(FrameBridgeReason::NoVoice);
  if(result.pendingRadioUnserved)return unchanged(FrameBridgeReason::PendingUnserved);
  result.requestedSpanNs=earliestFinish-request.nowNs;
  if(result.requestedSpanNs<=request.guardedLimitNs)return unchanged(FrameBridgeReason::AlreadySpans);
  if(request.unguardedDeadlineServiceLimitNs==std::numeric_limits<int64_t>::max()||request.unguardedDeadlineServiceLimitNs<0)return unchanged(FrameBridgeReason::DeadlineCeilingMissing);
  if(result.requestedSpanNs>request.unguardedDeadlineServiceLimitNs)return unchanged(FrameBridgeReason::DeadlineCeilingTooSmall);
  if(result.requestedSpanNs>request.hardPpduLimitNs)return unchanged(FrameBridgeReason::PhyCeilingTooSmall);
  result.limitNs=result.requestedSpanNs;result.allowanceRaised=true;result.reason=FrameBridgeReason::RequestedSpanFeasible;return result;
 }
private:
 struct Cadence{bool registered=false,hasTx=false;int64_t bss=-1,lastTx=0;uint64_t epoch=0,samples=0;double period=0,deviation=0;};
 bool m_enabled=false;std::map<uint64_t,Cadence> m_cadence;
};
} // namespace sweetspot
#endif
