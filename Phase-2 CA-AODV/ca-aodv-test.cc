#include "ns3/aodv-helper.h"
#include "ns3/applications-module.h"
#include "ns3/ca-aodv-helper.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-helper.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/wifi-module.h"
#include "ns3/yans-wifi-helper.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("CaAodvTest");

int main(int argc, char *argv[])
{
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    // Enable Logs for your protocol
    LogComponentEnable("CaAodvRoutingProtocol", LOG_LEVEL_INFO);

    double simulationTime = 20.0;
    int numNodes = 9;
    
    std::string hotspotRate = "2000kbps"; 
    std::string testRate = "50kbps";
    uint16_t port = 9;

    NodeContainer nodes;
    nodes.Create(numNodes);

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211a);
    YansWifiPhyHelper wifiPhy;
    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    wifiPhy.SetChannel(wifiChannel.Create());
    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(wifiPhy, wifiMac, nodes);

    // MOBILITY: Parallel Chains
    MobilityHelper mobility;
    Ptr<ListPositionAllocator> pos = CreateObject<ListPositionAllocator>();
    
    pos->Add(Vector(0, 50, 0));   // 0: Src
    pos->Add(Vector(100, 50, 0)); // 1: Dst
    
    // Path A (Short, Jammed)
    pos->Add(Vector(30, 50, 0));  // 2: Bottleneck
    pos->Add(Vector(70, 50, 0));  // 3
    
    // Path B (Long, Clean)
    pos->Add(Vector(20, 20, 0));  // 4
    pos->Add(Vector(40, 10, 0));  // 5
    pos->Add(Vector(60, 10, 0));  // 6
    pos->Add(Vector(80, 20, 0));  // 7
    
    // Noise Source
    pos->Add(Vector(30, 60, 0));  // 8
    
    mobility.SetPositionAllocator(pos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    // ROUTING: CA-AODV
    CaAodvHelper caAodv;
    InternetStackHelper stack;
    stack.SetRoutingHelper(caAodv);
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer ifs = address.Assign(devices);

    // TRAFFIC
    // Noise (8->2)
    OnOffHelper noise("ns3::UdpSocketFactory", InetSocketAddress(ifs.GetAddress(2), port));
    noise.SetAttribute("DataRate", DataRateValue(DataRate(hotspotRate)));
    noise.SetAttribute("PacketSize", UintegerValue(1024));
    ApplicationContainer noiseApp = noise.Install(nodes.Get(8));
    noiseApp.Start(Seconds(1.0));
    noiseApp.Stop(Seconds(simulationTime));
    PacketSinkHelper sink("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
    sink.Install(nodes.Get(2)).Start(Seconds(0.0));

    // Test Flow (0->1)
    OnOffHelper test("ns3::UdpSocketFactory", InetSocketAddress(ifs.GetAddress(1), port+1));
    test.SetAttribute("DataRate", DataRateValue(DataRate(testRate)));
    test.SetAttribute("PacketSize", UintegerValue(512));
    ApplicationContainer testApp = test.Install(nodes.Get(0));
    testApp.Start(Seconds(4.0));
    testApp.Stop(Seconds(simulationTime));
    PacketSinkHelper testSink("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port+1));
    testSink.Install(nodes.Get(1)).Start(Seconds(0.0));

    // Monitor
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    monitor->CheckForLostPackets();
    monitor->SerializeToXmlFile("ca-aodv-results.xml", true, true);
    Simulator::Destroy();
    return 0;
}