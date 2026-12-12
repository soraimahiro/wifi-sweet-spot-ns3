#ifndef SWEETSPOT_FRAME_DEADLINE_ENGINE_H
#define SWEETSPOT_FRAME_DEADLINE_ENGINE_H
#include "frame-exposure-guard.h"
#include "frame-release-bridge.h"
#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <vector>
namespace sweetspot {
using FrameTime = int64_t;
using FrameMac = std::array<uint8_t,6>;
constexpr FrameTime FRAME_NO_LIMIT = std::numeric_limits<FrameTime>::max();
enum class FrameTrafficKind { Voice, Game };
enum class FrameMode { VoiceOnly, VoiceAndGame };
enum class FrameObservedPriority {Unknown,BeBk,HigherPriority};
struct FrameAp { uint32_t node=0; FrameMac mac{}; bool controlled=true; };
struct FrameSta { uint32_t node=0; FrameMac mac{}; int64_t apNode=-1; bool bulk=false; };
struct FrameFlowSpec {
 uint64_t id=0; uint32_t staNode=0; bool sourceIsSta=false;
 FrameTrafficKind kind=FrameTrafficKind::Voice;
 FrameTime deadlineNs=4000000,pathFloorNs=1000000;
};
struct FrameExposureFeedback {
 FrameTime now=0;uint64_t flow=0,sequence=0;exposure::Context context;exposure::Measurement measurement;bool miss=false;double oldGuard=0,guard=0,ceiling=0,weight=0;bool updated=false;
};
struct FrameFeedback {
 FrameTime nowNs=0;uint64_t flow=0;int64_t apNode=-1;
 uint64_t matured=0,onTime=0,misses=0,discardedMixed=0;
 FrameTime guardNs=0;uint64_t consecutiveMisses=0;bool physicallyInfeasible=false;
};
struct FrameFlowStats {
 uint64_t created=0,matured=0,onTime=0,misses=0,discardedMixed=0;
 uint64_t duplicateTx=0,duplicateRx=0,invalidFuture=0,unsalvageableSkipped=0;
 FrameTime guardNs=0;uint64_t consecutiveMisses=0;bool physicallyInfeasible=false;
 uint64_t radioAckPending=0,radioAckAfterAppRx=0,radioAckDuplicates=0,radioDemandOmissions=0;
 uint64_t exposureSamples=0,exposureUnavailable=0;double exposureMeanNs=0;
 uint8_t observedTid=255;FrameTime observedTidNs=0;FrameObservedPriority currentPriority=FrameObservedPriority::Unknown;
};
enum class FrameGuardReason {RetainedUnknown,DownlinkBeQueueDrain,UplinkOwnSameTid,RetainedOtherNode,RetainedOtherPeer,RetainedOtherTid,RetainedHigherPriority};
const char* FrameGuardReasonName(FrameGuardReason);
struct FrameGuardUse {
 uint64_t flow=0;bool sourceIsSta=false;FrameObservedPriority priority=FrameObservedPriority::Unknown;
 uint32_t observedNode=0;FrameMac observedPeer{};uint8_t observedTid=255;
 FrameTime storedGuardNs=0,appliedGuardNs=0;FrameGuardReason reason=FrameGuardReason::RetainedUnknown;uint32_t tasks=0;
};
struct FrameBuildDecision {
 FrameTime limitNs=FRAME_NO_LIMIT;int64_t apNode=-1;
 uint32_t tasks=0,protectedFlows=0,suppressedFlows=0,physicallyIgnored=0,unsalvageableSkipped=0;
 uint32_t fallbackServiceTasks=0,limitingPrefix=0;
 FrameTime limitingAdjustedDeadlineNs=FRAME_NO_LIMIT,prefixServiceNs=0;
 uint32_t radioServedOmitted=0;
 std::vector<FrameGuardUse> guardUses;
 FrameBridgeDecision releaseBridge;
};
struct FrameTask {
 uint64_t flow=0; FrameTime adjustedDeadlineNs=0,serviceNs=0;bool forecast=false,fallbackRate=false;
};
struct FrameAuditCandidate {uint64_t id=0,rate=0;FrameTime buildNs=0,limitNs=FRAME_NO_LIMIT;};
enum class FrameAuditMatch {None,Unique,SameCap,Ambiguous};
enum class FrameEnforcement {Unknown,SingleException,PassAll,FailAll,Ambiguous};
struct FrameAuditAssessment {
 FrameAuditMatch match=FrameAuditMatch::None;FrameEnforcement enforcement=FrameEnforcement::Unknown;
 std::vector<uint64_t> ids;FrameTime minBuildNs=FRAME_NO_LIMIT,maxBuildNs=std::numeric_limits<FrameTime>::min();
 FrameTime minLimitNs=FRAME_NO_LIMIT,maxLimitNs=std::numeric_limits<FrameTime>::min();
};
FrameAuditAssessment AssessFrameTransmission(const std::vector<FrameAuditCandidate>&,
    uint64_t actualRate,FrameTime txNow,FrameTime actualDuration,uint32_t mpdus);
enum class FrameRadioAckStatus {Disabled,UnknownFlow,InvalidTime,UnknownSequence,TimestampMismatch,WrongRoute,WrongEpoch,Duplicate,NoPendingAttempt,Expired,MarkedPending,MarkedAfterAppRx};
const char* FrameRadioAckStatusName(FrameRadioAckStatus status);
struct FrameRadioAckResult {
 FrameRadioAckStatus status=FrameRadioAckStatus::Disabled;
 bool marked=false,appReceived=false;uint64_t attemptEpoch=0,currentEpoch=0;
 FrameTime deadlineNs=FRAME_NO_LIMIT;
};
class FrameDeadlineEngine {
public:
 explicit FrameDeadlineEngine(FrameMode mode,bool gameGuardEnabled=true,bool directionalPath=false,bool priorityAware=false,bool radioServiceAware=false,bool nodeGuardAware=false);
 void SetExposureGuardEnabled(bool enabled);
 void StartExposureObservations(FrameTime now);
 exposure::Context GetExposureTransmissionContext(uint32_t sender,const FrameMac& peer,uint8_t tid)const;
 void RecordExposureTransmission(exposure::Context context,FrameTime start,FrameTime duration,FrameTime now);
 std::vector<FrameExposureFeedback> DrainExposureFeedback();
 std::size_t ExposureLedgerSize()const{return m_exposureLedger.Size();}
 void SetReleaseBridgeEnabled(bool enabled);
 void RegisterFlow(const FrameFlowSpec& spec);
 void SetMembership(const std::vector<FrameAp>& aps,const std::vector<FrameSta>& stas,FrameTime now);
 void RecordTx(uint64_t flow,uint64_t seq,FrameTime tx,FrameTime now,uint64_t bytes);
 void RecordRx(uint64_t flow,uint64_t seq,FrameTime tx,FrameTime now);
 void ObserveRealtimePhy(uint64_t flow,uint32_t txNode,const FrameMac& peer,uint64_t rate,FrameTime now,uint8_t actualTid=255);
 FrameRadioAckResult RecordRadioAck(uint64_t flow,uint64_t seq,FrameTime tx,uint32_t sender,const FrameMac& peer,FrameTime now);
 bool ObserveRealtimeAttemptPhy(uint64_t flow,uint64_t seq,FrameTime tx,uint32_t txNode,
                                const FrameMac& peer,uint64_t rate,FrameTime now,uint8_t actualTid);
 void Advance(FrameTime now);
 FrameBuildDecision DecideBuild(uint32_t sender,const FrameMac& peer,uint8_t tid,uint64_t bulkRate,
                                 FrameTime now,uint32_t originalBytes,uint32_t firstBytes);
 std::vector<FrameFeedback> DrainFeedback();
 std::map<uint64_t,FrameFlowStats> GetStats()const;
 static FrameBuildDecision BoundTasks(std::vector<FrameTask> tasks,FrameTime now,FrameTime exchangeReserveNs);
private:
 struct Attempt {FrameTime tx=0;uint64_t bytes=0,epoch=0;bool received=false,onTime=false,radioServed=false;
  FrameTime rxNs=FRAME_NO_LIMIT,ackNs=FRAME_NO_LIMIT;exposure::Context exposureContext;};
 struct Seen {FrameTime tx=0;bool received=false;uint64_t epoch=0;bool radioServed=false;};
 struct Flow {
  FrameFlowSpec spec;FrameFlowStats stats;int64_t ap=-1;uint64_t epoch=0;
  FrameTime cutoff=std::numeric_limits<FrameTime>::min(),recheckOrigin=0;
  bool hasTx=false;FrameTime lastTx=0;uint64_t lastBytes=0,cadenceSamples=0;
  double periodNs=0,deviationNs=0,guardNs=0;exposure::GuardState exposureState;
  uint64_t consecutiveMisses=0;
  std::map<uint64_t,Attempt> attempts;std::map<uint64_t,Seen> seen;
  uint32_t observedTxNode=0;FrameMac observedPeer{};uint64_t rtRate=0;FrameTime rtRateTime=0;
  uint8_t rtTid=255;uint64_t rtTidEpoch=0;
 };
 exposure::Context ExposureFlowContext(const Flow& flow,FrameTime now)const;
 void PruneExposureAfterMaturity(FrameTime now);
 bool m_exposureGuardEnabled=false;exposure::Ledger m_exposureLedger;
 std::map<uint32_t,uint64_t> m_exposureEpochs;std::vector<FrameExposureFeedback> m_exposureFeedback;
 bool ZeroStoredBeGuard(const Flow& flow,FrameTime now)const;
 FrameGuardUse GuardForBuild(const Flow& flow,uint32_t sender,const FrameMac& peer,uint8_t tid,FrameTime now)const;
 FrameObservedPriority PriorityClass(const Flow& flow,FrameTime now)const;
 bool Included(const Flow& flow)const;
 bool Protected(const Flow& flow,FrameTime now)const;
 FrameTime OwnService(const Flow& flow,uint64_t bytes,FrameTime now,bool& fallback)const;
 bool ExpectedLink(const Flow& flow,uint32_t& sender,FrameMac& peer)const;
 FrameReleaseBridge m_releaseBridge;bool m_releaseBridgeEnabled=false;
 FrameTime m_now=std::numeric_limits<FrameTime>::min();
 FrameMode m_mode;bool m_gameGuardEnabled=true,m_directionalPath=false,m_priorityAware=false,m_radioServiceAware=false,m_nodeGuardAware=false;std::map<uint64_t,Flow> m_flows;std::map<uint32_t,FrameAp> m_aps;
 std::map<uint32_t,FrameSta> m_stas;std::vector<FrameFeedback> m_feedback;
};
}
#endif
