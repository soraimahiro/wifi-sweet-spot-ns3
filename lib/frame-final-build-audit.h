#ifndef FRAME_FINAL_BUILD_AUDIT_H
#define FRAME_FINAL_BUILD_AUDIT_H
#include "ampdu-final-build-abi.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
namespace sweetspot {
struct FrameFinalIdentity {
 std::vector<Ns3AmpduFinalMemberV1> members;std::vector<uint64_t> subframes;
 bool operator==(const FrameFinalIdentity& other)const{
  if(members.size()!=other.members.size()||subframes!=other.subframes)return false;
  for(size_t i=0;i<members.size();++i){const auto& a=members[i];const auto& b=other.members[i];
   if(a.packetUid!=b.packetUid||a.originalObject!=b.originalObject||a.payloadBytes!=b.payloadBytes||a.sequenceControl!=b.sequenceControl||a.amsdu!=b.amsdu||a.subframeBegin!=b.subframeBegin||a.subframeCount!=b.subframeCount)return false;
  }return true; // Deliberately ignore transient retry bit.
 }
};
inline bool FrameFinalVectorEqual(const Ns3AmpduFinalVectorV1& a,const Ns3AmpduFinalVectorV1& b){return a.modeUid==b.modeUid&&a.rate==b.rate&&a.guardIntervalNs==b.guardIntervalNs&&a.preamble==b.preamble&&a.widthMHz==b.widthMHz&&a.nss==b.nss&&a.aggregation==b.aggregation;}
template<class MpduPtr> FrameFinalIdentity CaptureFrameFinalIdentity(const std::vector<MpduPtr>& list){
 FrameFinalIdentity result;
 for(const auto& item:list){const auto original=item->GetOriginal();const auto& header=item->GetHeader();
  Ns3AmpduFinalMemberV1 member{};member.packetUid=original->GetPacket()->GetUid();member.originalObject=reinterpret_cast<uintptr_t>(&*original);member.payloadBytes=original->GetPacket()->GetSize();member.sequenceControl=header.GetSequenceControl();member.amsdu=header.IsQosData()&&header.IsQosAmsdu();member.retry=header.IsRetry();member.subframeBegin=result.subframes.size();
  if(member.amsdu)for(const auto& pair:*original){result.subframes.push_back(pair.first->GetUid());++member.subframeCount;}
  result.members.push_back(member);
 }return result;
}
template<class Vector> Ns3AmpduFinalVectorV1 CaptureFrameFinalVector(const Vector& v){Ns3AmpduFinalVectorV1 result{};result.modeUid=v.GetMode().GetUid();result.rate=v.GetMode().GetDataRate(v);result.guardIntervalNs=v.GetGuardInterval().GetNanoSeconds();result.preamble=uint32_t(v.GetPreambleType());result.widthMHz=uint32_t(v.GetChannelWidth());result.nss=v.GetNss();result.aggregation=v.IsAggregation();return result;}
struct FrameFinalBuildRecord {
 uint64_t token=0,projectBuild=0;uint32_t node=0;std::array<uint8_t,6> peer{};uint8_t tid=0;int64_t buildNs=0,limitNs=0;Ns3AmpduFinalVectorV1 vector{};FrameFinalIdentity identity;
};
inline std::vector<size_t> MatchFrameFinalBuilds(const std::vector<FrameFinalBuildRecord>& records,uint32_t node,const std::array<uint8_t,6>& peer,uint8_t tid,int64_t txNs,const Ns3AmpduFinalVectorV1& vector,const FrameFinalIdentity& identity){
 std::vector<size_t> result;
 // Preserve preexisting route/rate eligibility. Other vector changes are
 // diagnostic; a new rate requires an eligible finalized snapshot, never a
 // duration-derived cap choice. Historical records are not consumed.
 for(size_t i=0;i<records.size();++i){const auto& r=records[i];if(r.node==node&&r.peer==peer&&r.tid==tid&&r.buildNs<=txNs&&r.vector.rate==vector.rate&&r.identity==identity)result.push_back(i);}
 return result; // No consumption, latest preference, subset guess or duration input.
}
}
#endif
