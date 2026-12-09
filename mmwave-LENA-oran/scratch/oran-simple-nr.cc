// SPDX-License-Identifier: GPL-2.0-only
//
// Cenário O-RAN simples, adaptado do exemplo cttc-3gpp-channel-nums (5G-LENA)
// e da configuração E2 do opl_nr_mimo_demo (ns-O-RAN-flexric).
//
// Topologia:
//
//   UE1 ))                                 Near-RT RIC (FlexRIC) <-E42-> xApp
//         ((  gNB (nó E2) ---- NGC/PGW ---- remote host
//   UE2 ))         |                                (gera tráfego UDP DL)
//                  +---- E2 (SCTP :36421) ---> Near-RT RIC
//
// O gNB é o nó E2: envia indicações KPM ao Near-RT RIC e aceita controle RC.
// O RIC e o xApp rodam fora do ns-3.
//
// Execução (dentro de mmwave-LENA-oran):
//   com RIC:  ./ns3 run "oran-simple-nr --e2TermIp=127.0.0.1"
//   sem RIC:  ./ns3 run "oran-simple-nr --e2nrEnabled=0"

#include "ns3/antenna-module.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-apps-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/nr-module.h"
#include "ns3/point-to-point-module.h"

#include <sys/time.h>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("OranSimpleNr");

// Parâmetros E2 lidos como GlobalValue, como nos cenários do projeto.
static GlobalValue g_e2TermIp("e2TermIp",
                              "IP da terminação E2 do Near-RT RIC",
                              StringValue("127.0.0.1"),
                              MakeStringChecker());
static GlobalValue g_e2nrEnabled("e2nrEnabled",
                                 "Se verdadeiro, o gNB se conecta ao RIC e envia relatórios E2",
                                 BooleanValue(true),
                                 MakeBooleanChecker());

// O gNB usa o FlowMonitor para calcular o throughput reportado no KPM.
static void
SetFlowMonitorOnGnbs(Ptr<FlowMonitor> monitor, Ptr<Ipv4FlowClassifier> classifier)
{
    for (auto it = NodeList::Begin(); it != NodeList::End(); ++it)
    {
        for (uint32_t j = 0; j < (*it)->GetNDevices(); ++j)
        {
            Ptr<NrGnbNetDevice> gnb = (*it)->GetDevice(j)->GetObject<NrGnbNetDevice>();
            if (gnb)
            {
                gnb->SetFlowMonitor(monitor);
                gnb->SetIpv4FlowClassifier(classifier);
            }
        }
    }
}

static void
PrintUeState(Ptr<Node> node)
{
    for (uint32_t j = 0; j < node->GetNDevices(); ++j)
    {
        Ptr<NrUeNetDevice> ue = node->GetDevice(j)->GetObject<NrUeNetDevice>();
        if (ue)
        {
            Vector pos = node->GetObject<MobilityModel>()->GetPosition();
            NS_LOG_UNCOND(Simulator::Now().GetSeconds() << "s: UE IMSI " << ue->GetImsi()
                                                        << " em " << pos << ", célula "
                                                        << ue->GetCellId());
        }
    }
}

int
main(int argc, char* argv[])
{
    // Rede
    uint16_t numerology = 1;
    double centralFrequency = 3.5e9;
    double bandwidth = 20e6;
    double txPowerGnb = 30; // dBm
    double gnbUeDistance = 50; // m

    // Tráfego UDP (downlink, remote host -> UEs)
    uint32_t udpPacketSize = 1000;
    double lambda = 1000; // pacotes por segundo, por UE
    Time udpAppStartTime = MilliSeconds(400);
    Time simTime = Seconds(10);

    // E2
    double kpmFunctionId = 2;
    double rcFunctionId = 3;
    double indicationPeriodicity = 0.1; // s

    CommandLine cmd(__FILE__);
    cmd.AddValue("numerology", "Numerologia NR", numerology);
    cmd.AddValue("frequency", "Frequência central (Hz)", centralFrequency);
    cmd.AddValue("bandwidth", "Largura de banda (Hz)", bandwidth);
    cmd.AddValue("txPowerGnb", "Potência de transmissão do gNB (dBm)", txPowerGnb);
    cmd.AddValue("gnbUeDistance", "Distância gNB-UE (m)", gnbUeDistance);
    cmd.AddValue("udpPacketSize", "Tamanho do pacote UDP (bytes)", udpPacketSize);
    cmd.AddValue("lambda", "Pacotes UDP por segundo, por UE", lambda);
    cmd.AddValue("simTime", "Tempo de simulação", simTime);
    cmd.AddValue("KPM_E2functionID", "Function ID do KPM", kpmFunctionId);
    cmd.AddValue("RC_E2functionID", "Function ID do RC", rcFunctionId);
    cmd.AddValue("indicationPeriodicity", "Periodicidade das indicações E2 (s)",
                 indicationPeriodicity);
    cmd.Parse(argc, argv);

    StringValue e2TermIp;
    BooleanValue e2nrEnabled;
    GlobalValue::GetValueByName("e2TermIp", e2TermIp);
    GlobalValue::GetValueByName("e2nrEnabled", e2nrEnabled);

    struct timeval now{};
    gettimeofday(&now, nullptr);
    uint64_t simId = now.tv_sec * 1000 + now.tv_usec / 1000;

    Config::SetDefault("ns3::NrHelper::E2TermIp", e2TermIp);
    Config::SetDefault("ns3::NrHelper::E2ModeNr", e2nrEnabled);
    Config::SetDefault("ns3::NrGnbNetDevice::KPM_E2functionID", DoubleValue(kpmFunctionId));
    Config::SetDefault("ns3::NrGnbNetDevice::RC_E2functionID", DoubleValue(rcFunctionId));
    Config::SetDefault("ns3::NrGnbNetDevice::sim_id", UintegerValue(simId));
    Config::SetDefault("ns3::NrGnbNetDevice::report_to_db", BooleanValue(false));
    Config::SetDefault("ns3::NrRlcUm::MaxTxBufferSize", UintegerValue(999999999));

    NS_LOG_UNCOND("E2 " << (e2nrEnabled.Get() ? "ativo, RIC em " + e2TermIp.Get() : "desativado"));

    // Nós: 1 gNB e 2 UEs, como no exemplo cttc-3gpp-channel-nums
    NodeContainer gnbNodes;
    gnbNodes.Create(1);
    NodeContainer ueNodes;
    ueNodes.Create(2);

    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    Ptr<ListPositionAllocator> pos = CreateObject<ListPositionAllocator>();
    pos->Add(Vector(0.0, 0.0, 10.0));                   // gNB
    pos->Add(Vector(gnbUeDistance, 0.0, 1.5));          // UE1
    pos->Add(Vector(0.0, gnbUeDistance, 1.5));          // UE2
    mobility.SetPositionAllocator(pos);
    mobility.Install(gnbNodes);
    mobility.Install(ueNodes);

    // Helpers NR e núcleo (NGC)
    Ptr<NrPointToPointEpcHelper> epcHelper = CreateObject<NrPointToPointEpcHelper>();
    Ptr<IdealBeamformingHelper> bfHelper = CreateObject<IdealBeamformingHelper>();
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetBeamformingHelper(bfHelper);
    nrHelper->SetEpcHelper(epcHelper);
    epcHelper->SetAttribute("S1uLinkDelay", TimeValue(MilliSeconds(0)));

    // Espectro: uma banda, uma portadora, uma BWP
    CcBwpCreator ccBwpCreator;
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequency,
                                                   bandwidth,
                                                   1,
                                                   BandwidthPartInfo::UMi_StreetCanyon_LoS);
    OperationBandInfo band = ccBwpCreator.CreateOperationBandContiguousCc(bandConf);

    nrHelper->SetPathlossAttribute("ShadowingEnabled", BooleanValue(false));
    nrHelper->SetDlErrorModel("ns3::NrEesmIrT1");
    nrHelper->SetUlErrorModel("ns3::NrEesmIrT1");
    nrHelper->SetGnbDlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetGnbUlAmcAttribute("AmcModel", EnumValue(NrAmc::ErrorModel));
    nrHelper->SetSchedulerTypeId(TypeId::LookupByName("ns3::NrMacSchedulerTdmaRR"));
    bfHelper->SetAttribute("BeamformingMethod",
                           TypeIdValue(TypeId::LookupByName("ns3::DirectPathBeamforming")));

    NrHelper::AntennaParams apGnb;
    apGnb.antennaElem = "ns3::ThreeGppAntennaModel";
    apGnb.nAntRows = 4;
    apGnb.nAntCols = 8;
    NrHelper::AntennaParams apUe;
    apUe.antennaElem = "ns3::IsotropicAntennaModel";
    apUe.nAntRows = 2;
    apUe.nAntCols = 4;
    nrHelper->SetupGnbAntennas(apGnb);
    nrHelper->SetupUeAntennas(apUe);

    nrHelper->SetGnbPhyAttribute("Numerology", UintegerValue(numerology));
    nrHelper->SetGnbPhyAttribute("TxPower", DoubleValue(txPowerGnb));
    nrHelper->SetGnbBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(0));
    nrHelper->SetUeBwpManagerAlgorithmAttribute("NGBR_LOW_LAT_EMBB", UintegerValue(0));

    nrHelper->InitializeOperationBand(&band);
    BandwidthPartInfoPtrVector allBwps = CcBwpCreator::GetAllBwps({band});

    NetDeviceContainer gnbDevs = nrHelper->InstallGnbDevice(gnbNodes, allBwps);
    NetDeviceContainer ueDevs = nrHelper->InstallUeDevice(ueNodes, allBwps);

    int64_t stream = 1;
    stream += nrHelper->AssignStreams(gnbDevs, stream);
    stream += nrHelper->AssignStreams(ueDevs, stream);

    for (auto it = gnbDevs.Begin(); it != gnbDevs.End(); ++it)
    {
        DynamicCast<NrGnbNetDevice>(*it)->UpdateConfig();
    }
    for (auto it = ueDevs.Begin(); it != ueDevs.End(); ++it)
    {
        DynamicCast<NrUeNetDevice>(*it)->UpdateConfig();
    }

    // Remote host ligado ao PGW
    Ptr<Node> pgw = epcHelper->GetPgwNode();
    NodeContainer remoteHostContainer;
    remoteHostContainer.Create(1);
    Ptr<Node> remoteHost = remoteHostContainer.Get(0);
    InternetStackHelper internet;
    internet.Install(remoteHostContainer);

    PointToPointHelper p2ph;
    p2ph.SetDeviceAttribute("DataRate", DataRateValue(DataRate("100Gb/s")));
    p2ph.SetDeviceAttribute("Mtu", UintegerValue(2500));
    p2ph.SetChannelAttribute("Delay", TimeValue(MilliSeconds(10)));
    NetDeviceContainer internetDevs = p2ph.Install(pgw, remoteHost);

    Ipv4AddressHelper ipv4h;
    ipv4h.SetBase("1.0.0.0", "255.0.0.0");
    ipv4h.Assign(internetDevs);
    Ipv4StaticRoutingHelper routing;
    routing.GetStaticRouting(remoteHost->GetObject<Ipv4>())
        ->AddNetworkRouteTo(Ipv4Address("7.0.0.0"), Ipv4Mask("255.0.0.0"), 1);

    internet.Install(ueNodes);
    Ipv4InterfaceContainer ueIps = epcHelper->AssignUeIpv4Address(ueDevs);
    for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
    {
        routing.GetStaticRouting(ueNodes.Get(i)->GetObject<Ipv4>())
            ->SetDefaultRoute(epcHelper->GetUeDefaultGatewayAddress(), 1);
        nrHelper->AttachToGnb(ueDevs.Get(i), gnbDevs.Get(0));
    }

    // Tráfego UDP DL: remote host -> cada UE
    uint16_t dlPort = 1234;
    ApplicationContainer serverApps;
    ApplicationContainer clientApps;
    UdpServerHelper sink(dlPort);
    serverApps.Add(sink.Install(ueNodes));

    UdpClientHelper client;
    client.SetAttribute("RemotePort", UintegerValue(dlPort));
    client.SetAttribute("MaxPackets", UintegerValue(0xFFFFFFFF));
    client.SetAttribute("PacketSize", UintegerValue(udpPacketSize));
    client.SetAttribute("Interval", TimeValue(Seconds(1.0 / lambda)));

    NrEpsBearer bearer(NrEpsBearer::NGBR_LOW_LAT_EMBB);
    Ptr<NrEpcTft> tft = Create<NrEpcTft>();
    NrEpcTft::PacketFilter dlFilter;
    dlFilter.localPortStart = dlPort;
    dlFilter.localPortEnd = dlPort;
    tft->Add(dlFilter);

    for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
    {
        client.SetAttribute("RemoteAddress", AddressValue(ueIps.GetAddress(i)));
        clientApps.Add(client.Install(remoteHost));
        nrHelper->ActivateDedicatedEpsBearer(ueDevs.Get(i), bearer, tft);
    }

    serverApps.Start(udpAppStartTime);
    clientApps.Start(udpAppStartTime);
    serverApps.Stop(simTime);
    clientApps.Stop(simTime);

    nrHelper->EnableTraces();

    // O relatório KPM do gNB lê o PDCP por este calculador; sem ele dá ponteiro nulo
    Ptr<NrBearerStatsCalculator> pdcpStats = nrHelper->GetPdcpStatsCalculator();
    pdcpStats->SetStartTime(Seconds(0.0));
    for (uint32_t i = 0; i < gnbDevs.GetN(); ++i)
    {
        gnbDevs.Get(i)->SetAttribute("E2PdcpCalculator", PointerValue(pdcpStats));
    }

    // FlowMonitor: resultado final e throughput usado pelo gNB no KPM
    FlowMonitorHelper flowmonHelper;
    Ptr<FlowMonitor> monitor = flowmonHelper.InstallAll();
    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowmonHelper.GetClassifier());
    Simulator::Schedule(MilliSeconds(0), &SetFlowMonitorOnGnbs, monitor, classifier);

    for (double t = 1.0; t < simTime.GetSeconds(); t += 1.0)
    {
        for (uint32_t i = 0; i < ueNodes.GetN(); ++i)
        {
            Simulator::Schedule(Seconds(t), &PrintUeState, ueNodes.Get(i));
        }
    }

    Simulator::Stop(simTime);
    Simulator::Run();

    // Resultado por fluxo
    monitor->CheckForLostPackets();
    double duration = (simTime - udpAppStartTime).GetSeconds();
    for (const auto& [id, s] : monitor->GetFlowStats())
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(id);
        double thr = s.rxBytes * 8.0 / duration / 1e6;
        double delay = s.rxPackets ? 1000 * s.delaySum.GetSeconds() / s.rxPackets : 0;
        std::cout << "Fluxo " << id << " " << t.sourceAddress << " -> " << t.destinationAddress
                  << ": tx " << s.txPackets << ", rx " << s.rxPackets << ", " << thr
                  << " Mbps, atraso " << delay << " ms" << std::endl;
    }

    Simulator::Destroy();
    return 0;
}

