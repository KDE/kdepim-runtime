// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "googleconfigquick.h"
#include "googlescopes.h"

#include <KGAPI/Account>
#include <KGAPI/AuthJob>
#include <KGAPI/Calendar/Calendar>
#include <KGAPI/Calendar/CalendarFetchJob>
#include <KGAPI/Tasks/TaskList>
#include <KGAPI/Tasks/TaskListFetchJob>
#include <KLocalizedString>

#include <qt6keychain/keychain.h>

using namespace KGAPI2;

GoogleConfigQuick::GoogleConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
    , mSettings(config, GoogleSettings::Option::NoOption)
{
    connect(&mSettings, &GoogleSettings::accountReady, this, [this](bool ready, const QString &error) {
        mAccount = ready ? mSettings.accountPtr() : AccountPtr();
        if (mAccount) {
            reloadCollections(Calendars, true);
        } else {
            mBusy = false;
            updateState(mSettings.account().isEmpty() ? QString() : error);
        }
    });
}

void GoogleConfigQuick::load()
{
    AgentConfigurationQuickBase::load();
    mSettings.load();
    mEnableRefresh = mSettings.enableIntervalCheck();
    mRefreshInterval = qBound(10, mSettings.intervalCheckTime(), 720);
    const auto today = QDate::currentDate();
    const auto date = QDate::fromString(mSettings.eventsSince(), Qt::ISODate);
    mEventsSince = (date.isValid() ? qBound(QDate(2000, 1, 1), date, today) : QDate(today.year() - 3, 1, 1)).startOfDay();
    mCollections[Calendars] = {.items = {}, .selected = mSettings.calendars()};
    mCollections[TaskLists] = {.items = {}, .selected = mSettings.taskLists()};
    Q_EMIT settingsChanged();
    Q_EMIT collectionsChanged();
    Q_EMIT selectionChanged();

    mBusy = true;
    updateState();
    mSettings.init();
}

bool GoogleConfigQuick::save()
{
    if (!canSave()) {
        return false;
    }

    if (mAccountNeedsStorage) {
        auto job = mSettings.storeAccount(mAccount);
        connect(job, &QKeychain::Job::finished, this, [this, job] {
            mSaving = false;
            if (job->error() != QKeychain::NoError) {
                updateState(i18nc("@info", "Could not save the Google account credentials in the system keychain: %1", job->errorString()));
                return;
            }

            mAccountNeedsStorage = false;
            updateState();
            Q_EMIT accountStored();
        });
        mSaving = true;
        updateState();
        job->start();
        return false;
    }

    mSettings.setAccount(accountName());
    mSettings.setCalendars(selectedCalendars());
    mSettings.setTaskLists(selectedTaskLists());
    mSettings.setEventsSince(mEventsSince.date().toString(Qt::ISODate));
    mSettings.setEnableIntervalCheck(mEnableRefresh);
    mSettings.setIntervalCheckTime(mRefreshInterval);
    if (!mSettings.save()) {
        updateState(i18nc("@info", "Could not save the Google account settings."));
        return false;
    }
    return AgentConfigurationQuickBase::save();
}

QString GoogleConfigQuick::accountName() const
{
    return mAccount ? mAccount->accountName() : mSettings.account();
}

bool GoogleConfigQuick::busy() const
{
    return mBusy;
}

bool GoogleConfigQuick::saving() const
{
    return mSaving;
}

QString GoogleConfigQuick::errorMessage() const
{
    return mErrorMessage;
}

bool GoogleConfigQuick::canSave() const
{
    return mAccount && !mAccount->accountName().isEmpty() && !mBusy && !mSaving;
}

void GoogleConfigQuick::updateState(const QString &error)
{
    mErrorMessage = error;
    Q_EMIT stateChanged();
    Q_EMIT enableOkButton(canSave());
}

void GoogleConfigQuick::configureAccount()
{
    if (mBusy || mSaving) {
        return;
    }
    authorize(AccountPtr::create());
}

void GoogleConfigQuick::authorize(const AccountPtr &account, FetchJob *retryJob, bool reloadBoth)
{
    mBusy = true;
    updateState(retryJob ? mErrorMessage : QString());
    for (const auto &scope : googleScopes()) {
        if (!account->scopes().contains(scope)) {
            account->addScope(scope);
        }
    }

    auto job = new AuthJob(account, mSettings.clientId(), mSettings.clientSecret(), this);
    job->setUsername(accountName());
    connect(job, &AuthJob::finished, this, [this, job, retryJob, reloadBoth] {
        job->deleteLater();
        if (job->error() != KGAPI2::NoError || !job->account() || job->account()->accountName().isEmpty()) {
            if (retryJob) {
                retryJob->deleteLater();
            }
            finishReload(job->errorString().isEmpty() ? i18nc("@info", "Could not sign in to the Google account.") : job->errorString(), reloadBoth);
            return;
        }

        const bool changedAccount = job->account()->accountName() != accountName();
        mAccount = job->account();
        mAccountNeedsStorage = true;
        if (retryJob && !changedAccount) {
            retryJob->setAccount(mAccount);
            retryJob->restart();
            return;
        }
        if (retryJob) {
            retryJob->deleteLater();
        }
        if (changedAccount) {
            mCollections[Calendars] = {};
            mCollections[TaskLists] = {};
            Q_EMIT collectionsChanged();
            Q_EMIT selectionChanged();
        }
        reloadCollections(Calendars, true);
    });
}

void GoogleConfigQuick::reload(CollectionType type)
{
    if (mAccount && !mBusy && !mSaving && (type == Calendars || type == TaskLists)) {
        mErrorMessage.clear();
        reloadCollections(type);
    }
}

void GoogleConfigQuick::reloadCollections(CollectionType type, bool reloadBoth)
{
    mBusy = true;
    updateState(mErrorMessage);

    FetchJob *job = type == Calendars ? static_cast<FetchJob *>(new CalendarFetchJob(mAccount, this)) : new TaskListFetchJob(mAccount, this);
    connect(job, &FetchJob::finished, this, [this, job, type, reloadBoth, retried = false](Job *) mutable {
        if (job->error() == KGAPI2::Unauthorized && !retried) {
            retried = true;
            authorize(mAccount, job, reloadBoth);
            return;
        }

        job->deleteLater();
        if (job->error() != KGAPI2::NoError && job->error() != KGAPI2::OK) {
            finishReload(job->errorString(), reloadBoth);
            return;
        }

        auto &collection = mCollections[type];
        const bool allSelected = !collection.loaded && (!mSettings.isReady() || accountName() != mSettings.account());
        QList<GoogleCollection> items;
        QStringList selected;
        const auto objects = job->items();
        const auto names = type == Calendars ? GoogleSettings::calendarDisplayNames(objects) : QHash<QString, QString>();
        for (const auto &object : objects) {
            const auto calendar = object.dynamicCast<Calendar>();
            const auto taskList = object.dynamicCast<TaskList>();
            const QString id = calendar ? calendar->uid() : taskList->uid();
            const QString title = calendar ? names.value(id) : taskList->title();
            items.append(GoogleCollection{id, title});
            if (allSelected || collection.selected.contains(id)) {
                selected.append(id);
            }
        }
        collection = {items, selected, true};
        Q_EMIT collectionsChanged();
        Q_EMIT selectionChanged();
        finishReload({}, reloadBoth);
    });
}

void GoogleConfigQuick::finishReload(const QString &error, bool reloadBoth)
{
    if (!error.isEmpty()) {
        if (!mErrorMessage.isEmpty()) {
            mErrorMessage += u'\n';
        }
        mErrorMessage += error;
    }
    if (reloadBoth) {
        reloadCollections(TaskLists);
    } else {
        mBusy = false;
        updateState(mErrorMessage);
    }
}

bool GoogleConfigQuick::hasAccount() const
{
    return bool(mAccount);
}

QList<GoogleCollection> GoogleConfigQuick::calendars() const
{
    return mCollections[Calendars].items;
}

QList<GoogleCollection> GoogleConfigQuick::taskLists() const
{
    return mCollections[TaskLists].items;
}

QStringList GoogleConfigQuick::selectedCalendars() const
{
    return mCollections[Calendars].selected;
}

QStringList GoogleConfigQuick::selectedTaskLists() const
{
    return mCollections[TaskLists].selected;
}

void GoogleConfigQuick::setSelected(CollectionType type, const QString &id, bool selected)
{
    if (type != Calendars && type != TaskLists) {
        return;
    }
    auto &selection = mCollections[type].selected;
    if (selected && !selection.contains(id)) {
        selection.append(id);
    } else if (!selected) {
        selection.removeAll(id);
    }
    Q_EMIT selectionChanged();
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(GoogleConfigQuickFactory, "googleconfigquick.json", GoogleConfigQuick, "org.kde.akonadi.googleconfig", "ConfigurationPage")

#include "googleconfigquick.moc"
#include "moc_googleconfigquick.cpp"
