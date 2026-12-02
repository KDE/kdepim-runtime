/*
    SPDX-FileCopyrightText: 2009 Grégory Oestreicher <greg@kamago.net>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "config-kdepim-runtime.h"
#include "ui_configwidget.h"

#include <Akonadi/AgentConfigurationBase>
#include <KDAV/Enums>
#include <QList>
#include <QString>
#include <utility>

class KConfigDialogManager;
class Settings;
class QStandardItemModel;
#if HAVE_ACTIVITY_SUPPORT
namespace PimCommonActivities
{
class ConfigureActivitiesWidget;
}
#endif

class ConfigWidget : public QWidget
{
    Q_OBJECT

public:
    /**
     * Constructor
     * @param settings The settings
     * @param parent The parent widget
     */
    explicit ConfigWidget(Settings &settings, QWidget *parent = nullptr);
    ~ConfigWidget() override;

    void setPassword(const QString &password);

    void loadSettings();
    void saveSettings() const;

#if HAVE_ACTIVITY_SUPPORT
    [[nodiscard]] Akonadi::AgentConfigurationBase::ActivitySettings activitiesSettings() const;
    void setActivitiesSettings(const Akonadi::AgentConfigurationBase::ActivitySettings &activitiesSettings);
#endif

Q_SIGNALS:
    void okEnabled(bool enabled);

private:
    void onSyncRangeStartTypeChanged();
    void checkUserInput();
    void onAddButtonClicked();
    void onSearchButtonClicked();
    void onRemoveButtonClicked();
    void onEditButtonClicked();
    void checkConfiguredUrlsButtonsState();

    void addModelRow(KDAV::Protocol protocol, const QString &url);
    void insertModelRow(int index, KDAV::Protocol protocol, const QString &url);

    Settings &mSettings;
    Ui::ConfigWidget mUi;
    KConfigDialogManager *mManager = nullptr;
    QList<std::pair<QString, KDAV::Protocol>> mAddedUrls;
    QList<std::pair<QString, KDAV::Protocol>> mRemovedUrls;
    QStandardItemModel *const mModel;
#if HAVE_ACTIVITY_SUPPORT
    PimCommonActivities::ConfigureActivitiesWidget *const mConfigureActivitiesWidget;
#endif
};
