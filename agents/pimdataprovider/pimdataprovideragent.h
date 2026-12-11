/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "calendarservermanager.h"
#include "contactservermanager.h"

#include <Akonadi/AgentBase>

namespace Akonadi
{
class PimDataProviderAgent : public AgentBase
{
    Q_OBJECT

public:
    explicit PimDataProviderAgent(const QString &id);
    ~PimDataProviderAgent() override;

private:
    CalendarServerManager *m_calendarServerManager;
    ContactServerManager *m_contactServerManager;
};
}
