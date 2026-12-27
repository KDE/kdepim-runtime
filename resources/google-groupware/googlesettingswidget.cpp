/*
    SPDX-FileCopyrightText: 2013 Daniel Vrátil <dvratil@redhat.com>
    SPDX-FileCopyrightText: 2020 Igor Poboiko <igor.poboiko@gmail.com>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "googlesettingswidget.h"
#include "generichandler.h"
#include "googleresource_debug.h"
#include "googlescopes.h"

#include <KGAPI/Account>
#include <KGAPI/AuthJob>
#include <KGAPI/Calendar/Calendar>
#include <KGAPI/Calendar/CalendarFetchJob>
#include <KGAPI/Tasks/TaskList>
#include <KGAPI/Tasks/TaskListFetchJob>
#include <KLocalization>
#include <KMessageBox>

#include <qt6keychain/keychain.h>

#include <memory>

using namespace QKeychain;
using namespace KGAPI2;

namespace
{
QStringList checkedIds(const QListWidget *list)
{
    QStringList selected;
    for (int i = 0; i < list->count(); ++i) {
        const auto item = list->item(i);
        if (item->checkState() == Qt::Checked) {
            selected.append(item->data(Qt::UserRole).toString());
        }
    }
    return selected;
}
}

GoogleSettingsWidget::GoogleSettingsWidget(GoogleSettings &settings, const QString &identifier, QWidget *parent)
    : QWidget(parent)
    , m_settings(settings)
    , m_identifier(identifier)
{
    auto mainLayout = new QVBoxLayout(this);

    auto mainWidget = new QWidget(this);
    mainLayout->addWidget(mainWidget);
    setupUi(mainWidget);

    KLocalization::setupSpinBoxFormatString(refreshSpinBox, ki18np("%v minute", "%v minutes"));
    enableRefresh->setChecked(m_settings.enableIntervalCheck());
    refreshSpinBox->setEnabled(m_settings.enableIntervalCheck());
    refreshSpinBox->setValue(m_settings.intervalCheckTime());

    eventsLimitCombo->setMaximumDate(QDate::currentDate());
    eventsLimitCombo->setMinimumDate(QDate::fromString(QStringLiteral("2000-01-01"), Qt::ISODate));
    eventsLimitCombo->setOptions(KDateComboBox::EditDate | KDateComboBox::SelectDate | KDateComboBox::DatePicker | KDateComboBox::WarnOnInvalid);
    if (m_settings.eventsSince().isEmpty()) {
        const QString ds = QStringLiteral("%1-01-01").arg(QString::number(QDate::currentDate().year() - 3));
        eventsLimitCombo->setDate(QDate::fromString(ds, Qt::ISODate));
    } else {
        eventsLimitCombo->setDate(QDate::fromString(m_settings.eventsSince(), Qt::ISODate));
    }
    connect(reloadCalendarsBtn, &QPushButton::clicked, this, &GoogleSettingsWidget::slotReloadCalendars);
    connect(reloadTaskListsBtn, &QPushButton::clicked, this, &GoogleSettingsWidget::slotReloadTaskLists);
    connect(configureBtn, &QPushButton::clicked, this, &GoogleSettingsWidget::configureAccount);
    if (m_settings.isReady()) {
        m_account = m_settings.accountPtr();
    }
    connect(&m_settings, &GoogleSettings::accountReady, this, [this](bool ready) {
        if (ready) {
            m_account = m_settings.accountPtr();
            accountChanged();
        }
    });
    QMetaObject::invokeMethod(this, &GoogleSettingsWidget::accountChanged, Qt::QueuedConnection);
}

GoogleSettingsWidget::~GoogleSettingsWidget()
{
}

bool GoogleSettingsWidget::handleError(KGAPI2::Job *job)
{
    if (job->error() != KGAPI2::Unauthorized || job->property("_googleAuthRetried").toBool()) {
        job->deleteLater();
    }
    if ((job->error() == KGAPI2::NoError) || (job->error() == KGAPI2::OK)) {
        return true;
    }

    if (job->error() == KGAPI2::Unauthorized && !job->property("_googleAuthRetried").toBool()) {
        job->setProperty("_googleAuthRetried", true);
        qWarning() << job << job->errorString();
        const QList<QUrl> resourceScopes = googleScopes();
        for (const QUrl &scope : resourceScopes) {
            if (!m_account->scopes().contains(scope)) {
                m_account->addScope(scope);
            }
        }

        auto authJob = new AuthJob(m_account, m_settings.clientId(), m_settings.clientSecret(), this);
        authJob->setProperty(JOB_PROPERTY, QVariant::fromValue(job));
        connect(authJob, &AuthJob::finished, this, &GoogleSettingsWidget::slotAuthJobFinished);

        return false;
    }

    KMessageBox::error(this, job->errorString());
    return false;
}

void GoogleSettingsWidget::accountChanged()
{
    Q_EMIT okEnabled(m_account && !m_account->accountName().isEmpty());
    if (!m_account) {
        accountLabel->setText(i18n("<b>Not configured</b>"));
        calendarsList->setDisabled(true);
        reloadCalendarsBtn->setDisabled(true);
        calendarsList->clear();
        taskListsList->setDisabled(true);
        reloadTaskListsBtn->setDisabled(true);
        taskListsList->clear();
        return;
    }
    accountLabel->setText(QStringLiteral("<b>%1</b>").arg(m_account->accountName().toHtmlEscaped()));
    calendarsList->clear();
    taskListsList->clear();
    slotReloadCalendars();
    slotReloadTaskLists();
}

void GoogleSettingsWidget::configureAccount()
{
    Q_EMIT okEnabled(false);
    configureBtn->setEnabled(false);
    auto account = AccountPtr::create();
    account->setScopes(googleScopes());
    auto authJob = new AuthJob(account, m_settings.clientId(), m_settings.clientSecret(), this);
    authJob->setUsername(m_account ? m_account->accountName() : QString());
    connect(authJob, &AuthJob::finished, this, &GoogleSettingsWidget::slotAuthJobFinished);
}

void GoogleSettingsWidget::slotAuthJobFinished(KGAPI2::Job *job)
{
    job->deleteLater();
    configureBtn->setEnabled(true);
    auto otherJob = job->property(JOB_PROPERTY).value<KGAPI2::Job *>();
    if (job->error() != KGAPI2::NoError) {
        if (otherJob) {
            otherJob->deleteLater();
        }
        Q_EMIT okEnabled(m_account && !m_account->accountName().isEmpty());
        KMessageBox::error(this, job->errorString());
        return;
    }
    m_account = static_cast<AuthJob *>(job)->account();
    if (otherJob) {
        otherJob->setAccount(m_account);
        otherJob->restart();
    } else {
        accountChanged();
    }
}

bool GoogleSettingsWidget::saveSettings()
{
    if (!m_account || m_account->accountName().isEmpty()) {
        Q_EMIT okEnabled(false);
        return false;
    }

    const bool sameAccount = m_account->accountName() == m_settings.account();
    // AgentConfigurationBase::save() must return the result before the dialog closes.
    std::unique_ptr<WritePasswordJob> writeJob(m_settings.storeAccount(m_account));
    writeJob->setAutoDelete(false);
    QEventLoop loop;
    connect(writeJob.get(), &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    writeJob->start();
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (writeJob->error()) {
        KMessageBox::error(this, i18nc("@info", "Could not save the Google account credentials in the system keychain: %1", writeJob->errorString()));
        return false;
    }

    m_settings.setEnableIntervalCheck(enableRefresh->isChecked());
    m_settings.setIntervalCheckTime(refreshSpinBox->value());
    if (calendarsList->isEnabled() || !sameAccount) {
        m_settings.setCalendars(checkedIds(calendarsList));
    }
    if (taskListsList->isEnabled() || !sameAccount) {
        m_settings.setTaskLists(checkedIds(taskListsList));
    }
    if (eventsLimitCombo->isValid()) {
        m_settings.setEventsSince(eventsLimitCombo->date().toString(Qt::ISODate));
    }
    return m_settings.save();
}

void GoogleSettingsWidget::slotReloadCalendars()
{
    calendarsList->setDisabled(true);
    reloadCalendarsBtn->setDisabled(true);

    if (!m_account) {
        return;
    }

    auto fetchJob = new CalendarFetchJob(m_account, this);
    connect(fetchJob, &CalendarFetchJob::finished, this, [this](KGAPI2::Job *job) {
        if (!handleError(job) || !m_account) {
            calendarsList->setEnabled(false);
            reloadCalendarsBtn->setEnabled(false);
            return;
        }

        const ObjectsList objects = qobject_cast<FetchJob *>(job)->items();

        const auto names = GoogleSettings::calendarDisplayNames(objects);
        const bool reload = calendarsList->count() > 0;
        const bool newAccount = !m_settings.isReady() || m_account->accountName() != m_settings.account();
        const auto selected = reload ? checkedIds(calendarsList) : m_settings.calendars();
        calendarsList->clear();
        for (const ObjectPtr &object : objects) {
            const CalendarPtr calendar = object.dynamicCast<Calendar>();

            auto item = new QListWidgetItem(names.value(calendar->uid()));
            item->setData(Qt::UserRole, calendar->uid());
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(((!reload && newAccount) || selected.contains(calendar->uid())) ? Qt::Checked : Qt::Unchecked);
            calendarsList->addItem(item);
        }

        calendarsList->setEnabled(true);
        reloadCalendarsBtn->setEnabled(true);
    });
}

void GoogleSettingsWidget::slotReloadTaskLists()
{
    if (!m_account) {
        return;
    }

    taskListsList->setDisabled(true);
    reloadTaskListsBtn->setDisabled(true);

    auto job = new TaskListFetchJob(m_account, this);
    connect(job, &TaskListFetchJob::finished, this, [this](KGAPI2::Job *job) {
        if (!handleError(job) || !m_account) {
            taskListsList->setDisabled(true);
            reloadTaskListsBtn->setDisabled(true);
            return;
        }

        const ObjectsList objects = qobject_cast<FetchJob *>(job)->items();

        const bool reload = taskListsList->count() > 0;
        const bool newAccount = !m_settings.isReady() || m_account->accountName() != m_settings.account();
        const auto selected = reload ? checkedIds(taskListsList) : m_settings.taskLists();
        taskListsList->clear();
        for (const ObjectPtr &object : objects) {
            const TaskListPtr taskList = object.dynamicCast<TaskList>();

            auto item = new QListWidgetItem(taskList->title());
            item->setData(Qt::UserRole, taskList->uid());
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(((!reload && newAccount) || selected.contains(taskList->uid())) ? Qt::Checked : Qt::Unchecked);
            taskListsList->addItem(item);
        }

        taskListsList->setEnabled(true);
        reloadTaskListsBtn->setEnabled(true);
    });
}

#include "moc_googlesettingswidget.cpp"
