/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include <Akonadi/Item>
#include <QObject>

#include <QVariantMap>

namespace Akonadi
{
class PimDataProviderCollection : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id)

public:
    explicit PimDataProviderCollection(const QString &serverId, const Collection &collection, const QString &rootPath, QObject *parent = nullptr);
    ~PimDataProviderCollection() override;

    [[nodiscard]] QString id() const;

    virtual QVariantMap toQVariantMap() const = 0;

    virtual void addItem(const Item &item, [[maybe_unused]] const Collection &collection) = 0;
    virtual void updateItem(const Item &item, [[maybe_unused]] const QSet<QByteArray> &partIdentifiers) = 0;
    virtual void removeItem(const Item &item) = 0;

Q_SIGNALS:
    void collectionFinishedLoading(bool loadSucceeded, QVariantMap collectionMap);

protected:
    virtual void initItems(const Item::List &items) = 0;

    QString mId;

    const QString mServerId;
    const QString mRootPath;

private:
    void fetchInitialItems(const Collection &collection);
    void slotInitialItemsFetched(KJob *job);
};

}
