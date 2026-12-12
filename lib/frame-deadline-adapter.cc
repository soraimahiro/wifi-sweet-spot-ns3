#include "frame-deadline-adapter.h"
#include "frame-batch-floor.h"
#include "frame-radio-ack-decode.h"
#include "ns3/callback.h"
#include "ns3/ipv4-header.h"
#include "ns3/llc-snap-header.h"
#include "ns3/packet-sink.h"
#include "ns3/simulator.h"
#include "ns3/udp-header.h"
#include "ns3/wifi-mpdu.h"
#include "ns3/wifi-net-device.h"
#include "ns3/wifi-psdu.h"
#include "ns3/wifi-phy-state-helper.h"
#include <algorithm>
#include <dlfcn.h>
#include <iomanip>
#include <sstream>
#include <stdexcept>
using namespace ns3;
namespace sweetspot {
namespace {
FrameMac Bytes(Mac48Address mac){FrameMac bytes{};mac.CopyTo(bytes.data());return bytes;}
std::string MacText(const FrameMac& mac){std::ostringstream out;out<<std::hex<<std::setfill('0');for(unsigned i=0;i<6;++i){if(i)out<<':';out<<std::setw(2)<<unsigned(mac[i]);}return out.str();}
uint64_t UdpFlow(Ptr<WifiMpdu> mpdu){
 const auto& header=mpdu->GetHeader();if(header.IsQosAmsdu())return 0;
 auto packet=mpdu->GetPacket()->Copy();if(packet->GetSize()<8+20+8)return 0;
 uint8_t prefix[8]{};packet->CopyData(prefix,8);
 if(prefix[0]!=0xaa||prefix[1]!=0xaa||prefix[2]!=0x03||prefix[6]!=0x08||prefix[7]!=0x00)return 0;
 LlcSnapHeader llc;packet->RemoveHeader(llc);uint8_t first=0;packet->CopyData(&first,1);
 if((first>>4)!=4||unsigned(first&15)*4<20||packet->GetSize()<unsigned(first&15)*4+8)return 0;
 Ipv4Header ip;packet->RemoveHeader(ip);if(ip.GetProtocol()!=17||ip.GetFragmentOffset()!=0||packet->GetSize()<8)return 0;
 UdpHeader udp;packet->RemoveHeader(udp);return udp.GetDestinationPort();
}
}
FrameDeadlineAdapter::FrameDeadlineAdapter(AssociationTracker& tracker,FrameMode mode,FrameTime voiceBudget,FrameTime pathFloor,const std::string& prefix,FrameTime constantLimit,uint32_t minBatchBytes,bool gameGuardEnabled,bool controlStas,bool directionalPath,bool priorityAware,bool radioServiceAware,bool nodeGuardAware,PacketCodec nativeCodec)
 :m_nativeCodec(std::move(nativeCodec)),m_tracker(tracker),m_engine(mode,gameGuardEnabled,directionalPath,priorityAware,radioServiceAware,nodeGuardAware),m_mode(mode),m_voiceBudget(voiceBudget),m_pathFloor(pathFloor),m_constantLimit(constantLimit),m_prefix(prefix),m_minBatchBytes(minBatchBytes),m_gameGuardEnabled(gameGuardEnabled),m_controlStas(controlStas),m_directionalPath(directionalPath),m_priorityAware(priorityAware),m_radioServiceAware(radioServiceAware),m_nodeGuardAware(nodeGuardAware){
 if(m_nativeCodec){m_nativePhyLog.open(prefix+"_frame-native-phy.csv");if(!m_nativePhyLog)throw std::runtime_error("cannot open native Frame PHY identity proof");
  m_nativePhyLog<<"phy_ns,node,peer,tid,flow_id,attempt_id,physical_tx_ns,current_route_epoch_accepted\n";}
 m_buildLog.open(prefix+"_frame-builds.csv");m_txLog.open(prefix+"_frame-tx.csv");m_feedbackLog.open(prefix+"_frame-feedback.csv");
 if(!m_buildLog||!m_txLog||!m_feedbackLog)throw std::runtime_error("cannot open frame diagnostics");
 if(m_minBatchBytes){m_floorLog.open(prefix+"_frame-floor.csv");if(!m_floorLog)throw std::runtime_error("cannot open frame floor diagnostics");
  m_floorLog<<"build_id,build_ns,node,peer,tid,selected_rate_bps,allowance_bytes,raw_engine_ns,floor_ns,returned_ns,constant_override,rate_available\n";}
 if(m_priorityAware){m_priorityLog.open(prefix+"_frame-priority.csv");if(!m_priorityLog)throw std::runtime_error("cannot open frame priority diagnostics");
  m_priorityLog<<"phy_ns,flow_id,observed_node,observed_peer,actual_mpdu_tid,last_accepted_tid,last_accepted_phy_ns,current_priority_class,guard_after_ns\n";}
 if(m_nodeGuardAware){m_nodeGuardLog.open(prefix+"_frame-nodeguard.csv");if(!m_nodeGuardLog)throw std::runtime_error("cannot open node guard diagnostics");
  m_nodeGuardLog<<"build_id,build_ns,build_node,build_peer,build_tid,flow_id,source_is_sta,current_priority_class,accepted_rt_node,accepted_rt_peer,accepted_rt_tid,stored_guard_ns,applied_guard_ns,reason,tasks\n";}
 if(m_radioServiceAware){
  m_radioAckLog.open(prefix+"_frame-radioack.csv");m_radioDemandLog.open(prefix+"_frame-radio-demand.csv");
  if(!m_radioAckLog||!m_radioDemandLog)throw std::runtime_error("cannot open radio ACK diagnostics");
  m_radioAckLog<<"ack_ns,node,peer,mpdu_tid,flow_id,seq,app_tx_ns,status,status_name,marked_radio_served,app_rx_already_seen,attempt_epoch,current_epoch,deadline_ns,application_success_credited\n";
  m_radioDemandLog<<"build_id,build_ns,node,peer,tid,radio_served_pending_omitted,tasks_retained,engine_limit_ns,returned_limit_ns\n";
 }
 m_buildLog<<"build_id,build_ns,node,peer,tid,selected_bulk_rate_bps,original_byte_cap,first_candidate_mpdu_bytes,returned_ppdu_limit_ns,engine_limit_ns,ap_node,tasks,protected_flows,suppressed_flows,physical_ignored,unsalvageable_skipped,rt_fallback_tasks,limiting_prefix,adjusted_deadline_ns,prefix_rt_service_ns\n";
 m_txLog<<"tx_ns,node,device,phy,peer,tid,selected_rate_bps,actual_ppdu_ns,psdu_bytes,mpdus,single_mpdu_exception,candidate_count,matching_rate_candidates,match_kind,build_min_ns,build_max_ns,limit_min_ns,limit_max_ns,enforcement,build_ids\n";
 m_feedbackLog<<"now_ns,flow_id,ap_node,matured,on_time,misses,discarded_mixed,guard_ns,consecutive_misses,physical_infeasible\n";
}
void FrameDeadlineAdapter::SetExposureGuardEnabled(bool enabled){
 if(m_active||m_finished)throw std::invalid_argument("configure exposure guard before activation");
 if(!enabled){if(m_exposureGuardEnabled)throw std::invalid_argument("cannot disable configured exposure logs");return;}
 if(m_exposureGuardEnabled)return;m_engine.SetExposureGuardEnabled(true);m_exposureGuardEnabled=true;
 m_exposureFeedbackLog.open(m_prefix+"_frame-exposure-feedback.csv");m_exposureTxLog.open(m_prefix+"_frame-exposure-tx.csv");
 if(!m_exposureFeedbackLog||!m_exposureTxLog)throw std::runtime_error("cannot open exposure diagnostics");
 m_exposureFeedbackLog<<"now_ns,flow_id,sequence,bss,epoch,rt_sender,rt_peer,rt_tid,pending_begin_ns,pending_stop_ns,eligible_span_ns,exposure_ns,status,miss,old_guard_ns,guard_ns,ceiling_ns,weight,updated\n";
 m_exposureTxLog<<"start_ns,observation_ns,node,peer,tid,bss,epoch,context_known,selected_duration_ns,exposure_uses_elapsed_only\n";
}
void FrameDeadlineAdapter::SetReleaseBridgeEnabled(bool enabled){
 if(m_active)throw std::logic_error("set release bridge before Activate");
 m_engine.SetReleaseBridgeEnabled(enabled);m_releaseBridgeEnabled=enabled;
 if(enabled&&!m_releaseBridgeLog.is_open()){m_releaseBridgeLog.open(m_prefix+"_frame-releasebridge.csv");if(!m_releaseBridgeLog)throw std::runtime_error("cannot open release-bridge diagnostics");m_releaseBridgeLog<<"build_ns,node,peer,tid,guarded_or_raised_engine_ns,requested_span_ns,estimated_radio_release_ns,forecast_uncertainty_ns,flow_id,eligible_voice_flows,pending_radio_unserved,allowance_raised,reason,original_guarded_ns,voice_unguarded_game_retained_ceiling_ns,physical_vht_ceiling_ns\n";}
}
void FrameDeadlineAdapter::SetFinalBuildAuditEnabled(bool enabled){
 if(m_active)throw std::logic_error("set final-build audit before Activate");m_finalAuditEnabled=enabled;
 if(enabled){m_finalBuildLog.open(m_prefix+"_frame-final-builds.csv");m_finalPhyLog.open(m_prefix+"_frame-final-phy.csv");
 if(!m_finalBuildLog||!m_finalPhyLog)throw std::runtime_error("cannot open final-build audit");
 m_finalBuildLog<<"token,build_id,node,peer,tid,build_ns,final_rate,member_count,membership,subframe_uids\n";
 m_finalPhyLog<<"tx_ns,node,peer,tid,rate,member_count,membership,subframe_uids,matched_tokens,vector_changed_count\n";}
}
namespace {
std::string FinalMembers(const FrameFinalIdentity& identity){std::ostringstream out;for(const auto& m:identity.members){if(out.tellp()>0)out<<'|';out<<m.packetUid<<':'<<m.originalObject<<':'<<m.payloadBytes<<':'<<m.sequenceControl<<':'<<unsigned(m.amsdu)<<':'<<m.subframeBegin<<':'<<m.subframeCount<<':'<<unsigned(m.retry);}return out.str();}
std::string FinalSubframes(const FrameFinalIdentity& identity){std::ostringstream out;for(auto uid:identity.subframes){if(out.tellp()>0)out<<'|';out<<uid;}return out.str();}
}
void FrameDeadlineAdapter::FinalBuildThunk(void* user,uint64_t token,uint32_t node,const uint8_t* peer,uint8_t tid,int64_t now,const Ns3AmpduFinalVectorV1* vector,const Ns3AmpduFinalMemberV1* members,uint32_t count,const uint64_t* subframes,uint32_t subcount)noexcept{
 auto* self=static_cast<FrameDeadlineAdapter*>(user);
 try{const auto found=self->m_tokenBuilds.find(token);if(!token||!count||!vector||!members||found==self->m_tokenBuilds.end()||!self->m_finalSeen.insert(token).second)throw std::runtime_error("invalid final build token");
  FrameFinalBuildRecord record;record.token=token;record.projectBuild=found->second.id;record.node=node;std::copy_n(peer,6,record.peer.begin());record.tid=tid;record.buildNs=now;record.limitNs=found->second.limit;record.vector=*vector;record.identity.members.assign(members,members+count);if(subcount)record.identity.subframes.assign(subframes,subframes+subcount);
  if(record.node!=found->second.node||record.peer!=found->second.peer||record.tid!=found->second.tid||record.buildNs!=found->second.now)throw std::runtime_error("final build route/token mismatch");
  for(const auto& m:record.identity.members)if(uint64_t(m.subframeBegin)+m.subframeCount>subcount)throw std::runtime_error("invalid final A-MSDU bounds");
  self->m_finalBuildLog<<token<<','<<record.projectBuild<<','<<node<<','<<MacText(record.peer)<<','<<unsigned(tid)<<','<<now<<','<<vector->rate<<','<<count<<','<<FinalMembers(record.identity)<<','<<FinalSubframes(record.identity)<<'\n';
  self->m_finalRecords.push_back(std::move(record));
 }catch(...){++self->m_callbackFailures;} // Passive: no Refresh/Advance or policy/feedback calls.
}
FrameDeadlineAdapter::~FrameDeadlineAdapter(){DisconnectRadioAckTraces();if(m_clear)for(auto node:m_registered)m_clear(node);}
void FrameDeadlineAdapter::Attach(Ptr<Application> source,Ptr<Application> sink,uint32_t src,uint32_t dst,uint64_t id,FrameTrafficKind kind){
 if(m_radioServiceAware)m_radioPorts.insert(id);
 m_pending.push_back({id,src,dst,kind});const std::string context=std::to_string(id);
 if(!source->TraceConnect("TxWithSeqTsSize",context,MakeCallback(&FrameDeadlineAdapter::OnTx,this))||
    !sink->TraceConnect("RxWithSeqTsSize",context,MakeCallback(&FrameDeadlineAdapter::OnRx,this)))
  throw std::runtime_error("frame source/sink trace unavailable");
}
void FrameDeadlineAdapter::AttachExternal(uint32_t src,uint32_t dst,uint64_t id,FrameTrafficKind kind){
 if(!m_nativeCodec||m_active)throw std::runtime_error("native codec required before external flow activation");
 m_pending.push_back({id,src,dst,kind});
}
void FrameDeadlineAdapter::RecordExternalTx(uint64_t id,uint64_t ordinal,FrameTime tx,uint32_t bytes){
 if(!m_nativeCodec||!m_active||m_finished)throw std::runtime_error("inactive native Frame source callback");
 const auto now=Simulator::Now().GetNanoSeconds();RefreshMembership(now);m_engine.RecordTx(id,ordinal,tx,now,bytes);WriteFeedback();
}
void FrameDeadlineAdapter::RecordExternalRx(uint64_t id,uint64_t ordinal,FrameTime tx){
 if(!m_nativeCodec||!m_active||m_finished)throw std::runtime_error("inactive native Frame receive callback");
 const auto now=Simulator::Now().GetNanoSeconds();RefreshMembership(now);m_engine.RecordRx(id,ordinal,tx,now);WriteFeedback();
}
void FrameDeadlineAdapter::RefreshMembership(FrameTime now){
 std::vector<FrameAp> aps;std::vector<FrameSta> stas;
 for(uint32_t a=0;a<m_tracker.GetNAps();++a){const auto& ap=m_tracker.GetAp(a);aps.push_back({ap.node->GetId(),Bytes(ap.mac),ap.controlled});}
 for(uint32_t s=0;s<m_tracker.GetNStas();++s){const auto& sta=m_tracker.GetSta(s);
  const int64_t ap=sta.apIndex<0?int64_t(-1):int64_t(m_tracker.GetAp(uint32_t(sta.apIndex)).node->GetId());
  stas.push_back({sta.node->GetId(),Bytes(Mac48Address::ConvertFrom(sta.wifiDevice->GetAddress())),ap,sta.hasBulk});}
 m_engine.SetMembership(aps,stas,now);
}
void FrameDeadlineAdapter::Activate(FrameTime now){
 if(m_active)throw std::runtime_error("frame adapter activated twice");
 if(m_exposureGuardEnabled)m_engine.StartExposureObservations(now);
 // Only activated new modes resolve these optional exports. Baselines never call dlsym.
 using Version=uint32_t(*)();auto version=reinterpret_cast<Version>(dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_limit_abi_version"));
 m_set=reinterpret_cast<Setter>(dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_airtime_set_v1"));
 m_clear=reinterpret_cast<Clear>(dlsym(RTLD_DEFAULT,"ns3_ampdu_peer_limit_clear_v1"));
 if(!version||version()!=1||!m_set||!m_clear)throw std::runtime_error("frame modes require optional ABI-1 airtime runtime; baseline modes remain supported without it");
 if(m_finalAuditEnabled){
  auto v=reinterpret_cast<Version>(dlsym(RTLD_DEFAULT,"ns3_ampdu_final_build_abi_version"));
  m_finalSet=reinterpret_cast<Ns3AmpduFinalBuildSetV1>(dlsym(RTLD_DEFAULT,"ns3_ampdu_final_build_set_v1"));m_finalClear=reinterpret_cast<Ns3AmpduFinalBuildClearV1>(dlsym(RTLD_DEFAULT,"ns3_ampdu_final_build_clear_v1"));m_finalToken=reinterpret_cast<Ns3AmpduCurrentBuildTokenV1>(dlsym(RTLD_DEFAULT,"ns3_ampdu_current_build_token_v1"));
  if(!v||v()!=1||!m_finalSet||!m_finalClear||!m_finalToken)throw std::runtime_error("optional final-build audit ABI unavailable");
 }
 for(const auto& pending:m_pending){uint32_t staNode=0;unsigned endpoints=0;bool sourceIsSta=false;
  for(uint32_t s=0;s<m_tracker.GetNStas();++s){const uint32_t node=m_tracker.GetSta(s).node->GetId();
   if(node==pending.source||node==pending.destination){staNode=node;sourceIsSta=node==pending.source;++endpoints;}}
  if(endpoints!=1)throw std::runtime_error("frame flow must have exactly one registered STA endpoint");
  const FrameTime deadline=pending.kind==FrameTrafficKind::Voice?m_voiceBudget:30000000;
  m_engine.RegisterFlow({pending.id,staNode,sourceIsSta,pending.kind,deadline,m_pathFloor});
 }
 RefreshMembership(now);
 std::map<uint32_t,std::pair<Ptr<Node>,bool>> nodes;
 for(uint32_t a=0;a<m_tracker.GetNAps();++a){const auto& ap=m_tracker.GetAp(a);if(ap.controlled)nodes[ap.node->GetId()]={ap.node,true};}
 for(uint32_t s=0;s<m_tracker.GetNStas();++s){const auto& sta=m_tracker.GetSta(s);nodes[sta.node->GetId()]={sta.node,sta.hasBulk&&m_controlStas};}
 for(const auto& [node,entry]:nodes){
  if(entry.second){if(m_set(node,0x0f,&FrameDeadlineAdapter::BuildThunk,this)!=0)throw std::runtime_error("frame runtime registration failed");m_registered.push_back(node);if(m_finalAuditEnabled&&m_finalSet(node,&FrameDeadlineAdapter::FinalBuildThunk,this)!=0)throw std::runtime_error("final-build observer registration failed");}
  for(uint32_t d=0;d<entry.first->GetNDevices();++d){auto device=DynamicCast<WifiNetDevice>(entry.first->GetDevice(d));
   if(!device)continue;
   for(uint32_t p=0;p<device->GetNPhys();++p){auto phy=device->GetPhy(p);
    if(!phy->TraceConnectWithoutContext("PhyTxPsduBegin",MakeBoundCallback(&FrameDeadlineAdapter::PhyThunk,this,node,d,p))||
       !phy->GetState()->TraceConnectWithoutContext("State",MakeBoundCallback(&FrameDeadlineAdapter::StateThunk,this,node,d,p)))
      throw std::runtime_error("frame PHY/state audit trace unavailable");}}
 }
 if(m_radioServiceAware)AttachRadioAckTraces();
 m_active=true;WriteFeedback();
}
void FrameDeadlineAdapter::AttachRadioAckTraces(){
 std::map<uint32_t,Ptr<Node>> nodes;
 for(uint32_t a=0;a<m_tracker.GetNAps();++a){const auto& ap=m_tracker.GetAp(a);nodes[ap.node->GetId()]=ap.node;}
 for(uint32_t s=0;s<m_tracker.GetNStas();++s){const auto& sta=m_tracker.GetSta(s);nodes[sta.node->GetId()]=sta.node;}
 std::set<WifiMac*> seen;
 for(const auto& [node,object]:nodes)for(uint32_t d=0;d<object->GetNDevices();++d){
  auto device=DynamicCast<WifiNetDevice>(object->GetDevice(d));if(!device)continue;
  auto mac=device->GetMac();if(!mac||!seen.insert(PeekPointer(mac)).second)continue;
  auto callback=MakeBoundCallback(&FrameDeadlineAdapter::RadioAckThunk,this,node);
  if(!mac->TraceConnectWithoutContext("AckedMpdu",callback))throw std::runtime_error("radio-service AckedMpdu trace unavailable");
  m_radioAckConnections.push_back({mac,callback});++m_radioAckMacsHooked;
 }
}
void FrameDeadlineAdapter::DisconnectRadioAckTraces(){
 for(const auto& connection:m_radioAckConnections)
  if(!connection.mac->TraceDisconnectWithoutContext("AckedMpdu",connection.callback))++m_radioAckFailures;
 m_radioAckConnections.clear();
}
void FrameDeadlineAdapter::RadioAckThunk(FrameDeadlineAdapter* self,uint32_t node,Ptr<const WifiMpdu> mpdu){
 try{self->ObserveRadioAck(node,mpdu);}catch(...){++self->m_radioAckFailures;}
}
void FrameDeadlineAdapter::ObserveRadioAck(uint32_t node,Ptr<const WifiMpdu> mpdu){
 if(!m_radioServiceAware||!m_active||m_finished)return;
 ++m_radioAckMacEvents;const auto decoded=m_nativeCodec?m_nativeCodec(mpdu,true):DecodeFrameRadioAck(mpdu,m_radioPorts);
 m_radioAckMacFragments+=decoded.macFragment;m_radioAckIpFragments+=decoded.ipFragmentsSkipped;
 const auto& header=mpdu->GetHeader();const auto peer=Bytes(header.GetAddr1());
 const unsigned tid=header.IsQosData()?unsigned(header.GetQosTid()):255;
 const auto now=Simulator::Now().GetNanoSeconds();
 // Association callbacks already update engine membership. In particular do
 // not Refresh/Advance here: radio ACKs must not reschedule maturity/guard credit.
 for(const auto& packet:decoded.packets){
  const auto result=m_engine.RecordRadioAck(packet.flow,packet.seq,packet.txNs,node,peer,now);
  ++m_radioAckStatuses[int(result.status)];
  m_radioAckLog<<now<<','<<node<<','<<MacText(peer)<<','<<tid<<','<<packet.flow<<','<<packet.seq<<','<<packet.txNs<<','
    <<int(result.status)<<','<<FrameRadioAckStatusName(result.status)<<','<<result.marked<<','<<result.appReceived<<','
    <<result.attemptEpoch<<','<<result.currentEpoch<<','<<result.deadlineNs<<",0\n";
 }
}

void FrameDeadlineAdapter::MembershipChanged(FrameTime now){if(m_active){RefreshMembership(now);WriteFeedback();}}
void FrameDeadlineAdapter::OnTx(std::string id,Ptr<const Packet>,const Address&,const Address&,const SeqTsSizeHeader& header){
 const FrameTime now=Simulator::Now().GetNanoSeconds();RefreshMembership(now);m_engine.RecordTx(std::stoull(id),header.GetSeq(),header.GetTs().GetNanoSeconds(),now,header.GetSize());WriteFeedback();
}
void FrameDeadlineAdapter::OnRx(std::string id,Ptr<const Packet>,const Address&,const Address&,const SeqTsSizeHeader& header){
 const FrameTime now=Simulator::Now().GetNanoSeconds();RefreshMembership(now);m_engine.RecordRx(std::stoull(id),header.GetSeq(),header.GetTs().GetNanoSeconds(),now);WriteFeedback();
}
FrameTime FrameDeadlineAdapter::BuildThunk(void* context,uint32_t node,const uint8_t* peer,uint8_t tid,uint64_t rate,FrameTime now,uint32_t original,uint32_t first)noexcept{
 auto* self=static_cast<FrameDeadlineAdapter*>(context);
 try{FrameMac receiver{};std::copy_n(peer,6,receiver.begin());return self->BuildLimit(node,receiver,tid,rate,now,original,first);}
 catch(...){++self->m_callbackFailures;return 0;} // fail closed, invalidate trial after Run; never throw across C ABI
}
FrameTime FrameDeadlineAdapter::BuildLimit(uint32_t node,const FrameMac& peer,uint8_t tid,uint64_t rate,FrameTime now,uint32_t original,uint32_t first){
 RefreshMembership(now);const auto decision=m_engine.DecideBuild(node,peer,tid,rate,now,original,first);
 if(m_releaseBridgeEnabled){const auto& b=decision.releaseBridge;m_releaseBridgeLog<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<decision.limitNs<<','<<b.requestedSpanNs<<','<<b.estimatedRadioReleaseNs<<','<<b.uncertaintyNs<<','<<b.selectedFlow<<','<<b.eligibleVoiceFlows<<','<<b.pendingRadioUnserved<<','<<b.allowanceRaised<<','<<FrameBridgeReasonName(b.reason)<<','<<b.guardedLimitNs<<','<<b.deadlineServiceCeilingNs<<','<<b.hardPpduCeilingNs<<'\n';}

 const auto batch=ApplyFrameBatchFloor(decision.limitNs,rate,m_minBatchBytes,m_constantLimit);
 const FrameTime limit=batch.returnedNs;
 const uint64_t id=++m_buildId;m_candidates[{node,peer,tid}].push_back({id,node,peer,tid,rate,now,limit});
 if(m_finalAuditEnabled){const auto token=m_finalToken();if(!token||!m_tokenBuilds.emplace(token,Build{id,node,peer,tid,rate,now,limit}).second)throw std::runtime_error("missing/reused synchronous final-build token");}
 m_buildLog<<id<<','<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<rate<<','<<original<<','<<first<<','<<limit<<','<<decision.limitNs<<','<<decision.apNode<<','<<decision.tasks<<','<<decision.protectedFlows<<','<<decision.suppressedFlows<<','<<decision.physicallyIgnored<<','<<decision.unsalvageableSkipped<<','<<decision.fallbackServiceTasks<<','<<decision.limitingPrefix<<','<<decision.limitingAdjustedDeadlineNs<<','<<decision.prefixServiceNs<<'\n';
 if(m_floorLog.is_open())m_floorLog<<id<<','<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<rate<<','<<m_minBatchBytes<<','<<decision.limitNs<<','<<batch.floorNs<<','<<limit<<','<<(m_constantLimit!=std::numeric_limits<FrameTime>::min())<<','<<batch.rateAvailable<<'\n';
 if(m_radioServiceAware)m_radioDemandLog<<id<<','<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<decision.radioServedOmitted<<','<<decision.tasks<<','<<decision.limitNs<<','<<limit<<'\n';
 if(m_nodeGuardLog.is_open())for(const auto& g:decision.guardUses)m_nodeGuardLog<<id<<','<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<g.flow<<','<<g.sourceIsSta<<','<<int(g.priority)<<','<<g.observedNode<<','<<MacText(g.observedPeer)<<','<<unsigned(g.observedTid)<<','<<g.storedGuardNs<<','<<g.appliedGuardNs<<','<<FrameGuardReasonName(g.reason)<<','<<g.tasks<<'\n';
 WriteFeedback();return limit;
}
void FrameDeadlineAdapter::PhyThunk(FrameDeadlineAdapter* self,uint32_t node,uint32_t device,uint32_t phy,WifiConstPsduMap psdus,WifiTxVector vector,double){self->PhyTx(node,device,phy,psdus,vector);}
void FrameDeadlineAdapter::StateThunk(FrameDeadlineAdapter* self,uint32_t node,uint32_t device,uint32_t phy,Time start,Time duration,WifiPhyState state){self->StateTx(node,device,phy,start,duration,state);}
void FrameDeadlineAdapter::PhyTx(uint32_t node,uint32_t device,uint32_t phy,const WifiConstPsduMap& psdus,const WifiTxVector& vector){
 const FrameTime now=Simulator::Now().GetNanoSeconds();RefreshMembership(now);
 const uint64_t rate=vector.GetMode().GetDataRate(vector);const PhyKey key{node,device,phy};
 if(m_phyPending.count(key))throw std::runtime_error("prior frame PHY begin lacks TX state");
 auto& pending=m_phyPending[key];
 for(const auto& [sta,psdu]:psdus){const auto& header=psdu->GetHeader(0);if(!header.IsQosData()||!header.HasData())continue;
  if(vector.IsMu())throw std::runtime_error("frame audit supports SU only");
  const FrameMac peer=Bytes(header.GetAddr1());const uint8_t tid=header.GetQosTid();
  for(const auto& mpdu:*psdu){const auto& actualHeader=mpdu->GetHeader();if(!actualHeader.IsQosData())continue;
   if(m_nativeCodec){
    const auto decoded=m_nativeCodec(mpdu,false);const uint8_t actualTid=actualHeader.GetQosTid();
    for(const auto& packet:decoded.packets){const bool accepted=m_engine.ObserveRealtimeAttemptPhy(packet.flow,packet.seq,packet.txNs,node,peer,rate,now,actualTid);
     m_nativePhyLog<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(actualTid)<<','<<packet.flow<<','<<packet.seq<<','<<packet.txNs<<','<<accepted<<'\n';
     if(m_priorityLog.is_open()){const auto stats=m_engine.GetStats();const auto f=stats.find(packet.flow);if(f!=stats.end())m_priorityLog<<now<<','<<packet.flow<<','<<node<<','<<MacText(peer)<<','<<unsigned(actualTid)<<','<<unsigned(f->second.observedTid)<<','<<f->second.observedTidNs<<','<<int(f->second.currentPriority)<<','<<f->second.guardNs<<'\n';}
    }
   }else{
   if(m_releaseBridgeEnabled){
    const auto decoded=DecodeFrameRadioAck(mpdu,m_radioPorts);const uint8_t actualTid=actualHeader.GetQosTid();
    for(const auto& packet:decoded.packets)m_engine.ObserveRealtimeAttemptPhy(packet.flow,packet.seq,packet.txNs,node,peer,rate,now,actualTid);
    continue; // Only exact current-attempt PHY evidence can seed bridge class.
   }
   const uint64_t id=UdpFlow(mpdu);if(!id)continue;
   const uint8_t actualTid=actualHeader.GetQosTid();m_engine.ObserveRealtimePhy(id,node,peer,rate,now,actualTid);
   if(m_priorityLog.is_open()){const auto stats=m_engine.GetStats();const auto f=stats.find(id);if(f!=stats.end())m_priorityLog<<now<<','<<id<<','<<node<<','<<MacText(peer)<<','<<unsigned(actualTid)<<','<<unsigned(f->second.observedTid)<<','<<f->second.observedTidNs<<','<<int(f->second.currentPriority)<<','<<f->second.guardNs<<'\n';}
   }
  }
  PhyRow auditRow{now,node,device,phy,peer,tid,rate,psdu->GetSize(),uint32_t(psdu->GetNMpdus()),m_exposureGuardEnabled?m_engine.GetExposureTransmissionContext(node,peer,tid):exposure::Context{}};
  if(m_finalAuditEnabled){std::vector<Ptr<WifiMpdu>> members;for(const auto& mpdu:*psdu)members.push_back(mpdu);auditRow.finalIdentity=CaptureFrameFinalIdentity(members);auditRow.finalVector=CaptureFrameFinalVector(vector);}
  pending.push_back(std::move(auditRow));
 }
 WriteFeedback();
}
void FrameDeadlineAdapter::StateTx(uint32_t node,uint32_t device,uint32_t phy,Time start,Time duration,WifiPhyState state){
 if(state!=WifiPhyState::TX)return;auto pending=m_phyPending.find({node,device,phy});
 if(pending==m_phyPending.end())throw std::runtime_error("TX state lacks frame PHY begin");
 for(const auto& row:pending->second){if(row.now!=start.GetNanoSeconds())throw std::runtime_error("frame PHY/state starts differ");AuditActual(row,duration.GetNanoSeconds());
  if(m_exposureGuardEnabled&&row.tid<=3&&std::find(m_registered.begin(),m_registered.end(),row.node)!=m_registered.end()){
   const auto now=Simulator::Now().GetNanoSeconds();m_engine.RecordExposureTransmission(row.exposureContext,row.now,duration.GetNanoSeconds(),now);
   m_exposureTxLog<<row.now<<','<<now<<','<<row.node<<','<<MacText(row.peer)<<','<<unsigned(row.tid)<<','<<row.exposureContext.bss<<','<<row.exposureContext.epoch<<','<<row.exposureContext.known<<','<<duration.GetNanoSeconds()<<",1\n";
  }
 }
 m_phyPending.erase(pending);
}
void FrameDeadlineAdapter::AuditActual(const PhyRow& row,FrameTime duration){
 const auto node=row.node;const auto peer=row.peer;const auto tid=row.tid;const auto rate=row.rate;const auto now=row.now;
  ++m_actualTx;const bool single=row.mpdus<=1;
  const Key key{node,peer,tid};auto queued=m_candidates.find(key);std::vector<FrameAuditCandidate> candidates;
  if(m_finalAuditEnabled){
   const auto matched=MatchFrameFinalBuilds(m_finalRecords,node,peer,tid,now,row.finalVector,row.finalIdentity);std::ostringstream tokens;uint64_t changed=0;
   for(auto index:matched){const auto& b=m_finalRecords[index];candidates.push_back({b.projectBuild,rate,b.buildNs,b.limitNs});if(tokens.tellp()>0)tokens<<'|';tokens<<b.token;changed+=!FrameFinalVectorEqual(b.vector,row.finalVector);}
   m_finalRateChanges+=changed;
   if(matched.empty()&&row.mpdus>1&&std::find(m_registered.begin(),m_registered.end(),node)!=m_registered.end()&&tid<=3)++m_finalUnmatchedMulti;
   m_finalPhyLog<<now<<','<<node<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<rate<<','<<row.mpdus<<','<<FinalMembers(row.finalIdentity)<<','<<FinalSubframes(row.finalIdentity)<<','<<tokens.str()<<','<<changed<<'\n';
  }else if(queued!=m_candidates.end()){for(const auto& b:queued->second)candidates.push_back({b.id,b.rate,b.now,b.limit});m_candidates.erase(queued);}
  const auto a=AssessFrameTransmission(candidates,rate,now,duration,row.mpdus);
  std::ostringstream ids;for(auto id:a.ids){if(ids.tellp()>0)ids<<'|';ids<<id;}
  std::string match="not_eligible_tid",enforcement="not_applicable";
  const bool outsideScope=std::find(m_registered.begin(),m_registered.end(),node)==m_registered.end();
  if(tid<=3&&outsideScope){match="uncontrolled_sender";enforcement="not_applicable";}
  else if(tid<=3){
   switch(a.match){case FrameAuditMatch::None:match="unmatched";++m_unmatchedTx;break;
    case FrameAuditMatch::Unique:match="unique";++m_uniqueTx;break;
    case FrameAuditMatch::SameCap:match="multiple_same_cap";++m_sameCapTx;break;
    case FrameAuditMatch::Ambiguous:match="ambiguous_caps";++m_ambiguousTx;break;}
   switch(a.enforcement){case FrameEnforcement::Unknown:enforcement="unknown";break;
    case FrameEnforcement::SingleException:enforcement="first_single_exception";++m_singleExceptions;break;
    case FrameEnforcement::PassAll:enforcement="passes_all_candidates";break;
    case FrameEnforcement::FailAll:enforcement="violates_all_candidates";++m_definiteViolations;break;
    case FrameEnforcement::Ambiguous:enforcement="ambiguous_enforcement";break;}
  }
  m_txLog<<now<<','<<node<<','<<row.device<<','<<row.phy<<','<<MacText(peer)<<','<<unsigned(tid)<<','<<rate<<','<<duration<<','<<row.bytes<<','<<row.mpdus<<','<<single<<','<<candidates.size()<<','<<a.ids.size()<<','<<match<<','<<a.minBuildNs<<','<<a.maxBuildNs<<','<<a.minLimitNs<<','<<a.maxLimitNs<<','<<enforcement<<','<<ids.str()<<'\n';
}
void FrameDeadlineAdapter::WriteFeedback(){for(const auto& f:m_engine.DrainFeedback())m_feedbackLog<<f.nowNs<<','<<f.flow<<','<<f.apNode<<','<<f.matured<<','<<f.onTime<<','<<f.misses<<','<<f.discardedMixed<<','<<f.guardNs<<','<<f.consecutiveMisses<<','<<f.physicallyInfeasible<<'\n';
 if(m_exposureGuardEnabled)for(const auto& f:m_engine.DrainExposureFeedback())m_exposureFeedbackLog<<f.now<<','<<f.flow<<','<<f.sequence<<','<<f.context.bss<<','<<f.context.epoch<<','<<f.context.sender<<','<<MacText(f.context.peer)<<','<<unsigned(f.context.tid)<<','<<f.measurement.begin<<','<<f.measurement.stop<<','<<f.measurement.span<<','<<f.measurement.exposure<<','<<exposure::StatusName(f.measurement.status)<<','<<f.miss<<','<<f.oldGuard<<','<<f.guard<<','<<f.ceiling<<','<<f.weight<<','<<f.updated<<'\n';
}
void FrameDeadlineAdapter::ClearRegistrations(){for(auto node:m_registered){if(m_finalAuditEnabled&&m_finalClear(node)!=0)throw std::runtime_error("final-build runtime clear failed");if(m_clear(node)!=0)throw std::runtime_error("frame runtime clear failed");}m_registered.clear();}
void FrameDeadlineAdapter::Finish(FrameTime now){
 if(m_finished)return;
 if(!m_phyPending.empty())throw std::runtime_error("frame audit has unpaired PHY duration rows");
 RefreshMembership(now);m_engine.Advance(now);WriteFeedback();const auto registeredControlNodes=m_registered;ClearRegistrations();DisconnectRadioAckTraces();
 m_buildLog.flush();m_txLog.flush();m_feedbackLog.flush();if(m_floorLog.is_open())m_floorLog.flush();if(m_priorityLog.is_open())m_priorityLog.flush();if(m_radioServiceAware){m_radioAckLog.flush();m_radioDemandLog.flush();}if(m_nodeGuardLog.is_open())m_nodeGuardLog.flush();if(m_nativeCodec)m_nativePhyLog.flush();if(m_exposureGuardEnabled){m_exposureFeedbackLog.flush();m_exposureTxLog.flush();}if(m_releaseBridgeLog.is_open())m_releaseBridgeLog.flush();m_finished=true;
 if((m_exposureGuardEnabled&&(!m_exposureFeedbackLog||!m_exposureTxLog))||(m_nativeCodec&&!m_nativePhyLog)||m_callbackFailures||!m_buildLog||!m_txLog||!m_feedbackLog||(m_minBatchBytes&&!m_floorLog)||(m_priorityAware&&!m_priorityLog)||(m_nodeGuardAware&&!m_nodeGuardLog)||(m_radioServiceAware&&(m_radioAckFailures||!m_radioAckLog||!m_radioDemandLog)))throw std::runtime_error("frame callback/logging failed; trial invalid");
 if(m_releaseBridgeEnabled&&!m_releaseBridgeLog)throw std::runtime_error("release bridge diagnostics failed");
 if(m_finalAuditEnabled){m_finalBuildLog.flush();m_finalPhyLog.flush();if(!m_finalBuildLog||!m_finalPhyLog)throw std::runtime_error("final-build journal failed");}
 std::ofstream out(m_prefix+"_frame-summary.json");
 out<<"{\n  \"registered_control_nodes\": [";for(size_t i=0;i<registeredControlNodes.size();++i){if(i)out<<',';out<<registeredControlNodes[i];}out<<"],\n";
 out<<"  \"controller\": \""<<(m_priorityAware?"frame-priority":(m_mode==FrameMode::VoiceOnly?"frame-voice":"frame-qoe"))<<(m_minBatchBytes?"-floor":"")<<(!m_gameGuardEnabled?"-noguard":"")<<(m_directionalPath?"-pipeline":"")<<(m_radioServiceAware?"-radioack":"")<<(m_nodeGuardAware?"-nodeguard":"")<<(m_exposureGuardEnabled?"-exposure":"")<<(m_releaseBridgeEnabled?"-releasebridge":"")<<"\",\n";
 out<<"  \"control_stas\": "<<(m_controlStas?"true":"false")<<",\n  \"cap_hook_scope\": \""<<(m_controlStas?"controlled_APs_and_bulk_STAs":"controlled_APs_only")<<"\",\n  \"passive_rt_observation_scope\": \"controlled_APs_and_all_tracked_STAs\",\n";
 if(m_priorityAware&&!m_nodeGuardAware)out<<"  \"priority_aware_guard\": true,\n  \"priority_class_source\": \"past actual per-MPDU QoS TID; matched current sender/peer and membership epoch; max age1s\",\n  \"be_bk_rule\": \"integral_guard_zero; legacy selective gate\",\n  \"vi_vo_rule\": \"existing count integral; never selective suppress while class known\",\n  \"unknown_stale_rule\": \"legacy integral and selective gate\",\n  \"priority_class_codes\": \"0 unknown,1 BE_BK,2 VI_VO\",\n";
 if(m_nodeGuardAware&&!m_exposureGuardEnabled)out<<"  \"node_guard_aware\": true,\n  \"priority_aware_guard\": true,\n  \"priority_class_source\": \"past actual per-MPDU QoS TID; matched current sender/peer and membership epoch; max age1s\",\n  \"be_bk_downlink_rule\": \"stored integral guard zero; legacy selective gate\",\n  \"be_bk_uplink_rule\": \"original count integral; applied guard zero only for exact RT sender+peer+same observed TID build; legacy selective gate\",\n  \"vi_vo_rule\": \"existing count integral; never selective suppress while class known\",\n  \"unknown_stale_rule\": \"legacy integral and selective gate; no action bypass\",\n  \"node_guard_queue_information\": \"no queue inspection; matching link/TID does not prove packet queued or carried\",\n  \"priority_class_codes\": \"0 unknown,1 BE_BK,2 VI_VO\",\n";
 if(m_exposureGuardEnabled)out<<"  \"exposure_guard_enabled\": true,\n  \"node_guard_aware\": "<<(m_nodeGuardAware?"true":"false")<<",\n  \"priority_aware_guard\": "<<(m_priorityAware?"true":"false")<<",\n  \"be_bk_downlink_rule\": \"existing zero stored guard\",\n  \"be_bk_uplink_rule\": \"bounded exposure-weighted guard; own sender+peer+same TID bypass unchanged\",\n  \"exposure_alpha\": 0.015625,\n  \"exposure_epsilon\": 0.005,\n  \"exposure_step_formula\": \"min(500000ns,0.25*flow_budget_ns)\",\n  \"exposure_guard_formula\": \"clip(g+step*(exposure/span*miss-epsilon),0,min(B,EWMA_exposure)); first valid exposure initializes EWMA\",\n  \"exposure_unavailable_fallback\": \"hold guard and exposure mean; not zero evidence; true miss remains\",\n  \"exposure_pending_stop\": \"min(deadline,first app RX,first accepted radio ACK,now)\",\n  \"exposure_scope\": \"registered controllable home BE/BK TX union; same BSS/epoch; exclude own sender+peer+observed TID; no app-kind weights\",\n  \"exposure_is_attribution_heuristic\": true,\n  \"exposure_pruning\": \"mature before prune; retain all unresolved attempt spans including ACK/RX served demand\",\n  \"exposure_ledger_entries_at_finish\": "<<m_engine.ExposureLedgerSize()<<",\n";
 if(m_releaseBridgeEnabled)out<<"  \"release_bridge_enabled\": true,\n  \"release_bridge_fit_is_actual_span_guarantee\": false,\n  \"release_bridge_physical_ceiling_ns\": 5484000,\n";
 if(m_finalAuditEnabled)out<<"  \"final_membership_audit\": true,\n  \"final_build_records\": "<<m_finalRecords.size()<<",\n  \"final_unmatched_multi\": "<<m_finalUnmatchedMulti<<",\n  \"final_vector_changes\": "<<m_finalRateChanges<<",\n";
 if(m_nativeCodec)out<<"  \"native_codec\": \"UdpClient32B_SeqTs12_endpoint_attempt_ordinal\",\n  \"native_topology_supported\": 2,\n";
 if(m_directionalPath)out<<"  \"directional_path_pipeline\": true,\n  \"path_floor_physical_test\": \"total_one_way_wired_floor_all_directions\",\n  \"post_radio_wired_tail\": \"UL_total_floor_DL_zero\",\n  \"radio_release_information\": \"application_creation_plus_pre_radio_floor_is_lower_bound_not_MAC_ready_observation\",\n";
 if(m_radioServiceAware){
  out<<"  \"radio_service_ack_aware\": true,\n  \"radio_ack_is_application_success\": false,\n  \"radio_ack_source\": \"transmitting WifiMac.AckedMpdu; registered UDP "<<(m_nativeCodec?"native SeqTs12 with full endpoints and attempt ordinal":"SeqTsSize")<<"; current route and creation epoch\",\n"
     <<"  \"radio_ack_scope\": \"all tracked AP and STA WiFi MACs, once per MAC\",\n  \"radio_ack_maturity_advance\": false,\n"
     <<"  \"radio_ack_hooked_macs\": "<<m_radioAckMacsHooked<<",\n  \"radio_ack_mac_events\": "<<m_radioAckMacEvents<<",\n  \"radio_ack_failures\": "<<m_radioAckFailures<<",\n"
     <<"  \"radio_ack_mac_fragments_skipped\": "<<m_radioAckMacFragments<<",\n  \"radio_ack_ip_fragments_skipped\": "<<m_radioAckIpFragments<<",\n  \"radio_ack_status_counts\": {";
  bool firstStatus=true;for(const auto& [status,count]:m_radioAckStatuses){if(!firstStatus)out<<',';firstStatus=false;out<<'"'<<FrameRadioAckStatusName(FrameRadioAckStatus(status))<<"\":"<<count;}
  out<<"},\n  \"radio_demand_omissions_are_per_build_observations\": true,\n";
 }
 if(!m_gameGuardEnabled)out<<"  \"game_integral_guard_enabled\": false,\n";
 if(m_minBatchBytes)out<<"  \"batching_allowance_bytes\": "<<m_minBatchBytes<<",\n  \"floor_phy_allowance_ns\": 200000,\n  \"floor_formula\": \"max(raw_engine_ns,ceil(bytes*8e9/selected_bulk_rate_bps)+200000ns); constant gates override exactly\",\n  \"floor_is_not_deadline_guarantee\": true,\n";
 out<<"  \"instant_central_telemetry_assumed\": true,\n  \"no_periodic_control_tick\": true,\n"
    <<"  \"legacy_ampdu_byte_cap_summary_is_not_effective_frame_control\": true,\n"
    <<"  \"actual_ppdu_duration_source\": \"WifiPhyStateHelper.State(TX)\",\n  \"duration_cap_excludes_exchange_delay\": true,\n  \"first_single_mpdu_exception\": true,\n"
    <<"  \"constant_runtime_gate\": "<<(m_constantLimit!=std::numeric_limits<FrameTime>::min()?"true":"false")<<",\n"
    <<"  \"builds\": "<<m_buildId<<",\n  \"actual_qos_data_tx\": "<<m_actualTx<<",\n"
    <<"  \"unique_build_matches\": "<<m_uniqueTx<<",\n  \"multiple_same_cap_matches\": "<<m_sameCapTx<<",\n"
    <<"  \"ambiguous_build_matches\": "<<m_ambiguousTx<<",\n  \"unmatched_tx\": "<<m_unmatchedTx<<",\n"
    <<"  \"single_mpdu_exceptions\": "<<m_singleExceptions<<",\n  \"definite_duration_violations\": "<<m_definiteViolations<<",\n"
    <<"  \"callback_failures\": "<<m_callbackFailures<<",\n  \"flows\": [\n";
 bool first=true;for(const auto& [id,s]:m_engine.GetStats()){if(!first)out<<",\n";first=false;
  out<<"    {\"id\": "<<id<<", \"created\": "<<s.created<<", \"matured\": "<<s.matured<<", \"on_time\": "<<s.onTime<<", \"misses\": "<<s.misses<<", \"discarded_mixed\": "<<s.discardedMixed<<", \"guard_ns\": "<<s.guardNs<<", \"invalid_future_inputs\": "<<s.invalidFuture<<", \"duplicate_tx\": "<<s.duplicateTx<<", \"duplicate_rx\": "<<s.duplicateRx<<", \"physical_infeasible\": "<<(s.physicallyInfeasible?"true":"false");
  if(m_priorityAware&&!m_nodeGuardAware)out<<", \"last_observed_rt_tid\": "<<unsigned(s.observedTid)<<", \"last_rt_phy_ns\": "<<s.observedTidNs<<", \"current_priority_class\": "<<int(s.currentPriority);
  if(m_radioServiceAware)out<<", \"radio_ack_marked_pending\": "<<s.radioAckPending<<", \"radio_ack_after_app_rx\": "<<s.radioAckAfterAppRx<<", \"radio_ack_duplicates\": "<<s.radioAckDuplicates<<", \"radio_pending_omission_observations\": "<<s.radioDemandOmissions;
  if(m_exposureGuardEnabled)out<<", \"exposure_samples\": "<<s.exposureSamples<<", \"exposure_unavailable\": "<<s.exposureUnavailable<<", \"mean_exposure_ns\": "<<s.exposureMeanNs;
  out<<"}";}
 out<<"\n  ]\n}\n";out.flush();if(!out)throw std::runtime_error("frame summary write failed");
 if(m_finalAuditEnabled&&m_finalUnmatchedMulti)throw std::runtime_error("final membership audit lacks exact controlled multi-MPDU lineage");
 if(m_definiteViolations)throw std::runtime_error("frame duration audit failed: actual multi-MPDU TX exceeds every plausible build cap");
}
}
