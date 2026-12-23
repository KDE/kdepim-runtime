// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "vcarddirconfigquick.h"
#include "configquicksettings.h"

VCardDirConfigQuick::VCardDirConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : DirectoryResourceConfigQuickBase(config, identifier, new ConfigQuickSettings(config), parent)
{
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(VCardDirConfigQuickFactory,
                                  "vcarddirconfigquick.json",
                                  VCardDirConfigQuick,
                                  "org.kde.akonadi.vcarddirconfig",
                                  "ConfigurationPage")

#include "moc_vcarddirconfigquick.cpp"
#include "vcarddirconfigquick.moc"
