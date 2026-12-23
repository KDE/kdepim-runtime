// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "googlesettings.h"

#include <Akonadi/AgentConfigurationQuickBase>
#include <QDateTime>
#include <QList>
#include <qqmlregistration.h>

namespace KGAPI2
{
class FetchJob;
}

struct GoogleCollection {
    Q_GADGET
    QML_VALUE_TYPE(googleCollection)
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString title MEMBER title CONSTANT)

public:
    QString id;
    QString title;
};

class GoogleConfigQuick : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the agent configuration factory")
    Q_PROPERTY(QString accountName READ accountName NOTIFY stateChanged)
    Q_PROPERTY(bool hasAccount READ hasAccount NOTIFY stateChanged)
    Q_PROPERTY(QList<GoogleCollection> calendars READ calendars NOTIFY collectionsChanged)
    Q_PROPERTY(QList<GoogleCollection> taskLists READ taskLists NOTIFY collectionsChanged)
    Q_PROPERTY(QStringList selectedCalendars READ selectedCalendars NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selectedTaskLists READ selectedTaskLists NOTIFY selectionChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY stateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged)
    Q_PROPERTY(bool enableRefresh MEMBER mEnableRefresh NOTIFY settingsChanged)
    Q_PROPERTY(int refreshInterval MEMBER mRefreshInterval NOTIFY settingsChanged)
    Q_PROPERTY(QDateTime eventsSince MEMBER mEventsSince NOTIFY settingsChanged)

public:
    enum CollectionType {
        Calendars,
        TaskLists,
    };
    Q_ENUM(CollectionType)

    GoogleConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent);

    void load() override;
    [[nodiscard]] bool save() override;

    [[nodiscard]] QString accountName() const;
    [[nodiscard]] bool busy() const;
    [[nodiscard]] bool saving() const;
    [[nodiscard]] QString errorMessage() const;
    Q_INVOKABLE void configureAccount();
    Q_INVOKABLE void reload(CollectionType type);
    [[nodiscard]] bool hasAccount() const;
    [[nodiscard]] QList<GoogleCollection> calendars() const;
    [[nodiscard]] QList<GoogleCollection> taskLists() const;
    [[nodiscard]] QStringList selectedCalendars() const;
    [[nodiscard]] QStringList selectedTaskLists() const;
    Q_INVOKABLE void setSelected(CollectionType type, const QString &id, bool selected);

Q_SIGNALS:
    void stateChanged();
    void settingsChanged();
    void collectionsChanged();
    void selectionChanged();
    void accountStored();

private:
    struct CollectionSelection {
        QList<GoogleCollection> items;
        QStringList selected;
        bool loaded = false;
    };

    void updateState(const QString &error = {});
    void reloadCollections(CollectionType type, bool reloadBoth = false);
    void authorize(const KGAPI2::AccountPtr &account, KGAPI2::FetchJob *retryJob = nullptr, bool reloadBoth = false);
    void finishReload(const QString &error, bool reloadBoth);
    bool canSave() const;

    GoogleSettings mSettings;
    KGAPI2::AccountPtr mAccount;
    CollectionSelection mCollections[2];
    bool mAccountNeedsStorage = false;
    bool mBusy = false;
    bool mSaving = false;
    QString mErrorMessage;
    bool mEnableRefresh = false;
    int mRefreshInterval = 60;
    QDateTime mEventsSince;
};
