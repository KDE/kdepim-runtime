/*
 * SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 *
 */

#include "pimcalendaragent.h"

namespace Akonadi
{
PimCalendarAgent::PimCalendarAgent(const QString &id)
    : Akonadi::AgentBase(id)
{
}

PimCalendarAgent::~PimCalendarAgent() = default;
}

AKONADI_AGENT_CORE_MAIN(Akonadi::PimCalendarAgent)

#include "moc_pimcalendaragent.cpp"
