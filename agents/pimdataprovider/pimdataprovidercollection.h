/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <Akonadi/Item>
#include <QObject>

namespace Akonadi
{
class PimDataProviderCollection : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id)

public:
    explicit PimDataProviderCollection(const Collection &collection, QObject *parent = nullptr);

    [[nodiscard]] QString id() const;

    virtual QVariantMap toQVariantMap(const QString &rootPath) const = 0;

    virtual void addItem(const Item &item, [[maybe_unused]] const Collection &collection) = 0;
    virtual void updateItem(const Item &item, [[maybe_unused]] const QSet<QByteArray> &partIdentifiers) = 0;
    virtual void removeItem(const Item &item) = 0;

Q_SIGNALS:
    void calendarFinishedLoading(bool loadSucceeded, QVariantMap calendarMap);

protected:
    QString mId;
};

}
