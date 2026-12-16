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
    Q_PROPERTY(QString name READ name)
    Q_PROPERTY(QString color READ color)

public:
    explicit PimDataProviderCollection(const QString &serverId, const Collection &collection, const QString &rootPath, QObject *parent = nullptr);
    ~PimDataProviderCollection() override;

    [[nodiscard]] QString id() const;

    /**
     * Return the display name of the collection
     * This property is optional
     */
    [[nodiscard]] QString name() const;
    /**
     * Return the color of the collection
     * The color is in the format HexArgb
     * This property is optional
     */
    [[nodiscard]] QString color() const;

    void setName(const QString &name);
    void setColor(const QString &color);

    QVariantMap toQVariantMap() const;

    virtual void addItem(const Item &item, [[maybe_unused]] const Collection &collection) = 0;
    virtual void updateItem(const Item &item, [[maybe_unused]] const QSet<QByteArray> &partIdentifiers) = 0;
    virtual void removeItem(const Item &item) = 0;

Q_SIGNALS:
    void collectionFinishedLoading(bool loadSucceeded, QVariantMap collectionMap);

protected:
    virtual void initItems(const Item::List &items) = 0;

    QString mId;
    QString mName;
    QString mColor;

    const QString mServerId;
    const QString mRootPath;

private:
    void fetchInitialItems(const Collection &collection);
    void slotInitialItemsFetched(KJob *job);
};

}
