/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "calendarservermanager.h"
#include "calendarmanagementadaptor.h"
#include "calendarserver.h"
#include "helpers.h"

#include <Akonadi/AgentManager>
#include <Akonadi/ItemFetchScope>

#include <KConfigGroup>
#include <KSharedConfig>

using namespace Qt::Literals::StringLiterals;

namespace Akonadi
{
CalendarServerManager::CalendarServerManager(const QString &id, QObject *parent)
    : ManagerBase(QStringLiteral("org.pim.dataprovider.Calendar1.") + id, QStringLiteral("/org/pim/dataprovider/Calendar/"), parent)
{
    new CalendarManagementAdaptor(this);
}

PimDataProviderItemList CalendarServerManager::getCalendars() const
{
    PimDataProviderItemList result;
    for (const auto &server : mServers) {
        for (const auto &map : dynamic_cast<CalendarServer *>(server.get())->getCalendars()) {
            result.emplace_back(server->id(), map);
        }
    }
    return result;
}

bool CalendarServerManager::supportsInstance(const AgentInstance &instance)
{
    return Helpers::isResource(instance) && instance.type().mimeTypes().contains(KCalendarCore::Event::eventMimeType());
}

void CalendarServerManager::insertServer(const AgentInstance &instance)
{
    const QString serverId = extractUrl(instance);
    auto server = std::make_shared<CalendarServer>(serverId, instance.identifier());
    mServers.insert(instance.identifier(), server);
    connect(server.get(), &CalendarServer::serverFinishedLoading, this, &CalendarServerManager::slotServerFinishedLoading);
    mMonitor->setResourceMonitored(instance.identifier().toLatin1());
}

QString CalendarServerManager::extractUrl(const AgentInstance &instance)
{
    const KSharedConfigPtr config = KSharedConfig::openConfig(instance.identifier() + QStringLiteral("rc"));
    const KConfigGroup generalGroup(config, QStringLiteral("General"));
    const QStringList remoteUrls = generalGroup.readEntry("remoteUrls", QStringList());
    QString davUrl;

    for (const QString &serialized : remoteUrls) {
        const QStringList parts = serialized.split(u'|');
        if (parts.size() >= 3 && parts.at(1).compare("CalDav"_L1, Qt::CaseInsensitive) == 0 && !parts.at(2).isEmpty()) {
            Q_ASSERT(davUrl.isEmpty());
            davUrl = parts.at(2);
        }
    }
    return davUrl.isEmpty() ? instance.identifier() : davUrl;
}

} // namespace Akonadi

#include "moc_calendarservermanager.cpp"
