#ifndef SWEETSPOT_FRAME_EXPOSURE_GUARD_H
#define SWEETSPOT_FRAME_EXPOSURE_GUARD_H
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>
namespace sweetspot::exposure {
using Time=int64_t;using Mac=std::array<uint8_t,6>;
constexpr Time NONE=std::numeric_limits<Time>::max();
constexpr double ALPHA=1.0/64.0,EPSILON=.005;
struct Context {bool known=false;int64_t bss=-1;uint64_t epoch=0;uint32_t sender=0;Mac peer{};uint8_t tid=255;};
enum class Status {Available,UnknownIdentity,MissingCoverage,UnknownTransmission,EpochMismatch};
inline const char* StatusName(Status s){switch(s){case Status::Available:return "available";case Status::UnknownIdentity:return "unknown_or_stale_identity";case Status::MissingCoverage:return "missing_ledger_coverage";case Status::UnknownTransmission:return "unknown_transmission_context";case Status::EpochMismatch:return "transmission_epoch_mismatch";}return "invalid";}
struct Measurement {Status status=Status::MissingCoverage;Time begin=0,stop=0,exposure=0,span=0;bool Available()const{return status==Status::Available;}};
class Ledger {
 struct Tx {Context context;Time start=0,end=0;};
 std::deque<Tx> m_tx;Time m_coverage=NONE;
public:
 void Start(Time now){m_tx.clear();m_coverage=now;}
 void Record(Context context,Time start,Time duration,Time now){
  if(start<0||start>now||duration<0)throw std::invalid_argument("future/negative exposure TX");
  if(context.tid>3&&context.known)return;
  const auto end=duration>NONE-start?NONE:start+duration;
  m_tx.push_back({context,start,end});
 }
 Measurement Measure(Context flow,Time begin,Time stop,Time now)const{
  Measurement r;r.begin=begin;r.stop=std::min(stop,now);r.span=std::max(Time(0),r.stop-begin);
  if(!flow.known||flow.bss<0||flow.tid>7){r.status=Status::UnknownIdentity;return r;}
  if(begin<m_coverage){r.status=Status::MissingCoverage;return r;}
  std::vector<std::pair<Time,Time>> intervals;
  for(const auto& tx:m_tx){const auto left=std::max(begin,tx.start),right=std::min({r.stop,now,tx.end});if(right<=left)continue;
   if(!tx.context.known){r.status=Status::UnknownTransmission;return r;}
   if(tx.context.bss!=flow.bss)continue;
   if(tx.context.epoch!=flow.epoch){r.status=Status::EpochMismatch;return r;}
   if(tx.context.sender==flow.sender&&tx.context.peer==flow.peer&&tx.context.tid==flow.tid)continue;
   intervals.emplace_back(left,right);
  }
  std::sort(intervals.begin(),intervals.end());Time end=begin;
  for(const auto& [left,right]:intervals){r.exposure+=std::max(Time(0),right-std::max(end,left));end=std::max(end,right);}
  r.status=Status::Available;return r;
 }
 // Caller MUST mature all overdue attempts before advancing this watermark.
 // Retain crossing TXs, including a currently observed transmission's tail.
 void Prune(Time earliestUnresolvedOrNow){
  m_coverage=std::max(m_coverage,earliestUnresolvedOrNow);
  std::erase_if(m_tx,[&](const Tx& t){return t.end<=m_coverage;});
 }
 std::size_t Size()const{return m_tx.size();}
 Time CoverageStart()const{return m_coverage;}
};
struct GuardResult {double guard=0,ceiling=0,weight=0;bool updated=false;};
struct GuardState {
 bool initialized=false;double meanExposure=0;
 void Reset(){initialized=false;meanExposure=0;}
 GuardResult Update(double oldGuard,Time budget,const Measurement& m,bool miss){
  GuardResult r;r.guard=oldGuard;r.ceiling=initialized?std::min(double(budget),meanExposure):0;
  if(!m.Available())return r; // explicit HOLD, never manufacture zero evidence
  meanExposure=initialized?meanExposure+ALPHA*(double(m.exposure)-meanExposure):double(m.exposure);initialized=true;
  r.ceiling=std::min(double(budget),meanExposure);r.weight=m.span>0?std::clamp(double(m.exposure)/m.span,0.0,1.0):0;
  const double step=std::min(500000.0,.25*double(budget));
  r.guard=std::clamp(oldGuard+step*(r.weight*double(miss)-EPSILON),0.0,r.ceiling);r.updated=true;return r;
 }
};
}
#endif
