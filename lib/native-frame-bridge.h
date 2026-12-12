#ifndef SWEETSPOT_NATIVE_FRAME_BRIDGE_H
#define SWEETSPOT_NATIVE_FRAME_BRIDGE_H
#include "frame-deadline-adapter.h"
#include "native-udp-cohort-audit.h"
#include "ns3/seq-ts-header.h"
#include "ns3/ipv4-l3-protocol.h"
#include <fstream>
namespace sweetspot {
// Supplemental passive bridge. Native applications and their packet format
// remain unchanged. Every Frame sequence is a unique creation ordinal, NEVER
// the native wire sequence that is reused after a rejected socket send.
class NativeFrameBridge {
public:
 NativeFrameBridge(NativeUdpCohortAudit& audit,const std::string& prefix):m_audit(audit){
  m_identity.open(prefix+"_frame-native-identity.csv");
  if(!m_identity)throw std::runtime_error("cannot open native Frame identity proof");
  m_identity<<"now_ns,event,flow_id,attempt_id,wire_seq,physical_tx_ns,source_ip,source_port,destination_ip,destination_port,status\n";
 }
 FrameDeadlineAdapter::PacketCodec Codec(){return [this](ns3::Ptr<const ns3::WifiMpdu> mpdu,bool ack){return Decode(mpdu,ack);};}
 void Bind(FrameDeadlineAdapter& frame){
  if(m_frame)throw std::runtime_error("native Frame bridge bound twice");m_frame=&frame;
  m_audit.SetCausalObserver(
   [this](const NativeUdpCohortLedger::Flow& flow,const NativeUdpCohortLedger::Attempt& attempt){
    if(!attempt.identityValid||!m_audit.Ledger().Valid())throw std::runtime_error("invalid native Frame creation identity");
    m_frame->RecordExternalTx(flow.id,attempt.ordinal,attempt.physicalTxNs,attempt.packetBytes);
    Identity("creation",flow,attempt,"created_attempt_not_socket_acceptance");
   },
   [this](const NativeUdpCohortLedger::Reception& reception){
    if(reception.status!="matched"&&reception.status!="duplicate")return;
    const auto& attempt=m_audit.Ledger().Attempts().at(reception.attempt-1);
    auto evidence=m_localDelivery.find(attempt.ordinal);
    if(evidence==m_localDelivery.end()||evidence->second.empty()||evidence->second.front()!=ns3::Simulator::Now().GetNanoSeconds())
     throw std::runtime_error("native app reception lacks exact registered IPv4 LocalDeliver evidence");
    evidence->second.erase(evidence->second.begin());if(evidence->second.empty())m_localDelivery.erase(evidence);
    m_frame->RecordExternalRx(reception.flow,attempt.ordinal,attempt.physicalTxNs);
    Identity("application_rx",m_audit.Ledger().Flows().at(reception.flow),attempt,reception.status);
   });
 }
 void Register(uint64_t id,const std::string& label,ns3::Ptr<ns3::Application> client,
               ns3::Ptr<ns3::Application> server,ns3::Ipv4Address source,
               ns3::Ipv4Address destination,uint16_t port,uint32_t bytes){
  if(!m_frame)throw std::runtime_error("native Frame bridge not bound");
  m_audit.Register(id,label,client,server,source,destination,port,bytes);
  m_frame->AttachExternal(client->GetNode()->GetId(),server->GetNode()->GetId(),id,FrameTrafficKind::Voice);
  auto ipv4=server->GetNode()->GetObject<ns3::Ipv4L3Protocol>();
  if(!ipv4)throw std::runtime_error("native Frame requires registered server IPv4 stack");
  if(m_receivers.insert(ns3::PeekPointer(ipv4)).second){
   auto callback=ns3::MakeBoundCallback(&NativeFrameBridge::LocalDeliverThunk,this,server->GetNode()->GetId());
   if(!ipv4->TraceConnectWithoutContext("LocalDeliver",callback))throw std::runtime_error("native IPv4 destination trace unavailable");
   m_connections.push_back({ipv4,callback});
  }
 }
 void Finish(){
  m_audit.Finalize();Disconnect();m_identity.flush();
  if(!m_identity||!m_audit.Ledger().Valid())throw std::runtime_error("native Frame identity/cohort ledger invalid");
 }
 ~NativeFrameBridge(){Disconnect();m_audit.SetCausalObserver({},{});}
 FrameRadioAckDecode Decode(ns3::Ptr<const ns3::WifiMpdu> mpdu,bool ack){
  FrameRadioAckDecode result;const auto& header=mpdu->GetHeader();
  if(!header.IsData()||!header.HasData())return result;
  if(mpdu->IsFragment())throw std::runtime_error("native Frame does not support fragmented MAC data; trial invalid");
  auto parse=[&](ns3::Ptr<const ns3::Packet> original){
   if(original->GetSize()<8+20)return;
   auto packet=original->Copy();uint8_t llcPrefix[8]{};packet->CopyData(llcPrefix,8);
   if(llcPrefix[0]!=0xaa||llcPrefix[1]!=0xaa||llcPrefix[2]!=3||llcPrefix[6]!=8||llcPrefix[7]!=0)return;
   ns3::LlcSnapHeader llc;packet->RemoveHeader(llc);uint8_t first=0;packet->CopyData(&first,1);
   if((first>>4)!=4||(first&15)<5||packet->GetSize()<unsigned(first&15)*4)return;
   ns3::Ipv4Header ip;packet->RemoveHeader(ip);
   if(ip.GetFragmentOffset()!=0||!ip.IsLastFragment())throw std::runtime_error("native Frame does not support IPv4 fragments; trial invalid");
   if(ip.GetProtocol()!=17||packet->GetSize()<8)return;
   ns3::UdpHeader udp;packet->RemoveHeader(udp);
   if(!m_audit.Ledger().RegisteredWireEndpoint(ip.GetSource().Get(),udp.GetSourcePort(),ip.GetDestination().Get(),udp.GetDestinationPort()))return;
   ns3::SeqTsHeader seq;if(packet->GetSize()<seq.GetSerializedSize())throw std::runtime_error("truncated registered native SeqTs payload");
   const auto appBytes=packet->GetSize();packet->RemoveHeader(seq);
   const auto* attempt=m_audit.Ledger().FindWireAttempt(ip.GetSource().Get(),udp.GetSourcePort(),ip.GetDestination().Get(),udp.GetDestinationPort(),seq.GetSeq(),seq.GetTs().GetNanoSeconds());
   if(!attempt||!attempt->identityValid||appBytes!=attempt->packetBytes||attempt->physicalTxNs>ns3::Simulator::Now().GetNanoSeconds())throw std::runtime_error("unmatched/invalid registered native Frame wire identity");
   result.packets.push_back({attempt->flow,attempt->ordinal,attempt->physicalTxNs});
   Identity(ack?"radio_ack_decode":"actual_phy_decode",m_audit.Ledger().Flows().at(attempt->flow),*attempt,"endpoint_and_wire_identity_matched_not_application_success");
  };
  if(header.IsQosData()&&header.IsQosAmsdu())for(const auto& [payload,subframe]:*mpdu)parse(payload);
  else parse(mpdu->GetPacket());
  return result;
 }
private:
 static void LocalDeliverThunk(NativeFrameBridge* self,uint32_t node,const ns3::Ipv4Header& ip,ns3::Ptr<const ns3::Packet> original,uint32_t){
  if(ip.GetProtocol()!=17||original->GetSize()<8)return;
  if(ip.GetFragmentOffset()!=0||!ip.IsLastFragment())throw std::runtime_error("native Frame local fragment unsupported");
  auto packet=original->Copy();ns3::UdpHeader udp;packet->RemoveHeader(udp);
  if(!self->m_audit.Ledger().RegisteredWireEndpoint(ip.GetSource().Get(),udp.GetSourcePort(),ip.GetDestination().Get(),udp.GetDestinationPort()))return;
  ns3::SeqTsHeader seq;const auto bytes=packet->GetSize();
  if(bytes<seq.GetSerializedSize())throw std::runtime_error("native local SeqTs payload truncated");packet->RemoveHeader(seq);
  const auto* attempt=self->m_audit.Ledger().FindWireAttempt(ip.GetSource().Get(),udp.GetSourcePort(),ip.GetDestination().Get(),udp.GetDestinationPort(),seq.GetSeq(),seq.GetTs().GetNanoSeconds());
  if(!attempt||!attempt->identityValid||attempt->packetBytes!=bytes)throw std::runtime_error("native local wire identity unmatched");
  const auto& flow=self->m_audit.Ledger().Flows().at(attempt->flow);
  if(flow.destinationNode!=node)throw std::runtime_error("native local packet arrived at wrong registered server node");
  self->m_localDelivery[attempt->ordinal].push_back(ns3::Simulator::Now().GetNanoSeconds());
  self->Identity("ip_local_deliver",flow,*attempt,"actual_IPv4_src_dst_ports_and_server_node_not_app_success");
 }
 void Disconnect(){
  for(const auto& c:m_connections)if(!c.ipv4->TraceDisconnectWithoutContext("LocalDeliver",c.callback))m_audit.ErrorForBridge("native_local_trace_disconnect_failed");
  m_connections.clear();
 }
 void Identity(const std::string& event,const NativeUdpCohortLedger::Flow& flow,const NativeUdpCohortLedger::Attempt& a,const std::string& status){
  m_identity<<ns3::Simulator::Now().GetNanoSeconds()<<','<<event<<','<<a.flow<<','<<a.ordinal<<','<<a.wireSeq<<','<<a.physicalTxNs<<','<<ns3::Ipv4Address(flow.sourceIp)<<','<<a.sourcePort<<','<<ns3::Ipv4Address(flow.destinationIp)<<','<<flow.destinationPort<<','<<status<<'\n';
 }
 struct LocalConnection {ns3::Ptr<ns3::Ipv4L3Protocol> ipv4;ns3::Callback<void,const ns3::Ipv4Header&,ns3::Ptr<const ns3::Packet>,uint32_t> callback;};
 std::set<ns3::Ipv4L3Protocol*> m_receivers;std::vector<LocalConnection> m_connections;
 std::map<uint64_t,std::vector<int64_t>> m_localDelivery;
 NativeUdpCohortAudit& m_audit;FrameDeadlineAdapter* m_frame=nullptr;std::ofstream m_identity;
};
}
#endif
