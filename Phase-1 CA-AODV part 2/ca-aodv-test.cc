#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/wifi-module.h"
#include "ns3/applications-module.h"
#include "ns3/ca-aodv-helper.h"
#include "ns3/flow-monitor-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("CaAodvTest");

int main(int argc, char *argv[])
{
    // Seed for Reproducibility
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);

    double simulationTime = 20.0;
    
    // Create Nodes
    NodeContainer nodes;
    nodes.Create(7); 

    // Setup Wifi
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211a);
    
    YansWifiPhyHelper wifiPhy;
    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    wifiPhy.SetChannel(wifiChannel.Create());

    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac");

    NetDeviceContainer devices = wifi.Install(wifiPhy, wifiMac, nodes);

    // Setup Mobility (Bottleneck Bridge)
    MobilityHelper mobility;
    Ptr<ListPositionAllocator> pos = CreateObject<ListPositionAllocator>();
    
    // Trap Path
    pos->Add(Vector(0.0, 50.0, 0.0));   // 0
    pos->Add(Vector(100.0, 50.0, 0.0)); // 1
    pos->Add(Vector(50.0, 50.0, 0.0));  // 2
    
    // Escape Path
    pos->Add(Vector(25.0, 20.0, 0.0));  // 3
    pos->Add(Vector(50.0, 10.0, 0.0));  // 4
    pos->Add(Vector(75.0, 20.0, 0.0));  // 5
    
    // Noise Source
    pos->Add(Vector(50.0, 0.0, 0.0));   // 6
    
    mobility.SetPositionAllocator(pos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    //  Routing (CA-AODV)
    CaAodvHelper caAodv; // <--- The Difference
    InternetStackHelper stack;
    stack.SetRoutingHelper(caAodv);
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(devices);

    // Traffic Generation (Exact copy of Baseline)
    uint16_t port = 9;

    // NOISE
    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port));
    ApplicationContainer sinkApp = sinkHelper.Install(nodes.Get(2));
    sinkApp.Start(Seconds(0.0));
    sinkApp.Stop(Seconds(simulationTime));

    OnOffHelper noise("ns3::UdpSocketFactory", InetSocketAddress(interfaces.GetAddress(2), port));
    noise.SetAttribute("DataRate", DataRateValue(DataRate("50Mbps"))); 
    noise.SetAttribute("PacketSize", UintegerValue(1024));
    ApplicationContainer noiseApp = noise.Install(nodes.Get(6));
    noiseApp.Start(Seconds(1.0));
    noiseApp.Stop(Seconds(simulationTime));

    // TEST FLOW
    PacketSinkHelper testSinkHelper("ns3::UdpSocketFactory", InetSocketAddress(Ipv4Address::GetAny(), port+1));
    ApplicationContainer testSinkApp = testSinkHelper.Install(nodes.Get(1));
    testSinkApp.Start(Seconds(0.0));
    testSinkApp.Stop(Seconds(simulationTime));

    OnOffHelper testFlow("ns3::UdpSocketFactory", InetSocketAddress(interfaces.GetAddress(1), port+1));
    testFlow.SetAttribute("DataRate", DataRateValue(DataRate("500kbps")));
    testFlow.SetAttribute("PacketSize", UintegerValue(1024));
    ApplicationContainer testApp = testFlow.Install(nodes.Get(0));
    testApp.Start(Seconds(5.0));
    testApp.Stop(Seconds(simulationTime));

    // Monitor
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    NS_LOG_INFO("Running CA-AODV Test...");
    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    // Output
    monitor->CheckForLostPackets();
    monitor->SerializeToXmlFile("ca-aodv-results.xml", true, true);
    
    Simulator::Destroy();
    return 0;
}