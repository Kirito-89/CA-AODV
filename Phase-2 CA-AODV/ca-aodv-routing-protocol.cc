/*
 * Copyright (c) 2025 for Congestion-Aware AODV (CA-AODV)
 * PHASE 2 FINAL IMPLEMENTATION
 *
 * LOGIC:
 * 1. Monitor Congestion (Queue Depth).
 * 2. Monitor Link Quality (ETX).
 * 3. Apply Hysteresis (Switch only if new path is >20% better).
 */

#include "ca-aodv-routing-protocol.h"
#include "ns3/integer.h"
#include "ns3/log.h"
#include "ns3/uinteger.h"
#include "ns3/double.h"
#include "ns3/simulator.h"
#include "ns3/node.h"
#include "ns3/boolean.h"
#include <cmath>
#include <iostream>

#include "ns3/queue.h"
#include "ns3/point-to-point-net-device.h"
#include "ns3/csma-net-device.h"
#include "ns3/wifi-net-device.h"
#include "ns3/traffic-control-layer.h"
#include "ns3/queue-disc.h"

namespace ns3
{
namespace aodv
{

NS_LOG_COMPONENT_DEFINE("CaAodvRoutingProtocol");

// Helper: Get Queue
Ptr<Queue<Packet>>
CaAodvRoutingProtocol::GetTxQueue(Ptr<NetDevice> dev) const
{
    if (!dev) return Ptr<Queue<Packet>>(0);

    Ptr<Queue<Packet>> q = dev->GetObject<Queue<Packet>>();
    if (q) return q;

    Ptr<PointToPointNetDevice> p2p = DynamicCast<PointToPointNetDevice>(dev);
    if (p2p && p2p->GetQueue()) return p2p->GetQueue();

    Ptr<CsmaNetDevice> csma = DynamicCast<CsmaNetDevice>(dev);
    if (csma && csma->GetQueue()) return csma->GetQueue();

    return Ptr<Queue<Packet>>(0);
}

// Helper: Normalize
double
CaAodvRoutingProtocol::NormalizeCongestion(double rawQueued, double maxQueue)
{
    if (maxQueue <= 0.0) return 0.0;
    double pct = (rawQueued / maxQueue) * 100.0;
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    return pct;
}

NS_OBJECT_ENSURE_REGISTERED(CaAodvRoutingProtocol);

// TypeId & Constructor
TypeId
CaAodvRoutingProtocol::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::aodv::CaAodvRoutingProtocol")
            .SetParent<RoutingProtocol>()
            .SetGroupName("Aodv")
            .AddConstructor<CaAodvRoutingProtocol>()
            .AddAttribute("HopCountWeight", "Weight for Hop Count", UintegerValue(3), 
                          MakeUintegerAccessor(&CaAodvRoutingProtocol::m_hopCountWeight),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("CongestionWeight", "Weight for Congestion %", UintegerValue(1),
                          MakeUintegerAccessor(&CaAodvRoutingProtocol::m_congestionWeight),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("LinkQualityWeight", "Weight for ETX", UintegerValue(5),
                          MakeUintegerAccessor(&CaAodvRoutingProtocol::m_linkQualityWeight),
                          MakeUintegerChecker<uint32_t>());
    return tid;
}

CaAodvRoutingProtocol::CaAodvRoutingProtocol()
    : m_congestionLevel(0),
      m_hopCountWeight(3),    // Balanced
      m_congestionWeight(1),  // Sensitive
      m_linkQualityWeight(5)  // High Priority for Reliability
{
    NS_LOG_FUNCTION(this);
    // Enable Expanding Ring Search by default (Optimization)
    // Note: This calls the parent method, no separate attribute needed.
}

CaAodvRoutingProtocol::~CaAodvRoutingProtocol()
{
    NS_LOG_FUNCTION(this);
}

// Congestion Monitoring (Traffic Control Support)
uint32_t
CaAodvRoutingProtocol::GetCongestionLevel() const
{
    return m_congestionLevel;
}

void
CaAodvRoutingProtocol::SetCongestionLevel(uint32_t level)
{
    m_congestionLevel = (level > 100) ? 100 : level;
}

uint32_t
CaAodvRoutingProtocol::MeasureQueueCongestion() const
{
    if (!m_ipv4) return 0;
    
    uint32_t maxCongestion = 0;
    
    Ptr<Node> node = m_ipv4->GetObject<Node>();
    Ptr<TrafficControlLayer> tc = 0;
    if (node) {
        tc = node->GetObject<TrafficControlLayer>();
    }

    for (uint32_t i = 0; i < m_ipv4->GetNInterfaces(); i++)
    {
        Ptr<NetDevice> dev = m_ipv4->GetNetDevice(i);
        if (!dev) continue;

        double nQueued = 0;
        double nMax = 100.0; 

        // Try Traffic Control
        if (tc) {
            Ptr<QueueDisc> qd = tc->GetRootQueueDiscOnDevice(dev);
            if (qd) {
                nQueued = (double)qd->GetNPackets();
                if (qd->GetMaxSize().GetUnit() == QueueSizeUnit::PACKETS) {
                    nMax = (double)qd->GetMaxSize().GetValue();
                }
            }
        }

        // Fallback to Legacy
        if (nQueued == 0) {
            Ptr<Queue<Packet>> queue = GetTxQueue(dev);
            if (queue) {
                nQueued = (double)queue->GetNPackets();
            }
        }

        double congestion = NormalizeCongestion(nQueued, nMax);
        if (congestion > maxCongestion) {
            maxCongestion = (uint32_t)congestion;
        }
    }
    
    return maxCongestion;
}

// Link Quality (ETX) Logic
void 
CaAodvRoutingProtocol::UpdateLinkQuality(Ipv4Address neighbor, bool success)
{
    LinkStats &stats = m_neighborStats[neighbor];
    
    stats.txTotal++;
    if (success) {
        stats.txSuccess++;
    }
    
    if (stats.txSuccess > 0) {
        double rate = (double)stats.txSuccess / (double)stats.txTotal;
        stats.currentEtx = 1.0 / rate;
    } else {
        stats.currentEtx = 5.0; // Penalty
    }
    
    stats.lastUpdate = Simulator::Now();
}

double 
CaAodvRoutingProtocol::GetLinkETX(Ipv4Address neighbor) const
{
    auto it = m_neighborStats.find(neighbor);
    if (it != m_neighborStats.end()) {
        return it->second.currentEtx;
    }
    return 1.0; 
}

// Metric Calculation
uint32_t
CaAodvRoutingProtocol::CalculateMetric(uint32_t hopCount, uint32_t pathCongestion, double accumulatedETX) const
{
    double congestionPct = (pathCongestion > 100) ? 100.0 : (double)pathCongestion;
    double congestionScore = congestionPct / 10.0; 

    double metricDouble = (hopCount * m_hopCountWeight) + 
                          (congestionScore * m_congestionWeight) + 
                          (accumulatedETX * m_linkQualityWeight);

    if (metricDouble > METRIC_CAP) metricDouble = METRIC_CAP;

    // Log only high congestion events to keep output clean
    if (pathCongestion > 50) {
        NS_LOG_UNCOND("[Metric] Hops=" << hopCount << " Cong=" << congestionPct << "% ETX=" << accumulatedETX << " -> Cost=" << metricDouble);
    }

    return static_cast<uint32_t>(std::lround(metricDouble));
}

// RecvReply Override (Decision Core)
void
CaAodvRoutingProtocol::RecvReply(Ptr<Packet> p, Ipv4Address receiver, Ipv4Address sender)
{
    NS_LOG_FUNCTION(this << " src " << sender);
    
    UpdateLinkQuality(sender, true); 

    RrepHeader rrepHeader;
    p->RemoveHeader(rrepHeader);
    Ipv4Address dst = rrepHeader.GetDst();
    uint8_t hop = rrepHeader.GetHopCount() + 1;
    rrepHeader.SetHopCount(hop);

    if (dst == rrepHeader.GetOrigin())
    {
        ProcessHello(rrepHeader, receiver);
        return;
    }

    Ptr<NetDevice> dev = m_ipv4->GetNetDevice(m_ipv4->GetInterfaceForAddress(receiver));
    RoutingTableEntry newEntry(
        dev, dst, true, rrepHeader.GetDstSeqno(),
        m_ipv4->GetAddress(m_ipv4->GetInterfaceForAddress(receiver), 0),
        hop, sender, rrepHeader.GetLifeTime());

    RoutingTableEntry toDst;
    if (m_routingTable.LookupRoute(dst, toDst))
    {
        uint32_t myCongestion = MeasureQueueCongestion();
        double newPathETX = (double)hop + GetLinkETX(sender); 
        double oldPathETX = (double)toDst.GetHop() + GetLinkETX(toDst.GetNextHop());

        uint32_t newMetric = CalculateMetric(hop, myCongestion, newPathETX);
        uint32_t oldMetric = CalculateMetric(toDst.GetHop(), myCongestion, oldPathETX);

        bool updateRoute = false;

        if (!toDst.GetValidSeqNo() || (int32_t(rrepHeader.GetDstSeqno()) - int32_t(toDst.GetSeqNo()) > 0))
        {
            updateRoute = true;
        }
        else if (rrepHeader.GetDstSeqno() == toDst.GetSeqNo())
        {
             // PHASE 2 LOGIC: HYSTERESIS
             // Switch only if new metric is < 80% of old metric (20% improvement)
             if (newMetric < (oldMetric * 0.80)) 
             {
                 NS_LOG_UNCOND("[CA-AODV] OPTIMIZATION: Switching Route! OldCost=" << oldMetric 
                               << " NewCost=" << newMetric << " (Hops: " << toDst.GetHop() << "->" << hop << ")");
                 updateRoute = true;
             }
             // Also allow switch if Path is Shorter AND Metric is Better (Safe)
             else if (hop < toDst.GetHop() && newMetric < oldMetric)
             {
                 updateRoute = true;
             }
        }

        if (updateRoute)
        {
            m_routingTable.Update(newEntry);
        }
    }
    else
    {
        m_routingTable.AddRoute(newEntry);
    }

    if (rrepHeader.GetAckRequired())
    {
        SendReplyAck(sender);
        rrepHeader.SetAckRequired(false);
    }

    if (IsMyOwnAddress(rrepHeader.GetOrigin()))
    {
        if (toDst.GetFlag() == IN_SEARCH)
        {
            m_routingTable.Update(newEntry);
            m_addressReqTimer[dst].Cancel();
            m_addressReqTimer.erase(dst);
        }
        m_routingTable.LookupRoute(dst, toDst);
        SendPacketFromQueue(dst, toDst.GetRoute());
        return;
    }

    RoutingTableEntry toOrigin;
    if (!m_routingTable.LookupRoute(rrepHeader.GetOrigin(), toOrigin) ||
        toOrigin.GetFlag() == IN_SEARCH)
    {
        return;
    }
    toOrigin.SetLifeTime(std::max(m_activeRouteTimeout, toOrigin.GetLifeTime()));
    m_routingTable.Update(toOrigin);

    if (m_routingTable.LookupValidRoute(rrepHeader.GetDst(), toDst))
    {
        toDst.InsertPrecursor(toOrigin.GetNextHop());
        m_routingTable.Update(toDst);
        RoutingTableEntry toNextHopToDst;
        m_routingTable.LookupRoute(toDst.GetNextHop(), toNextHopToDst);
        toNextHopToDst.InsertPrecursor(toOrigin.GetNextHop());
        m_routingTable.Update(toNextHopToDst);
        toOrigin.InsertPrecursor(toDst.GetNextHop());
        m_routingTable.Update(toOrigin);
        RoutingTableEntry toNextHopToOrigin;
        m_routingTable.LookupRoute(toOrigin.GetNextHop(), toNextHopToOrigin);
        toNextHopToOrigin.InsertPrecursor(toDst.GetNextHop());
        m_routingTable.Update(toNextHopToOrigin);
    }

    SocketIpTtlTag tag;
    p->RemovePacketTag(tag);
    if (tag.GetTtl() < 2)
    {
        return;
    }

    Ptr<Packet> packet = Create<Packet>();
    SocketIpTtlTag ttl;
    ttl.SetTtl(tag.GetTtl() - 1);
    packet->AddPacketTag(ttl);
    packet->AddHeader(rrepHeader);
    TypeHeader tHeader(AODVTYPE_RREP);
    packet->AddHeader(tHeader);
    Ptr<Socket> socket = FindSocketWithInterfaceAddress(toOrigin.GetInterface());
    NS_ASSERT(socket);
    socket->SendTo(packet, 0, InetSocketAddress(toOrigin.GetNextHop(), AODV_PORT));
}

} // namespace aodv
} // namespace ns3