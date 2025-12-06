/*
 * Copyright (c) 2025 for Congestion-Aware AODV (CA-AODV)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation;
 */
#ifndef CAAODVROUTINGPROTOCOL_H
#define CAAODVROUTINGPROTOCOL_H

#include "aodv-routing-protocol.h"

namespace ns3
{
namespace aodv
{

/**
 * \ingroup aodv
 * \brief Congestion-Aware AODV Routing Protocol with Advanced Metrics
 *
 * CA-AODV extends AODV to include:
 * - Phase 1: Congestion awareness in route selection
 * - Phase 2: ETX link quality, RREQ biasing, alternative metrics, per-link feedback
 *
 * Composite metric: (hopCount × hopWeight) + (congestion × congestionWeight) + (linkQuality ×
 * qualityWeight)
 */
class CaAodvRoutingProtocol : public RoutingProtocol
{
  public:
    /**
     * \brief Get the type ID.
     * \return the object TypeId
     */
    static TypeId GetTypeId();

    /// constructor
    CaAodvRoutingProtocol();

    /// destructor
    ~CaAodvRoutingProtocol() override;

    /**
     * Get the current congestion level of this node based on queue depth
     * \return the local congestion level (0-100)
     */
    uint32_t GetCongestionLevel() const;

    /**
     * Set the congestion level (for testing purposes)
     * \param level the congestion level to set (0-100)
     */
    void SetCongestionLevel(uint32_t level);

    /**
     * Measure actual queue congestion from network devices
     * \return congestion level (0-100) based on queue utilization
     */
    uint32_t MeasureQueueCongestion() const;

    /**
     * Update ETX for a specific neighbor (PHASE 2)
     * \param neighbor the neighbor address
     * \param success whether the transmission was successful
     */
    void UpdateLinkQuality(Ipv4Address neighbor, bool success);

    /**
     * Calculate composite metric for route selection
     * \param hopCount number of hops
     * \param pathCongestion path congestion level (0-100)
     * \return composite metric (lower is better)
     */
    uint32_t CalculateMetric(uint32_t hopCount, uint32_t pathCongestion) const;

  protected:
    /**
     * Override RecvReply to use advanced route selection
     * \param p received packet
     * \param receiver receiver address
     * \param sender sender address
     */
    void RecvReply(Ptr<Packet> p, Ipv4Address receiver, Ipv4Address sender) override;

  private:
    uint32_t m_congestionLevel;  ///< Local congestion level (0-100)
    uint32_t m_hopCountWeight;   ///< Weight for hop count (default: 5)
    uint32_t m_congestionWeight; ///< Weight for congestion (default: 2)
};

} // namespace aodv
} // namespace ns3

#endif /* CAAODVROUTINGPROTOCOL_H */
