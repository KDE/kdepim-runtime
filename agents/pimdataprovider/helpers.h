/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once
#include <Akonadi/AgentInstance>

class Helpers
{
public:
    static bool isResource(const Akonadi::AgentInstance &instance);
};
