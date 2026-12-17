/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovideragent.h"
#include "managementadaptor.h"
#include "pimdataproviderserver.h"

#include <QDBusConnection>

namespace Akonadi
{
PimDataProviderAgent::PimDataProviderAgent(const QString &id)
    : AgentBase(id)
{
    registerPimDataProviderDBusTypes();

    new ManagementAdaptor(this);

    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/kde/pim/calendar1/Management"), this, QDBusConnection::ExportAdaptors);

    const QString service = QStringLiteral("org.kde.pim.calendar1.") + id;
    QDBusConnection::sessionBus().registerService(service);
}

QList<QVariantMap> PimDataProviderAgent::getServers() const
{
    return {};
}

PimDataProviderItemList PimDataProviderAgent::getCalendars() const
{
    return {};
}

void PimDataProviderAgent::slotServerAdded(const Akonadi::AgentInstance &instance)
{
}

void PimDataProviderAgent::slotServerRemoved(const Akonadi::AgentInstance &instance)
{
}

void PimDataProviderAgent::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId, const QString &path)
{
}

void PimDataProviderAgent::slotCalendarAdded(const Akonadi::Collection &collection)
{
}

void PimDataProviderAgent::slotCalendarUpdated(const Akonadi::Collection &collection)
{
}

void PimDataProviderAgent::slotCalendarRemoved(const Akonadi::Collection &collection)
{
}

void PimDataProviderAgent::slotEventAdded(const Item &item, const Collection &collection)
{
}

void PimDataProviderAgent::slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
}

void PimDataProviderAgent::slotEventRemoved(const Item &item)
{
}

void PimDataProviderAgent::slotEventMoved(const Akonadi::Item &item,
                                          const Akonadi::Collection &collectionSource,
                                          const Akonadi::Collection &collectionDestination)
{
}

void PimDataProviderAgent::insertServer(const AgentInstance &instance)
{
}

} // namespace Akonadi

AKONADI_AGENT_CORE_MAIN(Akonadi::PimDataProviderAgent)

#include "moc_pimdataprovideragent.cpp"
