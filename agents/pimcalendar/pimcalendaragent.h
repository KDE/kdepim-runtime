/*
 * SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 *
 */

#pragma once

#include <Akonadi/AgentBase>

namespace Akonadi
{
class PimCalendarAgent : public AgentBase
{
    Q_OBJECT
public:
    explicit PimCalendarAgent(const QString &id);
    ~PimCalendarAgent() override;
};
}
