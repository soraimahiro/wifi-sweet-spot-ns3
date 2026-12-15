// Included in the scenario's anonymous namespace. No controller can read this schedule.
static int32_t phaseUs=-1;
class SpurtSource : public Application {
    Ptr<Socket> sock;
    TracedCallback<Ptr<const Packet>,const Address&,const Address&,const SeqTsSizeHeader&> trace;
    uint32_t seq=0;
    void Send(){
        Address from,to;
        sock->GetSockName(from);
        sock->GetPeerName(to);
        SeqTsSizeHeader h;
        h.SetSeq(seq++);
        h.SetSize(160);
        auto packet=Create<Packet>(160-h.GetSerializedSize());
        trace(packet,from,to,h);
        packet->AddHeader(h);
        sock->Send(packet);
    }
    void StartApplication() override {
        sock=Socket::CreateSocket(GetNode(),UdpSocketFactory::GetTypeId());
        if(sock->Bind()<0 || sock->Connect(InetSocketAddress(ip,port))<0)
            throw std::runtime_error("voice socket");
        sock->SetIpTos(tos);
        auto talk=CreateObject<UniformRandomVariable>();
        auto pause=CreateObject<UniformRandomVariable>();
        auto offset=CreateObject<UniformRandomVariable>();
        talk->SetStream(2000000+4*port);
        pause->SetStream(2000001+4*port);
        offset->SetStream(2000002+4*port);
        auto t=Simulator::Now()+MilliSeconds(20);
        while(t<end){
            auto count=talk->GetInteger(13,80);
            for(unsigned j=0;j<count && t<end;j++,t+=MilliSeconds(20)){
                auto delta=int64_t(offset->GetInteger(0,6000))-3000;
                auto when=t+MicroSeconds(delta*phaseUs/3000);
                // Same nominal attempts in both profiles, including at the boundary.
                if(t+MilliSeconds(3)<end)
                    Simulator::Schedule(when-Simulator::Now(),&SpurtSource::Send,this);
            }
            t+=MilliSeconds(pause->GetInteger(60,650));
        }
    }
    void StopApplication() override { if(sock) sock->Close(); }
public:
    Ipv4Address ip;
    uint16_t port;
    uint8_t tos;
    Time end;
    static TypeId GetTypeId(){
        static auto id=TypeId("ns3::SpurtSource").SetParent<Application>()
            .AddConstructor<SpurtSource>().AddTraceSource("TxWithSeqTsSize","Voice attempt",
             MakeTraceSourceAccessor(&SpurtSource::trace),"ns3::PacketSink::SeqTsSizeCallback");
        return id;
    }
};
