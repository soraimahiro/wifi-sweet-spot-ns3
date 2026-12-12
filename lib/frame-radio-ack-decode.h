#ifndef SWEETSPOT_FRAME_RADIO_ACK_DECODE_H
#define SWEETSPOT_FRAME_RADIO_ACK_DECODE_H
#include "ns3/ipv4-header.h"
#include "ns3/llc-snap-header.h"
#include "ns3/seq-ts-size-header.h"
#include "ns3/udp-header.h"
#include "ns3/wifi-mpdu.h"
#include <cstdint>
#include <set>
#include <vector>
namespace sweetspot {
struct FrameRadioAckPacket { uint64_t flow=0,seq=0;int64_t txNs=0; };
struct FrameRadioAckDecode {
 std::vector<FrameRadioAckPacket> packets;
 bool macFragment=false;uint32_t ipFragmentsSkipped=0;
};
// Invoked only from an actual transmitting-MAC AckedMpdu trace (or explicit
// synthetic tests). No packet/header/tag on the real MPDU is modified.
inline FrameRadioAckDecode DecodeFrameRadioAck(ns3::Ptr<const ns3::WifiMpdu> mpdu,
                                               const std::set<uint64_t>& registered) {
 FrameRadioAckDecode result;
 const auto& header=mpdu->GetHeader();
 if(!header.IsData()||!header.HasData())return result;
 if(mpdu->IsFragment()){result.macFragment=true;return result;}
 auto parse=[&](ns3::Ptr<const ns3::Packet> original){
  if(original->GetSize()<8+20+8)return;
  auto packet=original->Copy();uint8_t prefix[8]{};packet->CopyData(prefix,8);
  if(prefix[0]!=0xaa||prefix[1]!=0xaa||prefix[2]!=0x03||prefix[6]!=0x08||prefix[7]!=0x00)return;
  ns3::LlcSnapHeader llc;packet->RemoveHeader(llc);uint8_t first=0;packet->CopyData(&first,1);
  if((first>>4)!=4||(first&15)<5||packet->GetSize()<unsigned(first&15)*4+8)return;
  ns3::Ipv4Header ip;packet->RemoveHeader(ip);if(ip.GetProtocol()!=17)return;
  if(ip.GetFragmentOffset()!=0||!ip.IsLastFragment()){++result.ipFragmentsSkipped;return;}
  ns3::UdpHeader udp;packet->RemoveHeader(udp);const uint64_t flow=udp.GetDestinationPort();
  if(!registered.count(flow))return;
  ns3::SeqTsSizeHeader seq;const auto applicationBytes=packet->GetSize();
  if(applicationBytes<seq.GetSerializedSize())return;
  packet->RemoveHeader(seq);
  if(seq.GetSize()!=applicationBytes)return;
  result.packets.push_back({flow,seq.GetSeq(),seq.GetTs().GetNanoSeconds()});
 };
 if(header.IsQosData()&&header.IsQosAmsdu()){
  for(const auto& [payload,subframe]:*mpdu)parse(payload);
 }else parse(mpdu->GetPacket());
 return result;
}
}
#endif
