// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "icaldirconfigquick.h"
#include "configquicksettings.h"

ICalDirConfigQuick::ICalDirConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : DirectoryResourceConfigQuickBase(config, identifier, new ConfigQuickSettings(config), parent)
{
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(ICalDirConfigQuickFactory,
                                  "icaldirconfigquick.json",
                                  ICalDirConfigQuick,
                                  "org.kde.akonadi.icaldirconfig",
                                  "ConfigurationPage")

#include "icaldirconfigquick.moc"
#include "moc_icaldirconfigquick.cpp"
