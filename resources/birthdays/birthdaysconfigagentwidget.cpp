/*
    SPDX-FileCopyrightText: 2003 Cornelius Schumacher <schumacher@kde.org>
    SPDX-FileCopyrightText: 2009 Volker Krause <vkrause@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "birthdaysconfigagentwidget.h"
#include "settings.h"
#include <KConfigDialogManager>
#include <KLocalization>
#include <KLocalizedString>
#include <KSharedConfig>
#if HAVE_ACTIVITY_SUPPORT
#include <PimCommonActivities/ActivitiesBaseManager>
#include <PimCommonActivities/ConfigureActivitiesWidget>
#include <QTabWidget>
#endif
using namespace Qt::Literals;

BirthdaysConfigAgentWidget::BirthdaysConfigAgentWidget(const KSharedConfigPtr &config, QWidget *parent, const QVariantList &args)
    : Akonadi::AgentConfigurationBase(config, parent, args)
#if HAVE_ACTIVITY_SUPPORT
    , mConfigureActivitiesWidget(new PimCommonActivities::ConfigureActivitiesWidget(parent))
#endif
{
    // setWindowIcon(QIcon::fromTheme(QStringLiteral("view-calendar-birthday")));

    Settings::instance(config);

#if HAVE_ACTIVITY_SUPPORT
    auto tabWidget = new QTabWidget(parent);
    parent->layout()->addWidget(tabWidget);
    auto mainWidget = new QWidget(tabWidget);
    ui.setupUi(mainWidget);
    tabWidget->addTab(mainWidget, i18n("General"));
    tabWidget->addTab(mConfigureActivitiesWidget, i18n("Activities"));
#else
    auto mainWidget = new QWidget(parent);
    ui.setupUi(mainWidget);
    parent->layout()->addWidget(mainWidget);
#endif

    mManager = new KConfigDialogManager(mainWidget, Settings::self());
    mManager->updateWidgets();
    KLocalization::setupSpinBoxFormatString(ui.kcfg_AlarmDays, ki18np("%v day", "%v days"));

    // clean up old config data
    config->group(u"BirthdaysSettingsDialog"_s).deleteEntry("Size");
}

BirthdaysConfigAgentWidget::~BirthdaysConfigAgentWidget() = default;

void BirthdaysConfigAgentWidget::load()
{
    const QStringList categories = Settings::self()->filterCategories();
    ui.FilterCategories->setSelectionFromStringList(categories);
#if HAVE_ACTIVITY_SUPPORT
    setActivitiesSettings(restoreActivitiesSettings());
#endif
}

bool BirthdaysConfigAgentWidget::save() const
{
    mManager->updateSettings();

    Settings::self()->setFilterCategories(ui.FilterCategories->tagToStringList());
    Settings::self()->save();
#if HAVE_ACTIVITY_SUPPORT
    saveActivitiesSettings(activitiesSettings());
#endif
    return true;
}

#if HAVE_ACTIVITY_SUPPORT
Akonadi::AgentConfigurationBase::ActivitySettings BirthdaysConfigAgentWidget::activitiesSettings() const
{
    const PimCommonActivities::ActivitiesBaseManager::ActivitySettings settings = mConfigureActivitiesWidget->activitiesSettings();
    return {settings.enabled, settings.activities};
}

void BirthdaysConfigAgentWidget::setActivitiesSettings(const Akonadi::AgentConfigurationBase::ActivitySettings &activitiesSettings)
{
    PimCommonActivities::ActivitiesBaseManager::ActivitySettings settings;
    settings.enabled = activitiesSettings.enabled;
    settings.activities = activitiesSettings.activities;
    mConfigureActivitiesWidget->setActivitiesSettings(settings);
}
#endif

#include "moc_birthdaysconfigagentwidget.cpp"
