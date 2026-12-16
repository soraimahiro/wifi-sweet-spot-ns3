#include "vaaa.h"
#include "ns3/simulator.h"
#include "ns3/wifi-mac.h"
#include "ns3/wifi-phy.h"
#include <algorithm>
#include <dlfcn.h>
#include <limits>
#include <stdexcept>

using namespace ns3;
namespace sweetspot {

Vaaa::Vaaa(AssociationTracker& t, double seconds, int64_t pathNs, const std::string& p,
           bool stas, Codec c)
    : tracker(t), budget(Seconds(seconds).GetNanoSeconds()), path(pathNs),
      prefix(p), controlStas(stas), codec(std::move(c))
{
    if (budget <= 0 || path < 0) throw std::invalid_argument("Invalid VAAA timing");
}

void Vaaa::AttachExternal(uint32_t src, uint32_t dst, uint64_t id)
{
    Flow f{};
    f.source = src;
    f.destination = dst;
    if (!flows.emplace(id, f).second) throw std::invalid_argument("Duplicate voice flow");
}

void Vaaa::Attach(Ptr<Application> source, Ptr<Application> sink, uint32_t src,
                  uint32_t dst, uint64_t id)
{
    AttachExternal(src, dst, id);
    ports.insert(id);
    auto context = std::to_string(id);
    auto connect = [&](Ptr<Application> app, std::string name, auto callback) {
        if (!app->TraceConnect(name, context, callback)) throw std::runtime_error(name);
        disconnect.push_back([=] { app->TraceDisconnect(name, context, callback); });
    };
    connect(source, "TxWithSeqTsSize", MakeCallback(&Vaaa::Tx, this));
    connect(sink, "RxWithSeqTsSize", MakeCallback(&Vaaa::Rx, this));
}

void Vaaa::Tx(std::string id, Ptr<const Packet>, const Address&, const Address&,
              const SeqTsSizeHeader& h)
{
    RecordExternalTx(std::stoull(id), h.GetSeq(), h.GetTs().GetNanoSeconds(), h.GetSize());
}

void Vaaa::Rx(std::string id, Ptr<const Packet>, const Address&, const Address&,
              const SeqTsSizeHeader& h)
{
    RecordExternalRx(std::stoull(id), h.GetSeq(), h.GetTs().GetNanoSeconds());
}

void Vaaa::RecordExternalTx(uint64_t id, uint64_t seq, int64_t tx, uint32_t)
{
    auto& f = flows.at(id);
    ++creations;
    if(windowEnabled && budget>path) f.window.Add(tx,budget-path);
    if (f.last >= 0 && tx > f.last) f.period = tx - f.last;
    f.last = tx;
    // Keep only attempts whose wireless service can still meet the budget.
    const auto wireAfter = f.uplink ? path : 0;
    for (auto it = f.pending.begin(); it != f.pending.end(); )
    {
        if (it->second + budget - wireAfter <= tx) it = f.pending.erase(it);
        else ++it;
    }
    if (f.ap >= 0) f.pending[seq] = tx;
}

void Vaaa::RecordExternalRx(uint64_t id, uint64_t seq, int64_t tx)
{
    auto& pending = flows.at(id).pending;
    auto it = pending.find(seq);
    if (it != pending.end() && it->second == tx) pending.erase(it);
}

void Vaaa::MembershipChanged()
{
    for (uint32_t i = 0; i < tracker.GetNStas(); ++i)
    {
        const auto& sta = tracker.GetSta(i);
        association[sta.node->GetId()] = sta.apIndex;
    }
    for (auto& [id, f] : flows)
    {
        const auto ap = tracker.GetSta(f.sta).apIndex;
        if (ap == f.ap) continue;
        f.ap = ap;
        f.pending.clear();
        f.observedTid = 255;
    }
}

void Vaaa::Observe(uint32_t node, Ptr<const WifiMpdu> mpdu, bool ack)
{
    const auto& h = mpdu->GetHeader();
    if (!h.IsData() || !h.HasData()) return;
    const auto decoded = codec ? codec(mpdu, ack) : DecodeRadio(mpdu, ports);
    for (const auto& packet : decoded.packets)
    {
        auto& f = flows.at(packet.flow);
        auto it = f.pending.find(packet.seq);
        if (it == f.pending.end() || it->second != packet.txNs || f.ap < 0) continue;
        const auto& ap = tracker.GetAp(f.ap);
        const auto& sta = tracker.GetSta(f.sta);
        if (node != (f.uplink ? f.source : ap.node->GetId())) continue;
        if (h.GetAddr1() != (f.uplink ? ap.mac : Mac48Address::ConvertFrom(sta.wifiDevice->GetAddress())))
            continue;
        if (ack)
        {
            f.pending.erase(it);
            ++acknowledgements;
        }
        else if (h.IsQosData()) f.observedTid = h.GetQosTid();
    }
}

int64_t Vaaa::Limit(uint32_t node, uint8_t tid, int64_t now)
{
    constexpr auto unlimited = std::numeric_limits<int64_t>::max();
    auto limit = unlimited;
    const auto ap = association.at(node);
    const auto slack = budget - path;
    if (ap < 0 || slack <= 0) return unlimited;
    for (const auto& [id, f] : flows)
    {
        if (f.ap != ap || f.last < 0) continue;
        // Avoid throttling the queue that must carry voice itself.
        const auto sender = f.uplink ? f.source : tracker.GetAp(ap).node->GetId();
        if (sender == node && tid == f.observedTid) continue;
        auto protect = [&](int64_t creation) {
            const auto until = creation + (f.uplink ? 0 : path) - now;
            if (until + slack > 0) limit = std::min(limit, std::max<int64_t>(0, until));
        };
        for (const auto& [seq, tx] : f.pending) protect(tx);
        if(windowEnabled)
            limit=std::min(limit,f.window.Cap(now,f.uplink?0:path,slack));
        else if (f.period > 0 && f.last + f.period >= now) protect(f.last + f.period);
        if (limit == 0) break;
    }
    if (limit != unlimited) ++limited;
    return limit;
}

int64_t Vaaa::Build(void* ctx, uint32_t node, const uint8_t*, uint8_t tid, uint64_t,
                    int64_t now, uint32_t, uint32_t) noexcept
{
    auto& self = *static_cast<Vaaa*>(ctx);
    ++self.builds;
    try { return self.Limit(node, tid, now); }
    catch (...) { ++self.failures; return 0; }
}

void Vaaa::Activate()
{
    using Version = uint32_t(*)();
    using Setter = int(*)(uint32_t, uint8_t, Hook, void*);
    auto version = reinterpret_cast<Version>(dlsym(RTLD_DEFAULT, "ns3_ampdu_peer_limit_abi_version"));
    auto set = reinterpret_cast<Setter>(dlsym(RTLD_DEFAULT, "ns3_ampdu_peer_airtime_set_v1"));
    clear = reinterpret_cast<Clear>(dlsym(RTLD_DEFAULT, "ns3_ampdu_peer_limit_clear_v1"));
    if (!version || version() != 1 || !set || !clear)
        throw std::runtime_error("VAAA requires patched ns-3.48 airtime ABI v1");

    auto connect = [&](auto object, std::string name, auto cb) {
        if (!object->TraceConnectWithoutContext(name, cb)) throw std::runtime_error(name);
        disconnect.push_back([=] { object->TraceDisconnectWithoutContext(name, cb); });
    };
    auto watch = [&](Ptr<Node> node, bool controlled) {
        const auto id = node->GetId();
        if (controlled)
        {
            if (set(id, 0x0f, &Vaaa::Build, this)) throw std::runtime_error("VAAA registration failed");
            registered.push_back(id);
        }
        for (uint32_t d = 0; d < node->GetNDevices(); ++d)
        {
            auto wifi = DynamicCast<WifiNetDevice>(node->GetDevice(d));
            if (!wifi) continue;
            connect(wifi->GetMac(), "AckedMpdu", MakeBoundCallback(
                +[](Vaaa* v, uint32_t n, Ptr<const WifiMpdu> m) { v->Observe(n, m, true); }, this, id));
            for (uint32_t j = 0; j < wifi->GetNPhys(); ++j)
                connect(wifi->GetPhy(j), "PhyTxPsduBegin", MakeBoundCallback(
                    +[](Vaaa* v, uint32_t n, WifiConstPsduMap psdus, WifiTxVector, double) {
                        for (const auto& [sta, psdu] : psdus)
                            for (const auto& m : *psdu) v->Observe(n, m, false);
                    }, this, id));
        }
    };
    for (uint32_t i = 0; i < tracker.GetNAps(); ++i)
    {
        const auto& ap = tracker.GetAp(i);
        association[ap.node->GetId()] = i;
        watch(ap.node, ap.controlled);
    }
    for (uint32_t i = 0; i < tracker.GetNStas(); ++i)
    {
        const auto& sta = tracker.GetSta(i);
        watch(sta.node, controlStas && sta.hasBulk);
    }
    for (auto& [id, f] : flows)
    {
        for (f.sta = 0; f.sta < tracker.GetNStas(); ++f.sta)
        {
            auto node = tracker.GetSta(f.sta).node->GetId();
            f.uplink = f.source == node;
            if (f.uplink || f.destination == node) break;
        }
        if (f.sta == tracker.GetNStas()) throw std::runtime_error("Missing voice STA");
    }
    MembershipChanged();
}

void Vaaa::Disconnect()
{
    for (auto node : registered) if (clear(node)) ++failures;
    registered.clear();
    for (auto& detach : disconnect) detach();
    disconnect.clear();
}

Vaaa::~Vaaa() { Disconnect(); }

void Vaaa::Finish()
{
    Disconnect();
    if(windowEnabled) {
        std::ofstream audit(prefix+"_windows.csv");
        audit<<"flow,forecasts,hits,restarts\n";
        for(const auto& [id,f]:flows)
            audit<<id<<','<<f.window.forecasts<<','<<f.window.hits<<','<<f.window.restarts<<"\n";
        audit.close();
        if(!audit) throw std::runtime_error("window audit");
    }
    std::ofstream out(prefix + "_vaaa.json");
    out << R"({"controller":")" << (windowEnabled ? "vaaa-window" : "vaaa") << R"(","builds":)" << builds
        << R"(,"limited_builds":)" << limited << R"(,"voice_creations":)" << creations
        << R"(,"acknowledgements":)" << acknowledgements << R"(,"failures":)" << failures << "}\n";
    out.close();
    if (!out || failures) throw std::runtime_error("VAAA audit failed");
}
} // namespace sweetspot
