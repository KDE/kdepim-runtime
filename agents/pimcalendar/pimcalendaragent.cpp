/*
SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendaragent.h"
#include "managementadaptor.h"
#include "pimcalendarserver.h"

#include <QDBusConnection>

namespace Akonadi
{
PimCalendarAgent::PimCalendarAgent(const QString &id)
    : AgentBase(id)
{
    registerPimCalendarDBusTypes();

    new ManagementAdaptor(this);

    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/kde/pim/calendar1/Management"), this, QDBusConnection::ExportAdaptors);

    const QString service = QStringLiteral("org.kde.pim.calendar1.") + id;
    QDBusConnection::sessionBus().registerService(service);
}

QList<QVariantMap> PimCalendarAgent::getServers() const
{
    return {};
}

PimCalendarItemList PimCalendarAgent::getCalendars() const
{
    return {};
}

void PimCalendarAgent::slotServerAdded(const Akonadi::AgentInstance &instance)
{
}

void PimCalendarAgent::slotServerRemoved(const Akonadi::AgentInstance &instance)
{
}

void PimCalendarAgent::slotServerFinishedLoading(bool loadSucceeded, const QString &serverId, const QString &path)
{
}

void PimCalendarAgent::slotCalendarAdded(const Akonadi::Collection &collection)
{
}

void PimCalendarAgent::slotCalendarUpdated(const Akonadi::Collection &collection)
{
}

void PimCalendarAgent::slotCalendarRemoved(const Akonadi::Collection &collection)
{
}

void PimCalendarAgent::slotEventAdded(const Item &item, const Collection &collection)
{
}

void PimCalendarAgent::slotEventUpdated(const Item &item, const QSet<QByteArray> &partIdentifiers)
{
}

void PimCalendarAgent::slotEventRemoved(const Item &item)
{
}

void PimCalendarAgent::slotEventMoved(const Akonadi::Item &item, const Akonadi::Collection &collectionSource, const Akonadi::Collection &collectionDestination)
{
}

void PimCalendarAgent::insertServer(const AgentInstance &instance)
{
}

} // namespace Akonadi

AKONADI_AGENT_CORE_MAIN(Akonadi::PimCalendarAgent)

#include "moc_pimcalendaragent.cpp"
