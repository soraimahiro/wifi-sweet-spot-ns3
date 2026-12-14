#ifndef SWEETSPOT_NATIVE_TCP_ENDPOINTS_H
#define SWEETSPOT_NATIVE_TCP_ENDPOINTS_H
#include "ns3/node.h"
#include "ns3/packet-sink.h"
#include "ns3/inet-socket-address.h"
#include "ns3/tcp-socket-factory.h"
#include <fstream>
#include <iomanip>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>
namespace sweetspot {
struct NativeTcpEndpoint {ns3::Ptr<ns3::Node> source,receiver;uint16_t port;const char* direction;};
// Existing sinks are read AFTER Run. No events, applications, packets or traces
// are added. Source apps must start at start; counters must have no earlier data.
inline void WriteNativeTcpEndpoints(const std::string& prefix,ns3::Time start,ns3::Time stop,const std::vector<NativeTcpEndpoint>& endpoints){
 if(stop<=start)throw std::invalid_argument("invalid native TCP observation window");
 std::ofstream out(prefix+"_native_tcp_endpoints.csv");if(!out)throw std::runtime_error("native TCP endpoint output unavailable");
 out<<"source_node,receiver_node,destination_port,direction,app_bytes,start_ns,stop_ns,app_mbps,semantics\n"<<std::setprecision(17);
 std::set<std::tuple<uint32_t,uint16_t>> registered;
 for(const auto& e:endpoints){
  if(!registered.emplace(e.receiver->GetId(),e.port).second)throw std::invalid_argument("duplicate native TCP receiver/port");
  uint32_t count=0;uint64_t bytes=0;
  for(uint32_t i=0;i<e.receiver->GetNApplications();++i){auto sink=ns3::DynamicCast<ns3::PacketSink>(e.receiver->GetApplication(i));if(!sink)continue;
   ns3::AddressValue local;sink->GetAttribute("Local",local);
   if(!ns3::InetSocketAddress::IsMatchingType(local.Get())||ns3::InetSocketAddress::ConvertFrom(local.Get()).GetPort()!=e.port)continue;
   ns3::TypeIdValue protocol;sink->GetAttribute("Protocol",protocol);
   if(protocol.Get()!=ns3::TcpSocketFactory::GetTypeId())throw std::runtime_error("registered sink is not TCP");
   ++count;bytes+=sink->GetTotalRx();
  }
  if(count!=1)throw std::runtime_error("native TCP endpoint registration mismatch");
  out<<e.source->GetId()<<','<<e.receiver->GetId()<<','<<e.port<<','<<e.direction<<','<<bytes<<','<<start.GetNanoSeconds()<<','<<stop.GetNanoSeconds()<<','<<double(bytes)*8/(stop-start).GetSeconds()/1e6<<",whole_native_run_app_bytes_no_warmup_or_added_drain\n";
 }
 if(!out)throw std::runtime_error("native TCP endpoint output failed");
}
}
#endif
