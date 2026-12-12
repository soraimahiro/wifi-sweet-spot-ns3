#ifndef SWEETSPOT_NATIVE_UDP_COHORT_AUDIT_H
#define SWEETSPOT_NATIVE_UDP_COHORT_AUDIT_H
#include "native-udp-cohort-ledger.h"
#include "ns3/application.h"
#include "ns3/callback.h"
#include "ns3/inet-socket-address.h"
#include "ns3/ipv4-address.h"
#include "ns3/node.h"
#include "ns3/packet.h"
#include "ns3/seq-ts-header.h"
#include "ns3/simulator.h"
#include "ns3/udp-client.h"
#include "ns3/udp-server.h"
#include "ns3/uinteger.h"
#include <fstream>
#include <functional>
#include <utility>
#include <iomanip>
#include <sstream>

namespace sweetspot
{
// Not an ns3::Object: feature-off creates no additional simulator object,
// application, packet, tag, RNG stream or event. Optional causal observers are empty unless a Frame bridge is enabled.
class NativeUdpCohortAudit
{
  public:
    NativeUdpCohortAudit(ns3::Time initial,ns3::Time warmup,ns3::Time stop,ns3::Time budget)
        :m_ledger(initial.GetNanoSeconds(),warmup.GetNanoSeconds(),stop.GetNanoSeconds(),budget.GetNanoSeconds()){}
    void Register(uint64_t id,const std::string& label,ns3::Ptr<ns3::Application> source,
                  ns3::Ptr<ns3::Application> receiver,ns3::Ipv4Address sourceIp,
                  ns3::Ipv4Address destinationIp,uint16_t port,uint32_t bytes)
    {
        auto client=ns3::DynamicCast<ns3::UdpClient>(source);
        auto server=ns3::DynamicCast<ns3::UdpServer>(receiver);
        if(!client||!server)throw std::invalid_argument("native audit requires the existing UdpClient/UdpServer");
        if(m_clientIds.count(ns3::PeekPointer(client)))throw std::invalid_argument("source client registered twice");
        ns3::UintegerValue configured;client->GetAttribute("PacketSize",configured);
        if(configured.Get()!=bytes||bytes<12)throw std::invalid_argument("native packet-size contract mismatch");
        uint64_t serverId=0;
        auto old=m_servers.find(ns3::PeekPointer(server));
        if(old==m_servers.end())
        {
            serverId=m_servers.size()+1;m_servers[ns3::PeekPointer(server)]=serverId;
            const bool attached=server->TraceConnectWithoutContext("RxWithAddresses",
                ns3::MakeBoundCallback(&NativeUdpCohortAudit::OnRx,this,serverId));
            if(!attached)throw std::runtime_error("native UdpServer receive trace unavailable");
        }
        else serverId=old->second;
        m_ledger.Register({id,serverId,label,source->GetNode()->GetId(),receiver->GetNode()->GetId(),
                           sourceIp.Get(),destinationIp.Get(),port,bytes});
        m_clients[id]=client;m_clientIds[ns3::PeekPointer(client)]=id;
        const bool attached=client->TraceConnectWithoutContext("TxWithAddresses",
            ns3::MakeBoundCallback(&NativeUdpCohortAudit::OnTx,this,id));
        if(!attached)throw std::runtime_error("native UdpClient creation trace unavailable");
    }
    using CreationObserver=std::function<void(const NativeUdpCohortLedger::Flow&,const NativeUdpCohortLedger::Attempt&)>;
    using ReceptionObserver=std::function<void(const NativeUdpCohortLedger::Reception&)>;
    void SetCausalObserver(CreationObserver created,ReceptionObserver received)
    {m_creationObserver=std::move(created);m_receptionObserver=std::move(received);}
    void ErrorForBridge(const std::string& error){m_ledger.Error(error);}
    const NativeUdpCohortLedger& Ledger() const { return m_ledger; }
    void Finalize()
    {
        for(const auto& [id,client]:m_clients)m_ledger.ResolveCounter(id,client->GetTotalTx());
        for(const auto& attempt:m_ledger.Attempts())if(attempt.accepted==0&&attempt.firstRxNs>=0)
            m_ledger.Error("reception_for_native_socket_rejected_creation");
    }
    void Dump(const std::string& prefix)
    {
        Finalize();
        std::ofstream tx(prefix+"_native_cohort_tx.csv"),rx(prefix+"_native_cohort_rx.csv"),
                      flows(prefix+"_native_cohort_flows.csv"),stats(prefix+"_native_cohort_stats.json");
        if(!tx||!rx||!flows||!stats)throw std::runtime_error("cannot open supplemental native cohort outputs");
        flows<<"flow_id,label,client_node,server_node,server_instance,source_ip,destination_ip,destination_port,packet_bytes\n";
        for(const auto& [id,f]:m_ledger.Flows())flows<<id<<','<<Csv(f.label)<<','<<f.sourceNode<<','<<f.destinationNode<<','<<f.serverInstance<<','<<Ip(f.sourceIp)<<','<<Ip(f.destinationIp)<<','<<f.destinationPort<<','<<f.packetBytes<<'\n';
        tx<<"attempt_id,flow_id,wire_seq,physical_tx_ns,deadline_ns,source_port,packet_bytes,total_accepted_bytes_before,identity_valid,native_socket_accepted,in_complete_deadline_cohort,first_rx_ns,on_time_observed,deadline_strictly_before_stop,administrative_tail\n";
        for(const auto& a:m_ledger.Attempts())tx<<a.ordinal<<','<<a.flow<<','<<a.wireSeq<<','<<a.physicalTxNs<<','<<a.physicalTxNs+m_ledger.budgetNs<<','<<a.sourcePort<<','<<a.packetBytes<<','<<a.totalBefore<<','<<a.identityValid<<','<<a.accepted<<','<<m_ledger.InCompleteCohort(a)<<','<<a.firstRxNs<<','<<(a.firstRxNs>=0&&a.firstRxNs-a.physicalTxNs<=m_ledger.budgetNs)<<','<<(a.physicalTxNs<m_ledger.stopNs-m_ledger.budgetNs)<<','<<(a.physicalTxNs>=m_ledger.stopNs-m_ledger.budgetNs)<<'\n';
        rx<<"server_instance,flow_id,attempt_id,source_ip,source_port,local_bind_ip,destination_port,wire_seq,physical_tx_ns,rx_ns,status\n";
        for(const auto& r:m_ledger.Receptions())rx<<r.serverInstance<<','<<r.flow<<','<<r.attempt<<','<<Ip(r.sourceIp)<<','<<r.sourcePort<<','<<Ip(r.destinationIp)<<','<<r.destinationPort<<','<<r.wireSeq<<','<<r.physicalTxNs<<','<<r.rxNs<<','<<r.status<<'\n';
        stats<<"{\n  \"schema\": \"native-udp-creation-cohort-v1\",\n  \"valid\": "<<(m_ledger.Valid()?"true":"false")<<",\n  \"native_cohort_audit\": true,\n  \"initial_ns\": "<<m_ledger.initialNs<<",\n  \"warmup_offset_ns\": "<<m_ledger.warmupNs<<",\n  \"stop_ns\": "<<m_ledger.stopNs<<",\n  \"budget_ns\": "<<m_ledger.budgetNs<<",\n  \"no_added_drain_or_events\": true,\n  \"physical_tx_ns_meaning\": \"source_application_creation_not_PHY_or_socket_acceptance\",\n  \"cohort\": \"creation>=initial+warmup AND creation+budget<stop; independent_of_reception_outcome\",\n  \"not_received_meaning\": \"not observed by native stop; complete cohort counts this as a deadline failure, not proof of permanent loss\",\n  \"legacy_metrics_unchanged\": true,\n  \"errors\": {";
        bool comma=false;for(const auto& [name,n]:m_ledger.Errors()){if(comma)stats<<',';comma=true;stats<<'\n'<<"    "<<Json(name)<<": "<<n;}
        stats<<"\n  },\n  \"whole_run_and_complete_cohort\": ";WriteCounts(stats,m_ledger.GetCounts());
        stats<<",\n  \"flows\": [";comma=false;
        for(const auto& [id,f]:m_ledger.Flows())
        {if(comma)stats<<',';comma=true;stats<<"\n    {\"flow_id\": "<<id<<", \"label\": "<<Json(f.label)<<", \"counts\": ";WriteCounts(stats,m_ledger.GetCounts(id));stats<<'}';}
        stats<<"\n  ]\n}\n";
    }
  private:
    static std::string Ip(uint32_t address){std::ostringstream out;out<<ns3::Ipv4Address(address);return out.str();}
    static std::string Csv(const std::string& value){std::string out="\"";for(char c:value){if(c=='\"')out+='\"';out+=c;}return out+'\"';}
    static std::string Json(const std::string& value)
    {
        std::string out="\"";for(char c:value){if(c=='\"'||c=='\\')out+='\\';if(c=='\n')out+="\\n";else out+=c;}return out+'\"';
    }
    void WriteCounts(std::ostream& out,const NativeUdpCohortLedger::Counts& c) const
    {
        out<<"{\"all_source_creations\": "<<c.creations<<", \"native_socket_accepted\": "<<c.accepted
           <<", \"native_socket_rejected\": "<<c.rejected<<", \"acceptance_unknown\": "<<c.acceptanceUnknown
           <<", \"received_by_stop\": "<<c.received<<", \"on_time_observed\": "<<c.onTime<<", \"late_received_by_stop\": "<<c.late
           <<", \"not_received_by_stop\": "<<c.notReceived<<", \"complete_cohort_creations\": "<<c.completeCohort
           <<", \"complete_cohort_on_time\": "<<c.cohortOnTime<<", \"complete_cohort_late_received\": "<<c.cohortLate
           <<", \"complete_cohort_not_received\": "<<c.cohortNotReceived<<", \"complete_cohort_deadline_miss_pct\": ";
        if(m_ledger.Valid()&&c.completeCohort)out<<std::setprecision(17)<<100.0*(c.cohortLate+c.cohortNotReceived)/c.completeCohort;else out<<"null";
        out<<", \"whole_run_deadlines_strictly_before_stop\": "<<c.matureWhole<<", \"whole_run_matured_deadline_misses\": "<<c.matureWholeMisses
           <<", \"administrative_tail_creations\": "<<c.administrativeTail<<", \"tail_on_time_already_observed\": "<<c.tailOnTimeObserved
           <<", \"tail_unreceived_unresolved\": "<<c.tailUnresolved<<'}';
    }
    static void OnTx(NativeUdpCohortAudit* self,uint64_t id,ns3::Ptr<const ns3::Packet> packet,
                     const ns3::Address& from,const ns3::Address& to)
    {
        const auto& flow=self->m_ledger.Flows().at(id);
        uint16_t sourcePort=0;
        if(!ns3::InetSocketAddress::IsMatchingType(from)||!ns3::InetSocketAddress::IsMatchingType(to))
            self->m_ledger.Error("non_ipv4_native_source_endpoint");
        else
        {
            const auto src=ns3::InetSocketAddress::ConvertFrom(from),dst=ns3::InetSocketAddress::ConvertFrom(to);
            sourcePort=src.GetPort();
            if((src.GetIpv4().Get()!=0&&src.GetIpv4().Get()!=flow.sourceIp)||
               dst.GetIpv4().Get()!=flow.destinationIp||dst.GetPort()!=flow.destinationPort)
                self->m_ledger.Error("registered_source_or_remote_endpoint_mismatch");
        }
        ns3::SeqTsHeader header;
        const auto ordinal=self->m_ledger.Create(id,self->m_clients.at(id)->GetTotalTx(),sourcePort,
            ns3::Simulator::Now().GetNanoSeconds(),packet->GetSize()+header.GetSerializedSize());
        if(self->m_creationObserver)self->m_creationObserver(flow,self->m_ledger.Attempts().at(ordinal-1));
    }
    static void OnRx(NativeUdpCohortAudit* self,uint64_t server,ns3::Ptr<const ns3::Packet> packet,
                     const ns3::Address& from,const ns3::Address& local)
    {
        ns3::SeqTsHeader header;
        if(packet->GetSize()<header.GetSerializedSize()||!ns3::InetSocketAddress::IsMatchingType(from)||!ns3::InetSocketAddress::IsMatchingType(local))
        {self->m_ledger.Error("malformed_or_non_ipv4_native_receive");return;}
        packet->PeekHeader(header); // Original native server removes it AFTER this callback.
        const auto src=ns3::InetSocketAddress::ConvertFrom(from),dst=ns3::InetSocketAddress::ConvertFrom(local);
        self->m_ledger.Receive(server,src.GetIpv4().Get(),src.GetPort(),dst.GetIpv4().Get(),dst.GetPort(),
                              header.GetSeq(),header.GetTs().GetNanoSeconds(),ns3::Simulator::Now().GetNanoSeconds());
        if(self->m_receptionObserver)self->m_receptionObserver(self->m_ledger.Receptions().back());
    }
    CreationObserver m_creationObserver;ReceptionObserver m_receptionObserver;
    NativeUdpCohortLedger m_ledger;
    std::map<uint64_t,ns3::Ptr<ns3::UdpClient>> m_clients;
    std::map<ns3::UdpClient*,uint64_t> m_clientIds;
    std::map<ns3::UdpServer*,uint64_t> m_servers;
};
} // namespace sweetspot
#endif
