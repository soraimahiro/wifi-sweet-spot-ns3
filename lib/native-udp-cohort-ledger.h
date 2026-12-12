#ifndef SWEETSPOT_NATIVE_UDP_COHORT_LEDGER_H
#define SWEETSPOT_NATIVE_UDP_COHORT_LEDGER_H
#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace sweetspot
{
// Pure bookkeeping. physicalTxNs is the native source CREATION timestamp,
// not a PHY TX or proof that the socket accepted the packet.
class NativeUdpCohortLedger
{
  public:
    struct Flow
    {
        uint64_t id=0,serverInstance=0;
        std::string label;
        uint32_t sourceNode=0,destinationNode=0,sourceIp=0,destinationIp=0;
        uint16_t destinationPort=0;
        uint32_t packetBytes=32;
    };
    struct Attempt
    {
        uint64_t ordinal=0,flow=0,totalBefore=0;
        uint32_t wireSeq=0,packetBytes=0;
        uint16_t sourcePort=0;
        int64_t physicalTxNs=0,firstRxNs=-1;
        int accepted=-1;
        bool identityValid=true;
    };
    struct Reception
    {
        uint64_t serverInstance=0,flow=0,attempt=0;
        uint32_t sourceIp=0,destinationIp=0,wireSeq=0;
        uint16_t sourcePort=0,destinationPort=0;
        int64_t physicalTxNs=0,rxNs=0;
        std::string status;
    };
    struct Counts
    {
        uint64_t creations=0,accepted=0,rejected=0,acceptanceUnknown=0;
        uint64_t received=0,onTime=0,late=0,notReceived=0;
        uint64_t completeCohort=0,cohortOnTime=0,cohortLate=0,cohortNotReceived=0;
        uint64_t matureWhole=0,matureWholeMisses=0;
        uint64_t administrativeTail=0,tailOnTimeObserved=0,tailUnresolved=0;
    };
    NativeUdpCohortLedger(int64_t initial,int64_t warmup,int64_t stop,int64_t budget)
        :initialNs(initial),warmupNs(warmup),stopNs(stop),budgetNs(budget)
    {
        if(initial<0||warmup<0||stop<=initial||budget<=0)throw std::invalid_argument("invalid supplemental cohort bounds");
    }
    void Register(const Flow& flow)
    {
        if(!flow.id||!flow.serverInstance||!flow.packetBytes||!flow.destinationPort||m_flows.count(flow.id))
            throw std::invalid_argument("invalid native flow registration");
        m_flows.emplace(flow.id,flow);
    }
    void Error(const std::string& error) { ++m_errors[error]; }
    bool Valid() const { return m_errors.empty(); }
    void ResolveCounter(uint64_t flow,uint64_t total)
    {
        const auto& spec=m_flows.at(flow);
        auto pending=m_pending.find(flow);
        if(pending==m_pending.end())
        {
            if(total!=0 && !m_seenFlow.count(flow))Error("accepted_bytes_without_source_creations");
            return;
        }
        auto& attempt=m_attempts.at(pending->second);
        if(total<attempt.totalBefore)Error("native_total_counter_decreased");
        else if(total-attempt.totalBefore==0)attempt.accepted=0;
        else if(total-attempt.totalBefore==spec.packetBytes)attempt.accepted=1;
        else Error("native_total_delta_not_zero_or_packet_size");
        m_pending.erase(pending);
    }
    uint64_t Create(uint64_t flow,uint64_t totalBefore,uint16_t sourcePort,
                    int64_t now,uint32_t observedFullBytes)
    {
        const auto& spec=m_flows.at(flow);
        ResolveCounter(flow,totalBefore);
        if(!m_seenFlow.count(flow)&&totalBefore!=0)Error("observer_attached_after_first_source_send");
        m_seenFlow.insert(flow);
        Attempt a;
        a.ordinal=m_attempts.size()+1;a.flow=flow;a.totalBefore=totalBefore;
        a.wireSeq=static_cast<uint32_t>(totalBefore/spec.packetBytes);
        a.packetBytes=observedFullBytes;a.sourcePort=sourcePort;a.physicalTxNs=now;
        if(totalBefore%spec.packetBytes||observedFullBytes!=spec.packetBytes||!sourcePort)
        { a.identityValid=false;Error("source_counter_size_or_port_contract_failed"); }
        const auto key=std::tuple(flow,a.wireSeq,now);
        auto& ids=m_identity[key];
        if(!ids.empty())
        {
            a.identityValid=false;Error("ambiguous_same_flow_wire_sequence_timestamp");
            for(auto id:ids)m_attempts[id-1].identityValid=false;
        }
        ids.push_back(a.ordinal);
        m_attempts.push_back(a);m_pending[flow]=a.ordinal-1;
        m_ports[flow].insert(sourcePort);
        return a.ordinal;
    }
    void Receive(uint64_t server,uint32_t sourceIp,uint16_t sourcePort,
                 uint32_t localIp,uint16_t localPort,uint32_t seq,int64_t tx,int64_t now)
    {
        Reception rx{server,0,0,sourceIp,localIp,seq,sourcePort,localPort,tx,now,"foreign_endpoint"};
        std::vector<uint64_t> candidates;
        bool expectedEndpoint=false;
        for(const auto& [id,flow]:m_flows)
        {
            if(flow.serverInstance!=server||flow.sourceIp!=sourceIp||flow.destinationPort!=localPort||
               (localIp!=0&&localIp!=flow.destinationIp)||!m_ports[id].count(sourcePort))continue;
            expectedEndpoint=true;
            const auto identity=m_identity.find(std::tuple(id,seq,tx));
            if(identity!=m_identity.end())for(auto ordinal:identity->second)
                if(m_attempts[ordinal-1].sourcePort==sourcePort)candidates.push_back(ordinal);
        }
        if(tx>now){rx.status="future_source_timestamp";Error(rx.status);}
        else if(candidates.size()>1){rx.status="ambiguous_identity";Error(rx.status);}
        else if(candidates.size()==1)
        {
            auto& attempt=m_attempts[candidates.front()-1];
            rx.flow=attempt.flow;rx.attempt=attempt.ordinal;
            if(!attempt.identityValid){rx.status="invalid_source_identity";Error(rx.status);}
            else if(attempt.firstRxNs>=0)rx.status="duplicate";
            else{attempt.firstRxNs=now;rx.status="matched";}
        }
        else if(expectedEndpoint){rx.status="unmatched_expected_endpoint";Error(rx.status);}
        m_receptions.push_back(rx);
    }
    bool RegisteredWireEndpoint(uint32_t sourceIp,uint16_t sourcePort,uint32_t destinationIp,uint16_t destinationPort) const
    {
        for(const auto& [id,flow]:m_flows)
        {
            const auto ports=m_ports.find(id);
            if(flow.sourceIp==sourceIp&&flow.destinationIp==destinationIp&&flow.destinationPort==destinationPort&&
               ports!=m_ports.end()&&ports->second.count(sourcePort))return true;
        }
        return false;
    }
    const Attempt* FindWireAttempt(uint32_t sourceIp,uint16_t sourcePort,uint32_t destinationIp,
                                   uint16_t destinationPort,uint32_t seq,int64_t tx) const
    {
        const Attempt* match=nullptr;
        for(const auto& [id,flow]:m_flows)
        {
            if(flow.sourceIp!=sourceIp||flow.destinationIp!=destinationIp||flow.destinationPort!=destinationPort)continue;
            const auto found=m_identity.find(std::tuple(id,seq,tx));if(found==m_identity.end())continue;
            for(auto ordinal:found->second)
            {
                const auto& attempt=m_attempts.at(ordinal-1);if(attempt.sourcePort!=sourcePort)continue;
                if(match)throw std::runtime_error("ambiguous native registered endpoint/wire identity");
                match=&attempt;
            }
        }
        return match;
    }
    bool InCompleteCohort(const Attempt& a) const
    {
        // Strict deadline<stop, including fast received tails only when their
        // CREATION belongs to this predeclared outcome-independent cohort.
        return a.physicalTxNs>=initialNs+warmupNs && a.physicalTxNs<stopNs-budgetNs;
    }
    Counts GetCounts(uint64_t flow=0) const
    {
        Counts c;
        for(const auto& a:m_attempts)
        {
            if(flow&&a.flow!=flow)continue;
            ++c.creations;c.accepted+=a.accepted==1;c.rejected+=a.accepted==0;c.acceptanceUnknown+=a.accepted<0;
            const bool received=a.firstRxNs>=0;
            const bool timely=received&&a.firstRxNs-a.physicalTxNs<=budgetNs;
            const bool late=received&&!timely;
            c.received+=received;c.onTime+=timely;c.late+=late;c.notReceived+=!received;
            if(InCompleteCohort(a))
            {++c.completeCohort;c.cohortOnTime+=timely;c.cohortLate+=late;c.cohortNotReceived+=!received;}
            if(a.physicalTxNs<stopNs-budgetNs)
            {++c.matureWhole;c.matureWholeMisses+=!timely;}
            else
            {++c.administrativeTail;c.tailOnTimeObserved+=timely;c.tailUnresolved+=!received;}
        }
        return c;
    }
    const auto& Flows() const { return m_flows; }
    const auto& Attempts() const { return m_attempts; }
    const auto& Receptions() const { return m_receptions; }
    const auto& Errors() const { return m_errors; }
    int64_t initialNs,warmupNs,stopNs,budgetNs;
  private:
    std::map<uint64_t,Flow> m_flows;
    std::vector<Attempt> m_attempts;
    std::vector<Reception> m_receptions;
    std::map<std::tuple<uint64_t,uint32_t,int64_t>,std::vector<uint64_t>> m_identity;
    std::map<uint64_t,std::size_t> m_pending;
    std::map<uint64_t,std::set<uint16_t>> m_ports;
    std::set<uint64_t> m_seenFlow;
    std::map<std::string,uint64_t> m_errors;
};
} // namespace sweetspot
#endif
