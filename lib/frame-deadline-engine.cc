#include "frame-deadline-engine.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <optional>
namespace sweetspot {
namespace {
constexpr FrameTime EXCHANGE_RESERVE=300000; // bulk protection/ACK/access, outside PPDU
constexpr FrameTime RT_FIXED_SERVICE=200000; // RT preamble/ACK/access allowance
constexpr uint64_t RT_FALLBACK_RATE=6000000; // explicit conservative OFDM payload estimate
constexpr FrameTime RATE_MAX_AGE=1000000000;
constexpr FrameTime RECHECK_PERIOD=2000000000;
constexpr double EPSILON=.005;
constexpr uint64_t SUPPRESS_AFTER=40;
FrameTime Add(FrameTime a,FrameTime b){if(b>0&&a>FRAME_NO_LIMIT-b)return FRAME_NO_LIMIT;return a+b;}
FrameTime RoundGuard(double guard){return static_cast<FrameTime>(std::ceil(std::max(0.0,guard)));}
// Build-local state: keep deadline calculations separate from flow bookkeeping.
struct FrameDemandPlan {
    // Until a guard changes a deadline, both bounds use the same tasks.
    void Append(FrameTask task, FrameTime ceilingDeadline) {
        if (!ceilingTasks && task.adjustedDeadlineNs != ceilingDeadline) {
            ceilingTasks = tasks;
        }
        if (ceilingTasks) {
            auto ceilingTask = task;
            ceilingTask.adjustedDeadlineNs = ceilingDeadline;
            ceilingTasks->push_back(ceilingTask);
        }
        tasks.push_back(task);
    }

    FrameBuildDecision Bound(FrameTime now) {
        auto result = FrameDeadlineEngine::BoundTasks(std::move(tasks), now, EXCHANGE_RESERVE);
        result.apNode = metadata.apNode;
        result.protectedFlows = metadata.protectedFlows;
        result.suppressedFlows = metadata.suppressedFlows;
        result.physicallyIgnored = metadata.physicallyIgnored;
        result.unsalvageableSkipped = metadata.unsalvageableSkipped;
        result.radioServedOmitted = metadata.radioServedOmitted;
        result.guardUses = std::move(metadata.guardUses);
        return result;
    }

    FrameBuildDecision metadata;
    std::vector<FrameTask> tasks;
    std::optional<std::vector<FrameTask>> ceilingTasks;
};

std::optional<FrameTime> NextDeadlineForecast(
    bool hasTx, uint64_t samples, double period, double deviation,
    FrameTime lastTx, FrameTime budget, FrameTime now) {
    const bool usable = hasTx && samples >= 4 && period > 0 &&
        deviation <= .15 * period && lastTx <= now &&
        double(now - lastTx) <= 2.5 * period;
    if (!usable) {
        return std::nullopt;
    }
    double next = double(lastTx) + period;
    if (next < double(now)) {
        next += std::ceil((double(now) - next) / period) * period;
    }
    return Add(FrameTime(std::floor(next)), budget) -
        FrameTime(std::ceil(3 * deviation));
}

}
FrameAuditAssessment AssessFrameTransmission(const std::vector<FrameAuditCandidate>& candidates,uint64_t rate,FrameTime now,FrameTime duration,uint32_t mpdus){
 FrameAuditAssessment a;
 for(const auto& c:candidates)if(c.buildNs<=now&&c.rate==rate){a.ids.push_back(c.id);a.minBuildNs=std::min(a.minBuildNs,c.buildNs);a.maxBuildNs=std::max(a.maxBuildNs,c.buildNs);a.minLimitNs=std::min(a.minLimitNs,c.limitNs);a.maxLimitNs=std::max(a.maxLimitNs,c.limitNs);}
 if(a.ids.empty())return a;
 a.match=a.ids.size()==1?FrameAuditMatch::Unique:(a.minLimitNs==a.maxLimitNs?FrameAuditMatch::SameCap:FrameAuditMatch::Ambiguous);
 if(mpdus<=1)a.enforcement=FrameEnforcement::SingleException;
 else if(a.minLimitNs>0&&duration<=a.minLimitNs)a.enforcement=FrameEnforcement::PassAll;
 else if(a.maxLimitNs!=FRAME_NO_LIMIT&&(a.maxLimitNs<=0||duration>a.maxLimitNs))a.enforcement=FrameEnforcement::FailAll;
 else a.enforcement=FrameEnforcement::Ambiguous;
 return a;
}
const char* FrameRadioAckStatusName(FrameRadioAckStatus status){switch(status){case FrameRadioAckStatus::Disabled:return "Disabled";case FrameRadioAckStatus::UnknownFlow:return "UnknownFlow";case FrameRadioAckStatus::InvalidTime:return "InvalidTime";case FrameRadioAckStatus::UnknownSequence:return "UnknownSequence";case FrameRadioAckStatus::TimestampMismatch:return "TimestampMismatch";case FrameRadioAckStatus::WrongRoute:return "WrongRoute";case FrameRadioAckStatus::WrongEpoch:return "WrongEpoch";case FrameRadioAckStatus::Duplicate:return "Duplicate";case FrameRadioAckStatus::NoPendingAttempt:return "NoPendingAttempt";case FrameRadioAckStatus::Expired:return "Expired";case FrameRadioAckStatus::MarkedPending:return "MarkedPending";case FrameRadioAckStatus::MarkedAfterAppRx:return "MarkedAfterAppRx";}return "UnknownStatus";}
FrameDeadlineEngine::FrameDeadlineEngine(FrameMode mode,bool gameGuardEnabled,bool directionalPath,bool priorityAware,bool radioServiceAware,bool nodeGuardAware):m_mode(mode),m_gameGuardEnabled(gameGuardEnabled),m_directionalPath(directionalPath),m_priorityAware(priorityAware),m_radioServiceAware(radioServiceAware),m_nodeGuardAware(nodeGuardAware){}
void FrameDeadlineEngine::SetExposureGuardEnabled(bool enabled){
 if(!m_flows.empty())throw std::invalid_argument("configure exposure guard before registering flows");
 m_exposureGuardEnabled=enabled;if(enabled)m_exposureLedger.Start(0);
}
void FrameDeadlineEngine::StartExposureObservations(FrameTime now){if(m_exposureGuardEnabled)m_exposureLedger.Start(now);}
exposure::Context FrameDeadlineEngine::GetExposureTransmissionContext(uint32_t sender,const FrameMac& peer,uint8_t tid)const{
 exposure::Context c;c.sender=sender;c.peer=peer;c.tid=tid;
 int64_t ap=-1;const auto direct=m_aps.find(sender);
 if(direct!=m_aps.end()){
  for(const auto& [node,sta]:m_stas)if(sta.mac==peer&&sta.apNode==int64_t(sender)){ap=sender;break;}
 }else{const auto sta=m_stas.find(sender);if(sta!=m_stas.end()&&sta->second.apNode>=0){
  const auto a=m_aps.find(uint32_t(sta->second.apNode));if(a!=m_aps.end()&&a->second.mac==peer)ap=sta->second.apNode;}}
 if(ap<0)return c;const auto a=m_aps.find(uint32_t(ap));const auto epoch=m_exposureEpochs.find(uint32_t(ap));
 if(a==m_aps.end()||!a->second.controlled||epoch==m_exposureEpochs.end())return c;
 c.known=true;c.bss=ap;c.epoch=epoch->second;return c;
}
exposure::Context FrameDeadlineEngine::ExposureFlowContext(const Flow& f,FrameTime now)const{
 uint32_t sender=0;FrameMac peer{};
 if(PriorityClass(f,now)==FrameObservedPriority::Unknown||!ExpectedLink(f,sender,peer))return {};
 return GetExposureTransmissionContext(sender,peer,f.rtTid);
}
void FrameDeadlineEngine::RecordExposureTransmission(exposure::Context c,FrameTime start,FrameTime duration,FrameTime now){
 if(!m_exposureGuardEnabled)return;
 // Current start cannot affect an earlier expired cohort. Mature old demand
 // before pruning any ledger history; then append the paired TX observation.
 Advance(now);m_exposureLedger.Record(c,start,duration,now);PruneExposureAfterMaturity(now);
}
void FrameDeadlineEngine::PruneExposureAfterMaturity(FrameTime now){
 if(!m_exposureGuardEnabled)return;FrameTime earliest=now;
 // RX/ACK-served and mixed-epoch attempts still need their history until the
 // original deadline's feedback is computed. Do not retain only unserved work.
 for(const auto& [id,f]:m_flows)for(const auto& [seq,a]:f.attempts)earliest=std::min(earliest,a.tx);
 m_exposureLedger.Prune(earliest);
}
std::vector<FrameExposureFeedback> FrameDeadlineEngine::DrainExposureFeedback(){auto rows=std::move(m_exposureFeedback);m_exposureFeedback.clear();return rows;}
void FrameDeadlineEngine::SetReleaseBridgeEnabled(bool enabled){
 if(enabled&&(!m_priorityAware||!m_radioServiceAware))throw std::invalid_argument("release bridge requires actual-priority and radio-ACK modes");
 m_releaseBridgeEnabled=enabled;m_releaseBridge.SetEnabled(enabled);
 if(enabled)for(const auto& [id,f]:m_flows)m_releaseBridge.SetMembership(id,f.ap,f.epoch);
}
void FrameDeadlineEngine::RegisterFlow(const FrameFlowSpec& spec){
 if(spec.deadlineNs<=0||spec.pathFloorNs<0||m_flows.count(spec.id))throw std::invalid_argument("invalid/duplicate frame flow");
 Flow flow;flow.spec=spec;flow.stats.physicallyInfeasible=spec.deadlineNs<=spec.pathFloorNs;
 m_flows.emplace(spec.id,std::move(flow));
}
bool FrameDeadlineEngine::Included(const Flow& f)const{return f.spec.kind==FrameTrafficKind::Voice||m_mode==FrameMode::VoiceAndGame;}
void FrameDeadlineEngine::SetMembership(const std::vector<FrameAp>& aps,const std::vector<FrameSta>& stas,FrameTime now){
 std::map<uint32_t,FrameAp> apMap;std::map<uint32_t,FrameSta> staMap;
 for(const auto& ap:aps)apMap.emplace(ap.node,ap);for(const auto& sta:stas)staMap.emplace(sta.node,sta);
 // Any RT membership change invalidates guards for every flow of either AP.
 std::map<uint32_t,std::vector<uint64_t>> oldIds,newIds;
 for(const auto& [id,f]:m_flows){if(f.ap>=0&&Included(f))oldIds[uint32_t(f.ap)].push_back(id);
  const auto sta=staMap.find(f.spec.staNode);if(sta!=staMap.end()&&sta->second.apNode>=0&&Included(f))newIds[uint32_t(sta->second.apNode)].push_back(id);}
 std::vector<uint32_t> changed;
 for(const auto& [node,ap]:apMap)if(oldIds[node]!=newIds[node])changed.push_back(node);
 if(m_exposureGuardEnabled)for(auto node:changed)++m_exposureEpochs[node];
 for(auto& [id,f]:m_flows){
  const auto sta=staMap.find(f.spec.staNode);const int64_t next=sta==staMap.end()?-1:sta->second.apNode;
  auto changedAp=[&](int64_t ap){return ap>=0&&std::find(changed.begin(),changed.end(),uint32_t(ap))!=changed.end();};
  const bool reset=f.ap!=next||changedAp(f.ap)||changedAp(next);
  if(reset){if(m_exposureGuardEnabled)f.exposureState.Reset();++f.epoch;f.guardNs=0;f.consecutiveMisses=0;f.recheckOrigin=now;f.stats.guardNs=0;f.stats.consecutiveMisses=0;}
  f.ap=next;
  if(m_releaseBridgeEnabled)m_releaseBridge.SetMembership(id,f.ap,f.epoch);
 }
 m_aps=std::move(apMap);m_stas=std::move(staMap);
 // Mature old-epoch attempts as discarded feedback rather than attributing them to a new AP.
 Advance(now);
}
void FrameDeadlineEngine::RecordTx(uint64_t id,uint64_t seq,FrameTime tx,FrameTime now,uint64_t bytes){
 auto found=m_flows.find(id);if(found==m_flows.end())return;auto& f=found->second;
 if(tx>now){++f.stats.invalidFuture;return;}Advance(now);
 auto [seen,first]=f.seen.emplace(seq,Seen{tx,false,f.epoch,false});
 if(!first){if(seen->second.tx!=tx)throw std::invalid_argument("frame sequence reused with another timestamp");++f.stats.duplicateTx;return;}
 if(!f.hasTx)f.recheckOrigin=now;
 ++f.stats.created;auto [attempt,inserted]=f.attempts.emplace(seq,Attempt{tx,bytes,f.epoch,false,false});
 if(m_releaseBridgeEnabled)m_releaseBridge.ObserveSourceCreation(id,f.epoch,tx,now);
 if(m_exposureGuardEnabled)attempt->second.exposureContext=ExposureFlowContext(f,now);
 if(!f.hasTx||tx>f.lastTx){if(f.hasTx){const double gap=double(tx-f.lastTx);
   if(f.periodNs>0&&gap>3*f.periodNs){f.periodNs=0;f.deviationNs=0;f.cadenceSamples=0;}
   else if(f.periodNs<=0){f.periodNs=gap;f.deviationNs=0;f.cadenceSamples=1;}
   else{f.deviationNs=.8*f.deviationNs+.2*std::abs(gap-f.periodNs);f.periodNs=.8*f.periodNs+.2*gap;++f.cadenceSamples;}}
  f.hasTx=true;f.lastTx=tx;f.lastBytes=bytes;}
}
void FrameDeadlineEngine::RecordRx(uint64_t id,uint64_t seq,FrameTime tx,FrameTime now){
 auto flow=m_flows.find(id);if(flow==m_flows.end())return;auto& f=flow->second;
 if(tx>now){++f.stats.invalidFuture;return;}
 auto seen=f.seen.find(seq);if(seen==f.seen.end()||seen->second.tx!=tx)return;
 if(seen->second.received){++f.stats.duplicateRx;return;}seen->second.received=true;
 auto attempt=f.attempts.find(seq);if(attempt!=f.attempts.end()&&attempt->second.tx==tx){
  attempt->second.received=true;attempt->second.onTime=now-tx<=f.spec.deadlineNs;
  if(m_exposureGuardEnabled)attempt->second.rxNs=now;
  // A first timely reception is already irreversible causal evidence: restore
  // the selective gate immediately, while integral guard credit still waits
  // for this attempt's strict expired-deadline cohort exactly once.
  if(attempt->second.onTime&&attempt->second.epoch==f.epoch&&Included(f)&&!f.stats.physicallyInfeasible){f.consecutiveMisses=0;f.recheckOrigin=now;f.stats.consecutiveMisses=0;}
 }
 Advance(now);
}
FrameRadioAckResult FrameDeadlineEngine::RecordRadioAck(uint64_t id,uint64_t seq,FrameTime tx,
    uint32_t sender,const FrameMac& peer,FrameTime now){
 FrameRadioAckResult result;
 if(!m_radioServiceAware)return result;
 result.status=FrameRadioAckStatus::UnknownFlow;
 auto found=m_flows.find(id);if(found==m_flows.end())return result;auto& f=found->second;
 result.currentEpoch=f.epoch;
 if(tx>now||now<m_now){result.status=FrameRadioAckStatus::InvalidTime;return result;}
 auto seen=f.seen.find(seq);
 if(seen==f.seen.end()){result.status=FrameRadioAckStatus::UnknownSequence;return result;}
 result.attemptEpoch=seen->second.epoch;
 if(seen->second.tx!=tx){result.status=FrameRadioAckStatus::TimestampMismatch;return result;}
 uint32_t expected=0;FrameMac receiver{};
 if(!ExpectedLink(f,expected,receiver)||sender!=expected||peer!=receiver){result.status=FrameRadioAckStatus::WrongRoute;return result;}
 if(seen->second.epoch!=f.epoch){result.status=FrameRadioAckStatus::WrongEpoch;return result;}
 result.appReceived=seen->second.received;
 if(seen->second.radioServed){++f.stats.radioAckDuplicates;result.status=FrameRadioAckStatus::Duplicate;return result;}
 auto attempt=f.attempts.find(seq);
 if(attempt==f.attempts.end()){result.status=FrameRadioAckStatus::NoPendingAttempt;return result;}
 auto& a=attempt->second;result.deadlineNs=Add(a.tx,f.spec.deadlineNs);
 if(a.epoch!=f.epoch){result.status=FrameRadioAckStatus::WrongEpoch;return result;}
 if(result.deadlineNs<now){result.status=FrameRadioAckStatus::Expired;return result;}
 // Deliberately do not Advance(): ACK must not mature cohorts, grant integral
 // success, restore the selective gate, or change cadence. Existing events do.
 a.radioServed=true;if(m_exposureGuardEnabled)a.ackNs=now;seen->second.radioServed=true;m_now=now;
 result.appReceived=a.received;result.marked=true;
 if(a.received){++f.stats.radioAckAfterAppRx;result.status=FrameRadioAckStatus::MarkedAfterAppRx;}
 else{++f.stats.radioAckPending;result.status=FrameRadioAckStatus::MarkedPending;}
 return result;
}

void FrameDeadlineEngine::Advance(FrameTime now){
 if(now<m_now)throw std::invalid_argument("frame engine cannot read retrospective/future-contaminated state");
 m_now=now;
 for(auto& [id,f]:m_flows){if(now<=f.cutoff)continue;
  uint64_t matured=0,good=0,mixed=0;
  for(auto it=f.attempts.begin();it!=f.attempts.end();){
   if(Add(it->second.tx,f.spec.deadlineNs)>=now){++it;continue;}
   ++f.stats.matured;f.stats.onTime+=it->second.onTime;f.stats.misses+=!it->second.onTime;
   if(it->second.epoch!=f.epoch){++mixed;++f.stats.discardedMixed;}
   else{++matured;good+=it->second.onTime;
    if(m_exposureGuardEnabled&&Included(f)&&!f.stats.physicallyInfeasible){
     const auto& a=it->second;const FrameTime begin=Add(a.tx,f.spec.sourceIsSta?0:f.spec.pathFloorNs);
     const FrameTime stop=std::min({Add(a.tx,f.spec.deadlineNs),a.rxNs,a.ackNs,now});
     const auto measurement=m_exposureLedger.Measure(a.exposureContext,begin,stop,now);const double old=f.guardNs;
     const auto result=f.exposureState.Update(old,f.spec.deadlineNs,measurement,!a.onTime);
     f.guardNs=result.guard;
     if(ZeroStoredBeGuard(f,now)||(f.spec.kind==FrameTrafficKind::Game&&!m_gameGuardEnabled))f.guardNs=0;
     f.stats.exposureSamples+=result.updated;f.stats.exposureUnavailable+=!result.updated;
     m_exposureFeedback.push_back({now,id,it->first,a.exposureContext,measurement,!a.onTime,old,f.guardNs,result.ceiling,result.weight,result.updated});
    }
   }
   it=f.attempts.erase(it);
  }
  f.cutoff=now;
  if(matured&&Included(f)&&!f.stats.physicallyInfeasible){
   const double step=std::min(500000.0,.25*double(f.spec.deadlineNs));
   // Mechanism ablation only: keep game attempts/cadence/deadline/suppression,
   // but remove its integral penalty. Voice update is exactly unchanged.
   if(ZeroStoredBeGuard(f,now))f.guardNs=0;
   else if(!m_exposureGuardEnabled&&(f.spec.kind==FrameTrafficKind::Voice||m_gameGuardEnabled))
    f.guardNs=std::clamp(f.guardNs+step*(double(matured-good)-EPSILON*double(matured)),0.0,double(f.spec.deadlineNs));
   else if(!m_exposureGuardEnabled||(f.spec.kind==FrameTrafficKind::Game&&!m_gameGuardEnabled))f.guardNs=0;
   if(good){f.consecutiveMisses=0;f.recheckOrigin=now;}else f.consecutiveMisses+=matured;
  }
  f.stats.guardNs=RoundGuard(f.guardNs);f.stats.consecutiveMisses=f.consecutiveMisses;
  if(matured||mixed)m_feedback.push_back({now,id,f.ap,matured,good,matured-good,mixed,RoundGuard(f.guardNs),f.consecutiveMisses,f.stats.physicallyInfeasible});
 }
 PruneExposureAfterMaturity(now);
}
bool FrameDeadlineEngine::Protected(const Flow& f,FrameTime now)const{
 if(PriorityClass(f,now)==FrameObservedPriority::HigherPriority)return true;
 if(f.consecutiveMisses<SUPPRESS_AFTER)return true;
 const FrameTime width=std::min(FrameTime(250000000),std::max(FrameTime(50000000),FrameTime(3*f.periodNs)));
 const FrameTime age=std::max(FrameTime(0),now-f.recheckOrigin);return age%RECHECK_PERIOD<width;
}
bool FrameDeadlineEngine::ExpectedLink(const Flow& f,uint32_t& sender,FrameMac& peer)const{
 const auto sta=m_stas.find(f.spec.staNode);if(sta==m_stas.end()||f.ap<0)return false;
 const auto ap=m_aps.find(uint32_t(f.ap));if(ap==m_aps.end())return false;
 if(f.spec.sourceIsSta){sender=f.spec.staNode;peer=ap->second.mac;}else{sender=ap->second.node;peer=sta->second.mac;}return true;
}
FrameObservedPriority FrameDeadlineEngine::PriorityClass(const Flow& f,FrameTime now)const{
 if(!m_priorityAware||f.rtTid>7||!f.rtRate||f.rtRateTime>now||now-f.rtRateTime>RATE_MAX_AGE||f.rtTidEpoch!=f.epoch)return FrameObservedPriority::Unknown;
 uint32_t sender=0;FrameMac peer{};
 if(!ExpectedLink(f,sender,peer)||f.observedTxNode!=sender||f.observedPeer!=peer)return FrameObservedPriority::Unknown;
 return f.rtTid<=3?FrameObservedPriority::BeBk:FrameObservedPriority::HigherPriority;
}
const char* FrameGuardReasonName(FrameGuardReason reason){
 switch(reason){
 case FrameGuardReason::RetainedUnknown:return "retained_unknown_class";
 case FrameGuardReason::DownlinkBeQueueDrain:return "downlink_be_queue_drain";
 case FrameGuardReason::UplinkOwnSameTid:return "uplink_own_sender_peer_same_tid";
 case FrameGuardReason::RetainedOtherNode:return "retained_competing_node";
 case FrameGuardReason::RetainedOtherPeer:return "retained_other_peer";
 case FrameGuardReason::RetainedOtherTid:return "retained_other_tid";
 case FrameGuardReason::RetainedHigherPriority:return "retained_higher_priority";
 }return "invalid";
}
bool FrameDeadlineEngine::ZeroStoredBeGuard(const Flow& f,FrameTime now)const{
 return PriorityClass(f,now)==FrameObservedPriority::BeBk&&(!m_nodeGuardAware||!f.spec.sourceIsSta);
}
FrameGuardUse FrameDeadlineEngine::GuardForBuild(const Flow& f,uint32_t sender,const FrameMac& peer,uint8_t tid,FrameTime now)const{
 FrameGuardUse use;use.flow=f.spec.id;use.sourceIsSta=f.spec.sourceIsSta;use.priority=PriorityClass(f,now);
 use.observedNode=f.observedTxNode;use.observedPeer=f.observedPeer;use.observedTid=f.rtTid;
 use.storedGuardNs=use.appliedGuardNs=RoundGuard(f.guardNs);
 if(use.priority==FrameObservedPriority::Unknown)return use;
 if(use.priority==FrameObservedPriority::HigherPriority){use.reason=FrameGuardReason::RetainedHigherPriority;return use;}
 if(!f.spec.sourceIsSta){use.appliedGuardNs=0;use.reason=FrameGuardReason::DownlinkBeQueueDrain;return use;}
 if(sender!=f.observedTxNode){use.reason=FrameGuardReason::RetainedOtherNode;return use;}
 if(peer!=f.observedPeer){use.reason=FrameGuardReason::RetainedOtherPeer;return use;}
 if(tid!=f.rtTid){use.reason=FrameGuardReason::RetainedOtherTid;return use;}
 use.appliedGuardNs=0;use.reason=FrameGuardReason::UplinkOwnSameTid;return use;
}
bool FrameDeadlineEngine::ObserveRealtimeAttemptPhy(uint64_t id,uint64_t seq,FrameTime tx,uint32_t sender,
    const FrameMac& peer,uint64_t rate,FrameTime now,uint8_t actualTid){
 auto flow=m_flows.find(id);if(flow==m_flows.end()||tx>now||now<m_now||!rate)return false;
 const auto seen=flow->second.seen.find(seq);
 if(seen==flow->second.seen.end()||seen->second.tx!=tx||seen->second.epoch!=flow->second.epoch)return false;
 uint32_t expected=0;FrameMac receiver{};
 if(!ExpectedLink(flow->second,expected,receiver)||sender!=expected||peer!=receiver)return false;
 ObserveRealtimePhy(id,sender,peer,rate,now,actualTid);return true;
}
void FrameDeadlineEngine::ObserveRealtimePhy(uint64_t id,uint32_t sender,const FrameMac& peer,uint64_t rate,FrameTime now,uint8_t actualTid){
 Advance(now);auto flow=m_flows.find(id);if(flow==m_flows.end()||!rate)return;
 uint32_t expected=0;FrameMac receiver{};if(!ExpectedLink(flow->second,expected,receiver)||sender!=expected||peer!=receiver)return;
 auto& f=flow->second;f.observedTxNode=sender;f.observedPeer=peer;f.rtRate=rate;f.rtRateTime=now;f.rtTid=actualTid;f.rtTidEpoch=f.epoch;
 // Only observed current-link BE/BK changes the guard, never app kind or future class.
 if(ZeroStoredBeGuard(f,now)){f.guardNs=0;f.stats.guardNs=0;}
}
FrameTime FrameDeadlineEngine::OwnService(const Flow& f,uint64_t bytes,FrameTime now,bool& fallback)const{
 uint32_t sender=0;FrameMac peer{};fallback=!ExpectedLink(f,sender,peer)||f.rtRate==0||f.rtRateTime>now||now-f.rtRateTime>RATE_MAX_AGE||f.observedTxNode!=sender||f.observedPeer!=peer;
 const uint64_t rate=fallback?RT_FALLBACK_RATE:f.rtRate;
 const double payload=double(bytes?bytes:256)+64.0;
 return Add(RT_FIXED_SERVICE,FrameTime(std::ceil(payload*8e9/double(rate))));
}
FrameBuildDecision FrameDeadlineEngine::BoundTasks(std::vector<FrameTask> tasks,FrameTime now,FrameTime reserve){
 FrameBuildDecision result;result.tasks=tasks.size();if(tasks.empty())return result;
 std::stable_sort(tasks.begin(),tasks.end(),[](const auto& a,const auto& b){return a.adjustedDeadlineNs<b.adjustedDeadlineNs;});
 FrameTime service=0,best=FRAME_NO_LIMIT;
 for(std::size_t i=0;i<tasks.size();++i){service=Add(service,tasks[i].serviceNs);result.fallbackServiceTasks+=tasks[i].fallbackRate;
  const long double room=static_cast<long double>(tasks[i].adjustedDeadlineNs)-now-service-reserve;
  const FrameTime cap=room<=0?0:(room>=FRAME_NO_LIMIT?FRAME_NO_LIMIT:FrameTime(std::floor(room)));
  if(cap<best){best=cap;result.limitingPrefix=i+1;result.limitingAdjustedDeadlineNs=tasks[i].adjustedDeadlineNs;result.prefixServiceNs=service;}
 }
 result.limitNs=best;return result;
}
FrameBuildDecision FrameDeadlineEngine::DecideBuild(
    uint32_t sender, const FrameMac& peer, uint8_t tid, uint64_t,
    FrameTime now, uint32_t, uint32_t) {
    Advance(now);
    FrameDemandPlan demand;
    auto& meta = demand.metadata;
    if (tid > 3) {
        return meta;
    }

    int64_t ap = -1;
    if (m_aps.find(sender) != m_aps.end()) {
        ap = sender;
    } else {
        const auto sta = m_stas.find(sender);
        if (sta != m_stas.end()) {
            ap = sta->second.apNode;
        }
    }
    const auto apInfo = ap < 0 ? m_aps.end() : m_aps.find(uint32_t(ap));
    if (apInfo == m_aps.end() || !apInfo->second.controlled) {
        return meta;
    }
    meta.apNode = ap;

    // 1. Collect observed demand and one qualified forecast per protected flow.
    for (auto& [id, flow] : m_flows) {
        if (flow.ap != ap || !Included(flow)) {
            continue;
        }
        if (flow.stats.physicallyInfeasible) {
            ++meta.physicallyIgnored;
            continue;
        }
        if (!Protected(flow, now)) {
            ++meta.suppressedFlows;
            continue;
        }

        const FrameTime tail = m_directionalPath && !flow.spec.sourceIsSta
            ? 0 : flow.spec.pathFloorNs;
        FrameGuardUse guardUse;
        if (m_nodeGuardAware) {
            guardUse = GuardForBuild(flow, sender, peer, tid, now);
        }
        const FrameTime guard = m_nodeGuardAware
            ? guardUse.appliedGuardNs : RoundGuard(flow.guardNs);
        // Cache this pure classification once per flow, rather than per task.
        const bool relaxVoiceGuard = m_releaseBridgeEnabled &&
            flow.spec.kind == FrameTrafficKind::Voice &&
            PriorityClass(flow, now) == FrameObservedPriority::HigherPriority;
        const FrameTime ceilingGuard = relaxVoiceGuard ? 0 : guard;
        bool added = false;

        auto append = [&](FrameTime deadline, uint64_t bytes, bool forecast) {
            bool fallback = false;
            const FrameTime service = OwnService(flow, bytes, now, fallback);
            demand.Append({id, deadline - tail - guard, service, forecast, fallback},
                          deadline - tail - ceilingGuard);
            added = true;
            if (m_nodeGuardAware) {
                ++guardUse.tasks;
            }
        };

        for (const auto& [sequence, attempt] : flow.attempts) {
            const FrameTime deadline = Add(attempt.tx, flow.spec.deadlineNs);
            if (attempt.epoch != flow.epoch || attempt.received ||
                attempt.tx > now || deadline < now) {
                continue;
            }
            if (m_radioServiceAware && attempt.radioServed) {
                ++meta.radioServedOmitted;
                ++flow.stats.radioDemandOmissions;
                continue;
            }
            if (deadline - now <= tail) {
                ++meta.unsalvageableSkipped;
                ++flow.stats.unsalvageableSkipped;
                continue;
            }
            append(deadline, attempt.bytes, false);
        }

        const auto forecast = NextDeadlineForecast(
            flow.hasTx, flow.cadenceSamples, flow.periodNs, flow.deviationNs,
            flow.lastTx, flow.spec.deadlineNs, now);
        if (forecast) {
            append(*forecast, flow.lastBytes, true);
        }
        meta.protectedFlows += added;
        if (m_nodeGuardAware && added) {
            meta.guardUses.push_back(guardUse);
        }
    }

    // 2. Calculate the raw deadline-prefix airtime bound.
    auto result = demand.Bound(now);
    if (!m_releaseBridgeEnabled) {
        return result;
    }

    // 3. Apply the existing qualified release allowance, retaining game limits.
    // Evidence includes every voice flow in the BSS, even flows omitted above.
    std::vector<FrameBridgeEvidence> evidence;
    for (const auto& [id, flow] : m_flows) {
        if (flow.ap != ap || flow.spec.kind != FrameTrafficKind::Voice) {
            continue;
        }
        FrameBridgeEvidence item;
        item.flow = id;
        item.bss = flow.ap;
        item.epoch = flow.epoch;
        item.observedClassEpoch = flow.rtTidEpoch;
        item.sourceIsSta = flow.spec.sourceIsSta;
        item.actualTid = flow.rtTid;
        item.classObservedNs = flow.rtRateTime;
        item.deadlineBudgetNs = flow.spec.deadlineNs;
        item.totalPathFloorNs = flow.spec.pathFloorNs;
        uint32_t expected = 0;
        FrameMac receiver{};
        item.observedRouteCurrent = flow.rtRate &&
            ExpectedLink(flow, expected, receiver) &&
            flow.observedTxNode == expected && flow.observedPeer == receiver;
        for (const auto& [sequence, attempt] : flow.attempts) {
            item.pending.push_back({attempt.epoch, attempt.tx,
                Add(attempt.tx, flow.spec.deadlineNs),
                attempt.radioServed, attempt.received});
        }
        evidence.push_back(std::move(item));
    }
    const FrameTime ceiling = !demand.ceilingTasks ? result.limitNs
        : BoundTasks(std::move(*demand.ceilingTasks), now, EXCHANGE_RESERVE).limitNs;
    result.releaseBridge = m_releaseBridge.Evaluate(
        {ap, now, result.limitNs, ceiling, FRAME_BRIDGE_VHT_MAX_PPDU_NS},
        evidence);
    result.limitNs = result.releaseBridge.limitNs;
    return result;
}

std::vector<FrameFeedback> FrameDeadlineEngine::DrainFeedback(){auto feedback=std::move(m_feedback);m_feedback.clear();return feedback;}
std::map<uint64_t,FrameFlowStats> FrameDeadlineEngine::GetStats()const{std::map<uint64_t,FrameFlowStats> result;for(const auto& [id,f]:m_flows){auto stats=f.stats;stats.exposureMeanNs=f.exposureState.initialized?f.exposureState.meanExposure:0;stats.observedTid=f.rtTid;stats.observedTidNs=f.rtRateTime;stats.currentPriority=PriorityClass(f,m_now);result.emplace(id,stats);}return result;}
}
