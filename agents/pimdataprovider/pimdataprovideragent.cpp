/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovideragent.h"

#include "calendarservermanager.h"
#include "contactservermanager.h"
#include "pimdataprovider_debug.h"

#include <qloggingcategory.h>

namespace Akonadi
{
PimDataProviderAgent::PimDataProviderAgent(const QString &id)
    : AgentBase(id)
    , m_calendarServerManager(new CalendarServerManager(id))
    , m_contactServerManager(new ContactServerManager(id))
{
    registerPimDataProviderDBusTypes();
    qCWarning(PIMDATAPROVIDER_LOG) << "hello" << id;
}

PimDataProviderAgent::~PimDataProviderAgent()
{
}
}

AKONADI_AGENT_CORE_MAIN(Akonadi::PimDataProviderAgent)

#include "moc_pimdataprovideragent.cpp"
