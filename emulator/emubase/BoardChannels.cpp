/*  This file is part of UKNCBTL.
    UKNCBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    UKNCBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
UKNCBTL. If not, see <http://www.gnu.org/licenses/>. */

#include "Board.h"

#include "Emubase.h"

#include <cassert>
#include <cstdint>

void CMotherboard::ChanWriteByCPU(uint8_t chan, uint8_t data)
{
    uint8_t oldp_ready = m_chanppurx[chan].ready;
    chan &= 3;
    assert(chan < 3);

    m_chanppurx[chan].data = data;
    m_chanppurx[chan].ready = 1;
    m_chancputx[chan].ready = 0;
    m_chancputx[chan].rdwr = 1;
    m_pCPU->InterruptVIRQ((chan == 2) ? 5 : (2 + (chan * 2)), 0);
    if ((m_chanppurx[chan].irq != 0U) && (oldp_ready == 0))
    {
        m_chanppurx[chan].rdwr = 0;
        m_pPPU->InterruptVIRQ(5 + (chan * 2), 0320 + (010 * chan));
    }

    if (chan == 0 && m_TerminalOutCallback != nullptr)
    {
        m_TerminalOutCallback(data);
    }
}
void CMotherboard::ChanWriteByPPU(uint8_t chan, uint8_t data)
{
    uint8_t oldc_ready = m_chancpurx[chan].ready;
    chan &= 3;
    assert(chan < 2);

    m_chancpurx[chan].data = data;
    m_chancpurx[chan].ready = 1;
    m_chanpputx[chan].ready = 0;
    m_chanpputx[chan].rdwr = 1;
    m_pPPU->InterruptVIRQ((chan == 0) ? 6 : 8, 0);
    if ((m_chancpurx[chan].irq != 0U) && (oldc_ready == 0))
    {
        m_chancpurx[chan].rdwr = 0;
        m_pCPU->InterruptVIRQ((chan != 0U) ? 3 : 1, (chan != 0U) ? 0460 : 060);
    }
}
uint8_t CMotherboard::ChanReadByCPU(uint8_t chan)
{
    uint8_t res, oldp_ready = m_chanpputx[chan].ready;

    chan &= 3;
    assert(chan < 2);

    res = m_chancpurx[chan].data;
    m_chancpurx[chan].ready = 0;
    m_chancpurx[chan].rdwr = 1;
    m_chanpputx[chan].ready = 1;
    m_pCPU->InterruptVIRQ((chan * 2) + 1, 0);
    if ((m_chanpputx[chan].irq != 0U) && (oldp_ready == 0))
    {
        m_chanpputx[chan].rdwr = 0;
        m_pPPU->InterruptVIRQ((chan != 0U) ? 8 : 6, (chan != 0U) ? 0334 : 0324);
    }
    return res;
}
uint8_t CMotherboard::ChanReadByPPU(uint8_t chan)
{
    uint8_t res, oldc_ready = m_chancputx[chan].ready;

    chan &= 3;
    assert(chan < 3);

    //if((chan==0)&&(m_chan0disabled))
    //    return 0;

    res = m_chanppurx[chan].data;
    m_chanppurx[chan].ready = 0;
    m_chanppurx[chan].rdwr = 1;
    m_chancputx[chan].ready = 1;
    m_pPPU->InterruptVIRQ((chan * 2) + 5, 0);
    if ((m_chancputx[chan].irq != 0U) && (oldc_ready == 0))
    {
        m_chancputx[chan].rdwr = 0;
        switch (chan)
        {
        case 0:
            m_pCPU->InterruptVIRQ(2, 064);
            break;
        case 1:
            m_pCPU->InterruptVIRQ(4, 0464);
            break;
        case 2:
            m_pCPU->InterruptVIRQ(5, 0474);
            break;
        }
    }

    return res;
}

uint8_t CMotherboard::ChanRxStateGetCPU(uint8_t chan)
{
    chan &= 3;
    assert(chan < 2);
    return (m_chancpurx[chan].ready << 7) | (m_chancpurx[chan].irq << 6);
}

uint8_t CMotherboard::ChanTxStateGetCPU(uint8_t chan)
{
    chan &= 3;
    assert(chan < 3);
    return (m_chancputx[chan].ready << 7) | (m_chancputx[chan].irq << 6);
}

uint8_t CMotherboard::ChanRxStateGetPPU()
{
    uint8_t res =
        (m_irq_cpureset << 6) | (m_chanppurx[2].ready << 5) | (m_chanppurx[1].ready << 4) | (m_chanppurx[0].ready << 3) |
        (m_chanppurx[2].irq << 2)   | (m_chanppurx[1].irq << 1)   | m_chanppurx[0].irq;
    return res;
}
uint8_t CMotherboard::ChanTxStateGetPPU()
{
    uint8_t res =
        (m_chanpputx[1].ready << 4) | (m_chanpputx[0].ready << 3) | (m_chan0disabled << 2) |
        (m_chanpputx[1].irq << 1)   | m_chanpputx[0].irq;
    return res;
}
void CMotherboard::ChanRxStateSetCPU(uint8_t chan, uint8_t state)
{
    uint8_t oldc_irq = m_chancpurx[chan].irq;
    chan &= 3;
    assert(chan < 2);

    if ((state & 0100) != 0)
    { //irq
        m_chancpurx[chan].irq = 1;
    }
    else
    {
        m_chancpurx[chan].irq = 0;
        if ((chan == 0) || (m_pCPU->GetVIRQ(3) != 0U))
        {
            m_chancpurx[chan].rdwr = 1;
        }
        m_pCPU->InterruptVIRQ((chan != 0U) ? 3 : 1, 0);
    }
    if ((m_chancpurx[chan].irq != 0U) && (m_chancpurx[chan].ready != 0U) && (oldc_irq == 0) && (m_chancpurx[chan].rdwr != 0U))
    {
        m_chancpurx[chan].rdwr = 0;
        m_pCPU->InterruptVIRQ((chan != 0U) ? 3 : 1, (chan != 0U) ? 0460 : 060);
    }
}
void CMotherboard::ChanTxStateSetCPU(uint8_t chan, uint8_t state)
{
    uint8_t oldc_irq = m_chancputx[chan].irq;
    chan &= 3;
    assert(chan < 3);

    if ((state & 0100) != 0)
    { //irq
        m_chancputx[chan].irq = 1;
    }
    else
    {
        m_chancputx[chan].irq = 0;
        if ((chan == 0) || (m_pCPU->GetVIRQ((chan == 2) ? 5 : ((chan * 2) + 2)) != 0U))
        {
            m_chancputx[chan].rdwr = 1;
        }
        m_pCPU->InterruptVIRQ((chan == 2) ? 5 : ((chan * 2) + 2), 0);
    }

    if ((m_chancputx[chan].irq != 0U) && (m_chancputx[chan].ready != 0U) && (oldc_irq == 0) && (m_chancputx[chan].rdwr != 0U))
    {
        m_chancputx[chan].rdwr = 0;
        switch (chan)
        {
        case 0:
            m_pCPU->InterruptVIRQ(2, 064);
            break;
        case 1:
            m_pCPU->InterruptVIRQ(4, 0464);
            break;
        case 2:
            m_pCPU->InterruptVIRQ(5, 0474);
            break;
        }
    }
}

void CMotherboard::ChanRxStateSetPPU(uint8_t state)
{
    uint8_t oldp_irq0 = m_chanppurx[0].irq;
    uint8_t oldp_irq1 = m_chanppurx[1].irq;
    uint8_t oldp_irq2 = m_chanppurx[2].irq;

    m_chanppurx[0].irq = state & 1;
    m_chanppurx[1].irq = (state >> 1) & 1;
    m_chanppurx[2].irq = (state >> 2) & 1;
    m_irq_cpureset = (state >> 6) & 1;

    if (m_chanppurx[0].irq == 0)
    {
        if (m_pPPU->GetVIRQ(5) != 0U)
        {
            m_chanppurx[0].rdwr = 1;
        }
        m_pPPU->InterruptVIRQ(5, 0);
    }
    if (m_chanppurx[1].irq == 0)
    {
        if (m_pPPU->GetVIRQ(7) != 0U)
        {
            m_chanppurx[1].rdwr = 1;
        }
        m_pPPU->InterruptVIRQ(7, 0);
    }
    if (m_chanppurx[2].irq == 0)
    {
        if (m_pPPU->GetVIRQ(9) != 0U)
        {
            m_chanppurx[2].rdwr = 1;
        }
        m_pPPU->InterruptVIRQ(9, 0);
    }

    if ((m_chanppurx[0].irq != 0U) && (m_chanppurx[0].ready != 0U) && (oldp_irq0 == 0) && (m_chanppurx[0].rdwr != 0U))
    {
        m_chanppurx[0].rdwr = 0;
        m_pPPU->InterruptVIRQ(5, 0320);
    }
    if ((m_chanppurx[1].irq != 0U) && (m_chanppurx[1].ready != 0U) && (oldp_irq1 == 0) && (m_chanppurx[1].rdwr != 0U))
    {
        m_chanppurx[1].rdwr = 0;
        m_pPPU->InterruptVIRQ(7, 0330);
    }
    if ((m_chanppurx[2].irq != 0U) && (m_chanppurx[2].ready != 0U) && (oldp_irq2 == 0) && (m_chanppurx[2].rdwr != 0U))
    {
        m_chanppurx[2].rdwr = 0;
        m_pPPU->InterruptVIRQ(9, 0340);
    }
}
void CMotherboard::ChanTxStateSetPPU(uint8_t state)
{
    uint8_t oldp_irq0 = m_chanpputx[0].irq;
    uint8_t oldp_irq1 = m_chanpputx[1].irq;

    m_chanpputx[0].irq = state & 1;
    m_chanpputx[1].irq = (state >> 1) & 1;
    m_chan0disabled = (state >> 2) & 1;

    if (m_chanpputx[0].irq == 0)
    {
        if (m_pPPU->GetVIRQ(6) != 0U)
        {
            m_chanpputx[0].rdwr = 1;
        }
        m_pPPU->InterruptVIRQ(6, 0);
    }
    if (m_chanpputx[1].irq == 0)
    {
        if (m_pPPU->GetVIRQ(8) != 0U)
        {
            m_chanpputx[1].rdwr = 1;
        }
        m_pPPU->InterruptVIRQ(8, 0);
    }

    if ((m_chanpputx[0].irq != 0U) && (m_chanpputx[0].ready != 0U) && (oldp_irq0 == 0) && (m_chanpputx[0].rdwr != 0U))
    {
        m_chanpputx[0].rdwr = 0;
        m_pPPU->InterruptVIRQ(6, 0324);
    }
    if ((m_chanpputx[1].irq != 0U) && (m_chanpputx[1].ready != 0U) && (oldp_irq1 == 0) && (m_chanpputx[1].rdwr != 0U))
    {
        m_chanpputx[1].rdwr = 0;
        m_pPPU->InterruptVIRQ(8, 0334);
    }
}

void CMotherboard::ChanResetByCPU()
{
    m_chancpurx[0].ready = 0;
    m_chancpurx[0].irq = 0;
    m_chancpurx[0].rdwr = 1;
    m_pCPU->InterruptVIRQ(1, 0);
    m_chanpputx[0].ready = 1;
    if (m_chanpputx[0].irq != 0U)
    {
        m_chanpputx[0].rdwr = 0;
        m_pPPU->InterruptVIRQ(6, 0324);
    }

    m_chancputx[0].ready = 1;
    m_chancputx[0].irq = 0;
    m_chancputx[0].rdwr = 1;
    m_pCPU->InterruptVIRQ(2, 0);
    m_chanppurx[0].ready = 0;
    m_chanppurx[0].rdwr = 1;
    m_pPPU->InterruptVIRQ(5, 0);

    m_chancpurx[1].ready = 0;
    m_chancpurx[1].irq = 0;
    m_chancpurx[1].rdwr = 1;
    m_pCPU->InterruptVIRQ(3, 0);
    m_chanpputx[1].ready = 1;
    if (m_chanpputx[1].irq != 0U)
    {
        m_chanpputx[1].rdwr = 0;
        m_pPPU->InterruptVIRQ(8, 0334);
    }

    m_chancputx[1].ready = 1;
    m_chancputx[1].irq = 0;
    m_chancputx[1].rdwr = 1;
    m_pCPU->InterruptVIRQ(4, 0);
    m_chanppurx[1].ready = 0;
    m_chanppurx[1].rdwr = 1;
    m_pPPU->InterruptVIRQ(7, 0);

    m_chancputx[2].ready = 1;
    m_chancputx[2].irq = 0;
    m_chancputx[2].rdwr = 1;
    m_pCPU->InterruptVIRQ(5, 0);
    m_chanppurx[2].ready = 0;
    m_chanppurx[2].rdwr = 1;
    m_pPPU->InterruptVIRQ(9, 0);

    if (m_irq_cpureset != 0U)
    {
        m_pPPU->InterruptVIRQ(4, 0314);
    }
}

void CMotherboard::ChanResetByPPU()
{
    m_chanppurx[0].ready = 0;
    m_chanppurx[0].irq = 0;
    m_chanppurx[0].rdwr = 1;
    m_pPPU->InterruptVIRQ(5, 0);
    m_chancputx[0].ready = 1;
    if (m_chancputx[0].irq != 0U)
    {
        m_chancputx[0].rdwr = 0;
        m_pCPU->InterruptVIRQ(2, 064);
    }

    m_chanpputx[0].ready = 1;
    m_chanpputx[0].irq = 0;
    m_chanpputx[0].rdwr = 1;
    m_pPPU->InterruptVIRQ(6, 0);
    m_chancpurx[0].ready = 0;
    m_chancpurx[0].rdwr = 1;
    m_pCPU->InterruptVIRQ(1, 0);

    m_chanppurx[1].ready = 0;
    m_chanppurx[1].irq = 0;
    m_chanppurx[1].rdwr = 1;
    m_pPPU->InterruptVIRQ(7, 0);
    m_chancputx[1].ready = 1;
    if (m_chancputx[1].irq != 0U)
    {
        m_chancputx[1].rdwr = 0;
        m_pCPU->InterruptVIRQ(4, 0464);
    }

    m_chanpputx[1].ready = 1;
    m_chanpputx[1].irq = 0;
    m_chanpputx[1].rdwr = 1;
    m_pPPU->InterruptVIRQ(8, 0);
    m_chancpurx[1].ready = 0;
    m_chancpurx[1].rdwr = 1;
    m_pCPU->InterruptVIRQ(3, 0);

    m_chanppurx[2].ready = 0;
    m_chanppurx[2].irq = 0;
    m_chanppurx[2].rdwr = 1;
    m_pPPU->InterruptVIRQ(9, 0);
    m_chancputx[2].ready = 1;
    if (m_chancputx[2].irq != 0U)
    {
        m_chancputx[2].rdwr = 0;
        m_pCPU->InterruptVIRQ(5, 0474);
    }

    m_irq_cpureset = 0;
    m_pPPU->InterruptVIRQ(4, 0);
}
