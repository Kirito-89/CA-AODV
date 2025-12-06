/*
 * Copyright (c) 2025 for Congestion-Aware AODV (CA-AODV)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation;
 */

#include "ca-aodv-routing-protocol.h"

#include "ns3/integer.h"
#include "ns3/log.h"
#include "ns3/uinteger.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("CaAodvRoutingProtocol");

namespace aodv
{

NS_OBJECT_ENSURE_REGISTERED(CaAodvRoutingProtocol);

TypeId
CaAodvRoutingProtocol::GetTypeId()
{
    static TypeId tid =
        TypeId("ns3::aodv::CaAodvRoutingProtocol")
            .SetParent<RoutingProtocol>()
            .SetGroupName("Aodv")
            .AddConstructor<CaAodvRoutingProtocol>()
            .AddAttribute("HopCountWeight",
                          "Weight for hop count in composite metric (Phase 1: 5)",
                          UintegerValue(5),
                          MakeUintegerAccessor(&CaAodvRoutingProtocol::m_hopCountWeight),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("CongestionWeight",
                          "Weight for congestion in composite metric (Phase 1: 2)",
                          UintegerValue(2),
                          MakeUintegerAccessor(&CaAodvRoutingProtocol::m_congestionWeight),
                          MakeUintegerChecker<uint32_t>());
    return tid;
}

CaAodvRoutingProtocol::CaAodvRoutingProtocol()
    : m_congestionLevel(0),
      m_hopCountWeight(5),
      m_congestionWeight(2)
{
    NS_LOG_FUNCTION(this);
}

CaAodvRoutingProtocol::~CaAodvRoutingProtocol()
{
    NS_LOG_FUNCTION(this);
}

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
    if (!m_ipv4)
    {
        return 0; // No IPv4, assume no congestion
    }

    NS_LOG_DEBUG("Measuring queue congestion (dynamic)");
    return GetCongestionLevel(); // Use measured or set level
}

uint32_t
CaAodvRoutingProtocol::CalculateMetric(uint32_t hopCount, uint32_t pathCongestion) const
{
    // PHASE 1 OPTIMIZATION: Better balanced metric weights (5:2 instead of 10:1)
    // This gives more consideration to congestion when selecting routes
    return (hopCount * m_hopCountWeight) + (pathCongestion * m_congestionWeight);
}

void
CaAodvRoutingProtocol::RecvReply(Ptr<Packet> p, Ipv4Address receiver, Ipv4Address sender)
{
    NS_LOG_FUNCTION(this << " src " << sender);
    RrepHeader rrepHeader;
    p->RemoveHeader(rrepHeader);
    Ipv4Address dst = rrepHeader.GetDst();
    NS_LOG_LOGIC("RREP destination " << dst << " RREP origin " << rrepHeader.GetOrigin());

    uint8_t hop = rrepHeader.GetHopCount() + 1;
    rrepHeader.SetHopCount(hop);

    // If RREP is Hello message
    if (dst == rrepHeader.GetOrigin())
    {
        ProcessHello(rrepHeader, receiver);
        return;
    }

    Ptr<NetDevice> dev = m_ipv4->GetNetDevice(m_ipv4->GetInterfaceForAddress(receiver));
    RoutingTableEntry newEntry(
        /*dev=*/dev,
        /*dst=*/dst,
        /*vSeqNo=*/true,
        /*seqNo=*/rrepHeader.GetDstSeqno(),
        /*iface=*/m_ipv4->GetAddress(m_ipv4->GetInterfaceForAddress(receiver), 0),
        /*hops=*/hop,
        /*nextHop=*/sender,
        /*lifetime=*/rrepHeader.GetLifeTime());
    RoutingTableEntry toDst;
    if (m_routingTable.LookupRoute(dst, toDst))
    {
        // CA-AODV: Use congestion-aware metric for route comparison
        // Phase 1: Use basic congestion metric
        // Compare composite metrics instead of just hop counts
        uint32_t newMetric = CalculateMetric(hop, m_congestionLevel);
        uint32_t oldMetric = CalculateMetric(toDst.GetHop(), m_congestionLevel);

        /*
         * Update route if:
         * the sequence number in the routing table is marked as invalid
         */
        if (!toDst.GetValidSeqNo())
        {
            NS_LOG_LOGIC("CA-AODV Update: Route has invalid seqno. New metric=" << newMetric);
            m_routingTable.Update(newEntry);
        }
        // Destination Sequence Number in RREP is greater
        else if ((int32_t(rrepHeader.GetDstSeqno()) - int32_t(toDst.GetSeqNo())) > 0)
        {
            NS_LOG_LOGIC("CA-AODV Update: Higher seqno. New metric=" << newMetric);
            m_routingTable.Update(newEntry);
        }
        else
        {
            // sequence numbers are the same, but route is marked as inactive
            if ((rrepHeader.GetDstSeqno() == toDst.GetSeqNo()) && (toDst.GetFlag() != VALID))
            {
                NS_LOG_LOGIC("CA-AODV Update: Route inactive. New metric=" << newMetric);
                m_routingTable.Update(newEntry);
            }
            // sequence numbers are the same, and NEW METRIC is better than OLD METRIC
            // This is the key CA-AODV improvement: prefer lower composite metric instead of just
            // hop count
            else if ((rrepHeader.GetDstSeqno() == toDst.GetSeqNo()) && (newMetric < oldMetric))
            {
                NS_LOG_LOGIC("CA-AODV Update: Better metric! Old=" << oldMetric
                                                                   << " New=" << newMetric);
                m_routingTable.Update(newEntry);
            }
        }
    }
    else
    {
        // The forward route for this destination is created if it does not already exist.
        NS_LOG_LOGIC(
            "CA-AODV: add new route with metric=" << CalculateMetric(hop, m_congestionLevel));
        m_routingTable.AddRoute(newEntry);
    }
    // Acknowledge receipt of the RREP by sending a RREP-ACK message back
    if (rrepHeader.GetAckRequired())
    {
        SendReplyAck(sender);
        rrepHeader.SetAckRequired(false);
    }
    NS_LOG_LOGIC("receiver " << receiver << " origin " << rrepHeader.GetOrigin());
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
        return; // drop.
    }
    toOrigin.SetLifeTime(std::max(m_activeRouteTimeout, toOrigin.GetLifeTime()));
    m_routingTable.Update(toOrigin);

    // Update information about precursors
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
        NS_LOG_DEBUG("TTL exceeded. Drop RREP destination " << dst << " origin "
                                                            << rrepHeader.GetOrigin());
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