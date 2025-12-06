#include "ns3/aodv-helper.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-helper.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/wifi-module.h"
#include "ns3/yans-wifi-helper.h"

//
//
// Topology:
//  - 25 nodes in a 5x5 grid (static).
//  - Standard 802.11a Wi-Fi.
//  - Standard AODV routing.
//
// Hotspot Traffic (STRONG BOTTLENECK):
//  - 8 nodes (0, 1, 4, 5, 19, 20, 23, 24) send HEAVY traffic to Node 12.
//  - Each sends 2 Mbps (total ~16 Mbps) to create congestion.
//
// Test Flow:
//  - Node 6 (left-side)
//  - Sends a data flow to Node 18 (right-side).
//
// Expected Result:
//  - AODV will route the Test Flow 6->...->12->...->18 (shortest path).
//  - This path goes through the CONGESTED hotspot.
//  - This will cause SIGNIFICANT latency and packet loss for the Test Flow.
//  
//

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("CA-AODV-Baseline");

int
main(int argc, char* argv[])
{
    // RNG for reproducibility between runs
    RngSeedManager::SetSeed(1);
    RngSeedManager::SetRun(1);
    // Enable logging for debugging
    LogComponentEnable("OnOffApplication", LOG_LEVEL_INFO);
    LogComponentEnable("PacketSink", LOG_LEVEL_INFO);

    // Configuration
    double simulationTime = 30.0; // seconds
    int numNodes = 25;
    std::string dataRate = "2000kbps";     // Data rate for traffic (2 Mbps per client - INCREASED)
    std::string phyRate = "DcaRate54Mbps"; // Wi-Fi phy rate

    // Create Nodes
    NodeContainer nodes;
    nodes.Create(numNodes);

    // Create Wi-Fi Channels and Devices
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211a);

    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetPcapDataLinkType(YansWifiPhyHelper::DLT_IEEE802_11_RADIO);

    YansWifiChannelHelper wifiChannel;
    wifiChannel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    wifiChannel.AddPropagationLoss("ns3::FriisPropagationLossModel");

    wifiPhy.SetChannel(wifiChannel.Create());

    // Use a basic Wi-Fi MAC layer (no QoS)
    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(wifiPhy, wifiMac, nodes);

    // Install Mobility (Static Grid)
    MobilityHelper mobility;
    mobility.SetPositionAllocator("ns3::GridPositionAllocator",
                                  "MinX",
                                  DoubleValue(0.0),
                                  "MinY",
                                  DoubleValue(0.0),
                                  "DeltaX",
                                  DoubleValue(100.0), // 100 meters apart
                                  "DeltaY",
                                  DoubleValue(100.0),
                                  "GridWidth",
                                  UintegerValue(5),
                                  "LayoutType",
                                  StringValue("RowFirst"));
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    // Install Internet Stack (with AODV)
    AodvHelper aodv;
    InternetStackHelper stack;
    stack.SetRoutingHelper(aodv);
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(devices);

    // Install FlowMonitor AFTER IP assignment
    Ptr<FlowMonitor> flowMonitor;
    FlowMonitorHelper flowMonHelper;
    flowMonitor = flowMonHelper.InstallAll();

    // Install Applications (Traffic)
    uint16_t port = 9; // Port for all apps

    // Hotspot Server (Node 12, the center) 
    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory",
                                InetSocketAddress(Ipv4Address::GetAny(), port));
    ApplicationContainer sinkApp = sinkHelper.Install(nodes.Get(12));
    sinkApp.Start(Seconds(1.0));
    sinkApp.Stop(Seconds(simulationTime));

    // Hotspot Clients (8 nodes around the center) 
    // These 8 nodes send HEAVY traffic to Node 12, creating a strong bottleneck
    // Nodes: 0, 1, 4, 5, 19, 20, 23, 24 (surrounding nodes + corners)
    Ipv4Address serverAddress = interfaces.GetAddress(12);
    OnOffHelper onOffHelper("ns3::UdpSocketFactory", InetSocketAddress(serverAddress, port));
    onOffHelper.SetAttribute("OnTime", StringValue("ns3::ConstantRandomVariable[Constant=1]"));
    onOffHelper.SetAttribute("OffTime", StringValue("ns3::ConstantRandomVariable[Constant=0]"));
    onOffHelper.SetAttribute("DataRate", DataRateValue(DataRate(dataRate)));
    onOffHelper.SetAttribute("PacketSize", UintegerValue(1024));

    ApplicationContainer clientApps;
    clientApps.Add(onOffHelper.Install(nodes.Get(0)));  // Top-left corner
    clientApps.Add(onOffHelper.Install(nodes.Get(1)));  // Top-left area
    clientApps.Add(onOffHelper.Install(nodes.Get(4)));  // Top-right corner
    clientApps.Add(onOffHelper.Install(nodes.Get(5)));  // Top-right area
    clientApps.Add(onOffHelper.Install(nodes.Get(19))); // Bottom-left area
    clientApps.Add(onOffHelper.Install(nodes.Get(20))); // Bottom-left corner
    clientApps.Add(onOffHelper.Install(nodes.Get(23))); // Bottom-right area
    clientApps.Add(onOffHelper.Install(nodes.Get(24))); // Bottom-right corner
    clientApps.Start(Seconds(2.0));
    clientApps.Stop(Seconds(simulationTime));

    // Test Flow Server (Node 18, right-side) 
    PacketSinkHelper testSinkHelper("ns3::UdpSocketFactory",
                                    InetSocketAddress(Ipv4Address::GetAny(), port));
    ApplicationContainer testSinkApp = testSinkHelper.Install(nodes.Get(18));
    testSinkApp.Start(Seconds(1.0));
    testSinkApp.Stop(Seconds(simulationTime));

    // Test Flow Client (Node 6, left-side) 
    Ipv4Address testServerAddress = interfaces.GetAddress(18);
    OnOffHelper testClientHelper("ns3::UdpSocketFactory",
                                 InetSocketAddress(testServerAddress, port));
    testClientHelper.SetAttribute("OnTime", StringValue("ns3::ConstantRandomVariable[Constant=1]"));
    testClientHelper.SetAttribute("OffTime",
                                  StringValue("ns3::ConstantRandomVariable[Constant=0]"));
    testClientHelper.SetAttribute("DataRate",
                                  DataRateValue(DataRate("100kbps"))); // Lighter traffic
    testClientHelper.SetAttribute("PacketSize", UintegerValue(1024));

    ApplicationContainer testClientApp = testClientHelper.Install(nodes.Get(6));
    testClientApp.Start(Seconds(5.0)); // Start this later
    testClientApp.Stop(Seconds(simulationTime - 5.0));

    // Run Simulation
    NS_LOG_INFO("Starting simulation...");
    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    // Post-Processing (Get Results)
    flowMonitor->CheckForLostPackets();

    std::string xmlOutput = "baseline-results.xml";
    flowMonitor->SerializeToXmlFile(xmlOutput, true, true);

    NS_LOG_INFO("Simulation finished. Results in " << xmlOutput);
    Simulator::Destroy();
    return 0;
}