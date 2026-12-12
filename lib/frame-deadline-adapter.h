#ifndef SWEETSPOT_FRAME_DEADLINE_ADAPTER_H
#define SWEETSPOT_FRAME_DEADLINE_ADAPTER_H
#include "frame-deadline-engine.h"
#include "frame-radio-ack-decode.h"
#include "frame-final-build-audit.h"
#include <functional>
#include "association-tracker.h"
#include "ampdu-controller.h"
#include "ns3/application.h"
#include "ns3/seq-ts-size-header.h"
#include "ns3/wifi-phy.h"
#include "ns3/wifi-phy-state.h"
#include "ns3/wifi-mac.h"
#include <set>
#include <fstream>
#include <string>
#include <tuple>
namespace sweetspot {

class FrameDeadlineAdapter {
public:
 using PacketCodec=std::function<FrameRadioAckDecode(ns3::Ptr<const ns3::WifiMpdu>,bool)>;
 FrameDeadlineAdapter(AssociationTracker& tracker,FrameMode mode,FrameTime voiceBudget,
                      FrameTime pathFloor,const std::string& prefix,
                      FrameTime constantLimit=std::numeric_limits<FrameTime>::min(), uint32_t minBatchBytes=0, bool gameGuardEnabled=true, bool controlStas=true, bool directionalPath=false, bool priorityAware=false, bool radioServiceAware=false, bool nodeGuardAware=false, PacketCodec nativeCodec={});
 ~FrameDeadlineAdapter();
 void SetExposureGuardEnabled(bool enabled);
 void SetReleaseBridgeEnabled(bool enabled);
 void SetFinalBuildAuditEnabled(bool enabled);
 void Attach(ns3::Ptr<ns3::Application> source,ns3::Ptr<ns3::Application> sink,
             uint32_t srcNode,uint32_t dstNode,uint64_t flow,FrameTrafficKind kind);
 void AttachExternal(uint32_t source,uint32_t destination,uint64_t flow,FrameTrafficKind kind);
 void RecordExternalTx(uint64_t flow,uint64_t attempt,FrameTime tx,uint32_t bytes);
 void RecordExternalRx(uint64_t flow,uint64_t attempt,FrameTime tx);
 void Activate(FrameTime now);
 void MembershipChanged(FrameTime now);
 void Finish(FrameTime now);
private:
 using Hook=FrameTime(*)(void*,uint32_t,const uint8_t*,uint8_t,uint64_t,FrameTime,uint32_t,uint32_t);
 using Setter=int(*)(uint32_t,uint8_t,Hook,void*);
 using Clear=int(*)(uint32_t);
 struct Pending {uint64_t id;uint32_t source,destination;FrameTrafficKind kind;};
 struct Build {uint64_t id;uint32_t node;FrameMac peer;uint8_t tid;uint64_t rate;FrameTime now,limit;};
 using Key=std::tuple<uint32_t,FrameMac,uint8_t>;
 static FrameTime BuildThunk(void*,uint32_t,const uint8_t*,uint8_t,uint64_t,FrameTime,uint32_t,uint32_t) noexcept;
 struct PhyRow {FrameTime now;uint32_t node,device,phy;FrameMac peer;uint8_t tid;uint64_t rate;uint32_t bytes,mpdus;exposure::Context exposureContext;FrameFinalIdentity finalIdentity;Ns3AmpduFinalVectorV1 finalVector{};};
 using PhyKey=std::tuple<uint32_t,uint32_t,uint32_t>;
 static void PhyThunk(FrameDeadlineAdapter*,uint32_t,uint32_t,uint32_t,ns3::WifiConstPsduMap,ns3::WifiTxVector,double);
 static void StateThunk(FrameDeadlineAdapter*,uint32_t,uint32_t,uint32_t,ns3::Time,ns3::Time,ns3::WifiPhyState);
 void OnTx(std::string,ns3::Ptr<const ns3::Packet>,const ns3::Address&,const ns3::Address&,const ns3::SeqTsSizeHeader&);
 void OnRx(std::string,ns3::Ptr<const ns3::Packet>,const ns3::Address&,const ns3::Address&,const ns3::SeqTsSizeHeader&);
 FrameTime BuildLimit(uint32_t,const FrameMac&,uint8_t,uint64_t,FrameTime,uint32_t,uint32_t);
 void PhyTx(uint32_t,uint32_t,uint32_t,const ns3::WifiConstPsduMap&,const ns3::WifiTxVector&);
 void StateTx(uint32_t,uint32_t,uint32_t,ns3::Time,ns3::Time,ns3::WifiPhyState);
 void AuditActual(const PhyRow&,FrameTime duration);
 void RefreshMembership(FrameTime now);
 void WriteFeedback();
 void ClearRegistrations();
 void AttachRadioAckTraces();
 void DisconnectRadioAckTraces();
 static void RadioAckThunk(FrameDeadlineAdapter*,uint32_t,ns3::Ptr<const ns3::WifiMpdu>);
 void ObserveRadioAck(uint32_t,ns3::Ptr<const ns3::WifiMpdu>);
 struct RadioAckConnection {ns3::Ptr<ns3::WifiMac> mac;ns3::Callback<void,ns3::Ptr<const ns3::WifiMpdu>> callback;};
 static void FinalBuildThunk(void*,uint64_t,uint32_t,const uint8_t*,uint8_t,int64_t,const Ns3AmpduFinalVectorV1*,const Ns3AmpduFinalMemberV1*,uint32_t,const uint64_t*,uint32_t) noexcept;
 bool m_finalAuditEnabled=false;Ns3AmpduFinalBuildSetV1 m_finalSet=nullptr;Ns3AmpduFinalBuildClearV1 m_finalClear=nullptr;Ns3AmpduCurrentBuildTokenV1 m_finalToken=nullptr;
 std::map<uint64_t,Build> m_tokenBuilds;std::vector<FrameFinalBuildRecord> m_finalRecords;std::set<uint64_t> m_finalSeen;
 std::ofstream m_finalBuildLog,m_finalPhyLog;uint64_t m_finalUnmatchedMulti=0,m_finalRateChanges=0;
 PacketCodec m_nativeCodec;std::ofstream m_nativePhyLog;
 bool m_exposureGuardEnabled=false;std::ofstream m_exposureFeedbackLog,m_exposureTxLog;
 AssociationTracker& m_tracker;FrameDeadlineEngine m_engine;FrameMode m_mode;
 FrameTime m_voiceBudget,m_pathFloor,m_constantLimit;std::string m_prefix;
 uint32_t m_minBatchBytes=0;bool m_gameGuardEnabled=true,m_controlStas=true,m_directionalPath=false,m_priorityAware=false,m_radioServiceAware=false,m_nodeGuardAware=false;
 std::vector<Pending> m_pending;std::vector<uint32_t> m_registered;
 std::map<Key,std::vector<Build>> m_candidates;
 std::map<PhyKey,std::vector<PhyRow>> m_phyPending;
 Setter m_set=nullptr;Clear m_clear=nullptr;bool m_active=false,m_finished=false;
 uint64_t m_buildId=0,m_callbackFailures=0,m_actualTx=0,m_uniqueTx=0,m_sameCapTx=0,m_ambiguousTx=0,m_unmatchedTx=0,m_definiteViolations=0,m_singleExceptions=0;
 std::ofstream m_buildLog,m_txLog,m_feedbackLog,m_floorLog,m_priorityLog;
 bool m_releaseBridgeEnabled=false;std::ofstream m_releaseBridgeLog;
 std::ofstream m_radioAckLog,m_radioDemandLog,m_nodeGuardLog;
 std::set<uint64_t> m_radioPorts;std::vector<RadioAckConnection> m_radioAckConnections;
 std::map<int,uint64_t> m_radioAckStatuses;
 uint64_t m_radioAckMacEvents=0,m_radioAckMacsHooked=0,m_radioAckFailures=0,m_radioAckMacFragments=0,m_radioAckIpFragments=0;
};

inline std::unique_ptr<FrameDeadlineAdapter>
MakeFrameBalanced(AssociationTracker& tracker, double budgetSeconds, FrameTime pathNs,
                  const std::string& prefix, bool controlStas,
                  FrameDeadlineAdapter::PacketCodec codec = {})
{
    auto adapter = std::make_unique<FrameDeadlineAdapter>(
        tracker, FrameMode::VoiceAndGame, ns3::Seconds(budgetSeconds).GetNanoSeconds(),
        pathNs, prefix, std::numeric_limits<FrameTime>::min(), 1600,
        /*gameGuardEnabled=*/false, controlStas, /*directionalPath=*/true,
        /*priorityAware=*/true, /*radioServiceAware=*/true, /*nodeGuardAware=*/true,
        std::move(codec));
    adapter->SetReleaseBridgeEnabled(true);
    return adapter;
}
}
#endif
