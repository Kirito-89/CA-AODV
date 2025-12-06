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
 * \brief Congestion-Aware AODV Routing Protocol
 *
 * CA-AODV extends AODV to include congestion awareness in route selection.
 * Uses composite metric: (hopCount × hopWeight) + (pathCongestion × congestionWeight)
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
     * Get the current congestion level of this node
     * \return the local congestion level (0-100)
     */
    uint32_t GetCongestionLevel() const;

    /**
     * Set the congestion level (for testing purposes)
     * \param level the congestion level to set (0-100)
     */
    void SetCongestionLevel(uint32_t level);

    /**
     * Calculate composite metric for route selection
     * \param hopCount number of hops
     * \param pathCongestion path congestion level (0-100)
     * \return composite metric (lower is better)
     */
    uint32_t CalculateMetric(uint32_t hopCount, uint32_t pathCongestion) const;

  protected:
    /**
     * Override RecvReply to use congestion-aware route selection
     * \param p received packet
     * \param receiver receiver address
     * \param sender sender address
     */
    void RecvReply(Ptr<Packet> p, Ipv4Address receiver, Ipv4Address sender) override;

  private:
    uint32_t m_congestionLevel;  ///< Local congestion level (0-100)
    uint32_t m_hopCountWeight;   ///< Weight for hop count (default: 10)
    uint32_t m_congestionWeight; ///< Weight for congestion (default: 1)
};

} // namespace aodv
} // namespace ns3

#endif /* CAAODVROUTINGPROTOCOL_H */
