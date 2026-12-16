#pragma once
#include "arrival-window.h"
#include "association-tracker.h"
#include "vaaa-radio.h"
#include "ns3/application.h"
#include "ns3/seq-ts-size-header.h"
#include "ns3/wifi-net-device.h"
#include "ns3/wifi-psdu.h"
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sweetspot {
class Vaaa {
  public:
    using Codec = std::function<RadioDecode(ns3::Ptr<const ns3::WifiMpdu>, bool)>;
    Vaaa(AssociationTracker&, double, int64_t, const std::string&, bool, Codec = {});
    ~Vaaa();
    void EnableWindow() { windowEnabled=true; }
    void Attach(ns3::Ptr<ns3::Application>, ns3::Ptr<ns3::Application>, uint32_t, uint32_t, uint64_t);
    void AttachExternal(uint32_t, uint32_t, uint64_t);
    void RecordExternalTx(uint64_t, uint64_t, int64_t, uint32_t);
    void RecordExternalRx(uint64_t, uint64_t, int64_t);
    void Activate();
    void MembershipChanged();
    void Finish();

  private:
    bool windowEnabled=false;
    struct Flow {
        ArrivalWindow window;
        uint32_t source, destination;
        uint32_t sta = 0;
        bool uplink = false;
        int32_t ap = -1;
        uint8_t observedTid = 255;
        int64_t last = -1, period = 0;
        std::map<uint64_t, int64_t> pending;
    };
    using Hook = int64_t(*)(void*,uint32_t,const uint8_t*,uint8_t,uint64_t,int64_t,uint32_t,uint32_t);
    using Clear = int(*)(uint32_t);
    static int64_t Build(void*,uint32_t,const uint8_t*,uint8_t,uint64_t,int64_t,uint32_t,uint32_t) noexcept;
    int64_t Limit(uint32_t, uint8_t, int64_t);
    void Observe(uint32_t, ns3::Ptr<const ns3::WifiMpdu>, bool);
    void Tx(std::string,ns3::Ptr<const ns3::Packet>,const ns3::Address&,const ns3::Address&,const ns3::SeqTsSizeHeader&);
    void Rx(std::string,ns3::Ptr<const ns3::Packet>,const ns3::Address&,const ns3::Address&,const ns3::SeqTsSizeHeader&);
    void Disconnect();
    AssociationTracker& tracker;
    int64_t budget, path;
    std::string prefix;
    bool controlStas;
    Codec codec;
    std::map<uint64_t, Flow> flows;
    std::map<uint32_t, int32_t> association;
    std::set<uint64_t> ports;
    std::vector<uint32_t> registered;
    std::vector<std::function<void()>> disconnect;
    Clear clear = nullptr;
    uint64_t builds = 0, limited = 0, failures = 0, creations = 0, acknowledgements = 0;
};
} // namespace sweetspot
