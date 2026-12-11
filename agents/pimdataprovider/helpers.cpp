/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "helpers.h"

#include <Akonadi/AgentType>

bool Helpers::isResource(const Akonadi::AgentInstance &instance)
{
    return instance.type().capabilities().contains(QStringLiteral("Resource"));
}
