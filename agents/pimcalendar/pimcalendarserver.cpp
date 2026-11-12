/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendarserver.h"
#include "serveradaptor.h"

#include <QDBusConnection>

namespace Akonadi
{
PimCalendarServer::PimCalendarServer(const QString &serverId, QObject *parent)
    : QObject(parent)
    , mServerId(serverId)
{
    new ServerAdaptor(this);

    const QString path = QStringLiteral("/org/kde/pim/calendar1/Servers/") + serverId;
    QDBusConnection::sessionBus().registerObject(path, this, QDBusConnection::ExportAdaptors);
}

PimCalendarServer::~PimCalendarServer() = default;

QString PimCalendarServer::id() const
{
    return mServerId;
}

QList<QVariantMap> PimCalendarServer::getCalendars() const
{
    return {};
}

} // namespace Akonadi

#include "moc_pimcalendarserver.cpp"
