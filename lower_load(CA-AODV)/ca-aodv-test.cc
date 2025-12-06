#include "ns3/aodv-helper.h"
#include "ns3/applications-module.h"
#include "ns3/ca-aodv-helper.h"
#include "ns3/ca-aodv-routing-protocol.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-helper.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/wifi-module.h"
#include "ns3/yans-wifi-helper.h"


//
// Topology:
//  - 25 nodes in a 5x5 grid (static).
//  - Standard 802.11a Wi-Fi.
//  - Congestion-Aware AODV routing instead of standard AODV.
//
// Hotspot Traffic (STRONG BOTTLENECK):
//  - 8 nodes (0, 1, 4, 5, 19, 20, 23, 24) send HEAVY traffic to Node 12.
//  - Each sends 2 Mbps (total ~16 Mbps) to create congestion.
//
// Test Flow:
//  - Node 6 (left-side)
//  - Sends a data flow to Node 18 (right-side).
//
// Expected Result (CA-AODV vs Standard AODV):
//  - Standard AODV: Routes through congested hotspot
//  - CA-AODV: Should AVOID congested hotspot, finding longer but less congested paths
//  - Expected Improvement: Higher PDR and lower latency due to congestion-aware routing
//
//

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("CA-AODV-Test");

int
main(int argc, char* argv[])
{
    // RNG for reproducibility - use SAME seed as baseline for fair comparison
    // We want to compare random network variations
    RngSeedManager::SetSeed(1); // SAME seed as baseline for fair comparison
    RngSeedManager::SetRun(1);
    // Enable logging for debugging
    LogComponentEnable("OnOffApplication", LOG_LEVEL_INFO);
    LogComponentEnable("PacketSink", LOG_LEVEL_INFO);
    LogComponentEnable("CaAodvRoutingProtocol", LOG_LEVEL_INFO);

    // Configuration
    double simulationTime = 30.0; // seconds
    int numNodes = 25;
    std::string dataRate = "2000kbps";     // Data rate for traffic (2 Mbps per client)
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

    // Install Mobility for Static Grid Construction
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

    // Install Internet Stack (with CA-AODV)
    // Use the new CaAodvHelper so routing installed is the CA-AODV implementation
    CaAodvHelper caAodv;
    InternetStackHelper stack;
    stack.SetRoutingHelper(caAodv);
    stack.Install(nodes);

    // Set per-node congestion levels
    // We are setting high congestion at the hotspot nodes so that pathCongestion is meaningful
    std::vector<int> hotspot = {0, 1, 4, 5, 19, 20, 23, 24};
    for (uint32_t i = 0; i < nodes.GetN(); ++i)
    {
        Ptr<Node> node = nodes.Get(i);
        Ptr<Ipv4> ipv4 = node->GetObject<Ipv4>();
        if (!ipv4)
            continue;
        Ptr<Ipv4RoutingProtocol> proto = ipv4->GetRoutingProtocol();
        Ptr<aodv::CaAodvRoutingProtocol> ca = DynamicCast<aodv::CaAodvRoutingProtocol>(proto);
        if (!ca)
        {
            Ptr<Ipv4ListRouting> list = DynamicCast<Ipv4ListRouting>(proto);
            if (list)
            {
                int16_t pr;
                for (uint32_t k = 0; k < list->GetNRoutingProtocols(); ++k)
                {
                    Ptr<Ipv4RoutingProtocol> p = list->GetRoutingProtocol(k, pr);
                    ca = DynamicCast<aodv::CaAodvRoutingProtocol>(p);
                    if (ca)
                        break;
                }
            }
        }
        if (ca)
        {
            // default low congestion
            uint32_t level = 10;
            for (int h : hotspot)
            {
                if ((int)i == h)
                {
                    level = 85; // high congestion for heavy senders
                    break;
                }
            }
            ca->SetCongestionLevel(level);
            NS_LOG_INFO("Set congestion for node " << i << " = " << level);
        }
    }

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
    // SAME bottleneck as baseline for fair comparison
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
    // SAME test flow as baseline for fair comparison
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
    NS_LOG_INFO("Starting CA-AODV simulation...");
    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    // Post-Processing (Get Results)
    flowMonitor->CheckForLostPackets();

    // This file contains CA-AODV results
    std::string xmlOutput = "ca-aodv-results.xml";
    flowMonitor->SerializeToXmlFile(xmlOutput, true, true);

    NS_LOG_INFO("CA-AODV simulation finished. Results in " << xmlOutput);
    NS_LOG_INFO("Compare ca-aodv-results.xml with baseline-results.xml to measure improvement");
    Simulator::Destroy();
    return 0;
}
