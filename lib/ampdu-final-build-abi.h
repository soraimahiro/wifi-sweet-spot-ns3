#ifndef AMPDU_FINAL_BUILD_ABI_H
#define AMPDU_FINAL_BUILD_ABI_H
#include <stdint.h>
// Optional passive extension. Does not alter existing cap ABI-1 signatures or
// any ns3 class. Pointer identities are opaque run-local audit data, never wire.
struct Ns3AmpduFinalMemberV1 {
 uint64_t packetUid,originalObject;
 uint32_t payloadBytes,subframeBegin,subframeCount;
 uint16_t sequenceControl;uint8_t amsdu,retry; // retry is diagnostic, not identity
};
struct Ns3AmpduFinalVectorV1 {
 uint64_t modeUid,rate,guardIntervalNs;
 uint32_t preamble,widthMHz;uint8_t nss,aggregation;
};
extern "C" {
typedef void (*Ns3AmpduFinalBuildObserverV1)(void*,uint64_t,uint32_t,const uint8_t*,uint8_t,
 int64_t,const Ns3AmpduFinalVectorV1*,const Ns3AmpduFinalMemberV1*,uint32_t,const uint64_t*,uint32_t);
typedef int (*Ns3AmpduFinalBuildSetV1)(uint32_t,Ns3AmpduFinalBuildObserverV1,void*);
typedef int (*Ns3AmpduFinalBuildClearV1)(uint32_t);
typedef uint64_t (*Ns3AmpduCurrentBuildTokenV1)();
}
#endif
