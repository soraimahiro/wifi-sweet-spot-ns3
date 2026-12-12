#ifndef SWEETSPOT_FRAME_BATCH_FLOOR_H
#define SWEETSPOT_FRAME_BATCH_FLOOR_H
#include "frame-deadline-engine.h"
#include <algorithm>
#include <cmath>
namespace sweetspot {
struct FrameBatchLimit {FrameTime floorNs=0,returnedNs=FRAME_NO_LIMIT;bool rateAvailable=false;};
inline FrameBatchLimit ApplyFrameBatchFloor(FrameTime rawEngineNs,uint64_t selectedRateBps,
    uint32_t minBatchBytes,FrameTime constantOverride=std::numeric_limits<FrameTime>::min()){
 FrameBatchLimit result;result.rateAvailable=selectedRateBps>0;
 if(minBatchBytes&&selectedRateBps){
  const long double ns=std::ceil(static_cast<long double>(minBatchBytes)*8000000000.0L/selectedRateBps)+200000.0L;
  result.floorNs=ns>=FRAME_NO_LIMIT?FRAME_NO_LIMIT:FrameTime(ns);
 }
 result.returnedNs=minBatchBytes?std::max(rawEngineNs,result.floorNs):rawEngineNs;
 if(constantOverride!=std::numeric_limits<FrameTime>::min())result.returnedNs=constantOverride;
 return result;
}
}
#endif
