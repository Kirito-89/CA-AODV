/*
 * Copyright (c) 2025 for Congestion-Aware AODV (CA-AODV)
 * PHASE 2 FINAL: Link Quality (ETX) + Congestion Awareness
 */
#ifndef CAAODVROUTINGPROTOCOL_H
#define CAAODVROUTINGPROTOCOL_H

#include "aodv-routing-protocol.h"
#include "ns3/queue.h"
#include "ns3/packet.h"
#include <map>

namespace ns3
{
namespace aodv
{

/**
 * \ingroup aodv
 * \brief Congestion-Aware AODV with ETX Support
 */
class CaAodvRoutingProtocol : public RoutingProtocol
{
  public:
    static TypeId GetTypeId();
    CaAodvRoutingProtocol();
    ~CaAodvRoutingProtocol() override;

    // Congestion Methods
    uint32_t GetCongestionLevel() const;
    void SetCongestionLevel(uint32_t level);
    
    /**
     * Measure queue depth using TrafficControlLayer (for WiFi accuracy).
     * \return Congestion percentage (0-100)
     */
    uint32_t MeasureQueueCongestion() const;

    // Phase 2: Link Quality / ETX
    /**
     * Update neighbor statistics (success/failure) to calculate ETX.
     */
    void UpdateLinkQuality(Ipv4Address neighbor, bool success);

    /**
     * Get the estimated ETX for a neighbor (1.0 = Perfect).
     */
    double GetLinkETX(Ipv4Address neighbor) const;

    /**
     * Calculate Composite Cost Metric.
     * Cost = (Hops * W_h) + (Congestion * W_c) + (ETX * W_q)
     */
    uint32_t CalculateMetric(uint32_t hopCount, uint32_t pathCongestion, double accumulatedETX) const;

  protected:
    // Override RecvReply to make smart routing decisions
    void RecvReply(Ptr<Packet> p, Ipv4Address receiver, Ipv4Address sender) override;

  private:
    uint32_t m_congestionLevel;
    
    // Tunable Weights
    uint32_t m_hopCountWeight;   // Default: 3
    uint32_t m_congestionWeight; // Default: 1
    uint32_t m_linkQualityWeight;// Default: 5

    // Phase 2: Neighbor Link Statistics
    struct LinkStats {
        uint32_t txSuccess = 0;
        uint32_t txTotal = 0;
        double currentEtx = 1.0;
        Time lastUpdate;
    };
    std::map<Ipv4Address, LinkStats> m_neighborStats;

    // Helpers
    ns3::Ptr<ns3::Queue<ns3::Packet>> GetTxQueue(ns3::Ptr<ns3::NetDevice> dev) const;
    static double NormalizeCongestion(double rawQueued, double maxQueue);
    static constexpr double METRIC_CAP = 1e6;
};

} // namespace aodv
} // namespace ns3

#endif /* CAAODVROUTINGPROTOCOL_H */