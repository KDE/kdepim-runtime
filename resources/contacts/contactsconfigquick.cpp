// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "contactsconfigquick.h"

#include <KLocalizedString>
#include <KShell>

#include <QFileInfo>

ContactsConfigQuick::ContactsConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
    , mSettings(config)
{
}

void ContactsConfigQuick::load()
{
    AgentConfigurationQuickBase::load();
    mSettings.load();
    mPath = KShell::tildeExpand(mSettings.path());
    mReadOnly = mSettings.readOnly();

    updateValidation();
}

bool ContactsConfigQuick::save()
{
    updateValidation();
    if (!mErrorMessage.isEmpty()) {
        return false;
    }

    mSettings.setPath(mPath);
    mSettings.setReadOnly(readOnly());
    if (!mSettings.save()) {
        mErrorMessage = i18nc("@info", "Could not save the Personal Contacts settings.");
        Q_EMIT settingsChanged();
        return false;
    }

    return AgentConfigurationQuickBase::save();
}

bool ContactsConfigQuick::pathEditable() const
{
    return !mSettings.isPathImmutable();
}

QUrl ContactsConfigQuick::folderUrl() const
{
    const QFileInfo folder(mPath);
    return folder.isDir() ? QUrl::fromLocalFile(folder.absoluteFilePath()) : QUrl();
}

void ContactsConfigQuick::selectFolder(const QUrl &folder)
{
    const auto path = folder.toLocalFile();
    if (pathEditable() && folder.isLocalFile() && mPath != path) {
        mPath = path;
        updateValidation();
    }
}

bool ContactsConfigQuick::readOnly() const
{
    return mReadOnly || forceReadOnly();
}

void ContactsConfigQuick::setReadOnly(bool readOnly)
{
    if (readOnlyEditable() && mReadOnly != readOnly) {
        mReadOnly = readOnly;
        updateValidation();
    }
}

bool ContactsConfigQuick::readOnlyEditable() const
{
    return !mSettings.isReadOnlyImmutable() && !forceReadOnly();
}

bool ContactsConfigQuick::forceReadOnly() const
{
    const QFileInfo folder(mPath);
    return folder.isDir() && !folder.isWritable();
}

QString ContactsConfigQuick::errorMessage() const
{
    return mErrorMessage;
}

QString ContactsConfigQuick::validate() const
{
    const QFileInfo folder(mPath);
    if (!folder.isAbsolute() || !folder.isDir() || !folder.isReadable() || !folder.isExecutable()) {
        return i18nc("@info", "Select an existing folder you can open.");
    }
    if (!folder.isWritable() && mSettings.isReadOnlyImmutable() && !mSettings.readOnly()) {
        return i18nc("@info", "Select a writable folder. Read-only mode is disabled by the configuration.");
    }
    return {};
}

void ContactsConfigQuick::updateValidation()
{
    mErrorMessage = validate();
    Q_EMIT settingsChanged();
    Q_EMIT enableOkButton(mErrorMessage.isEmpty());
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(ContactsConfigQuickFactory,
                                  "contactsconfigquick.json",
                                  ContactsConfigQuick,
                                  "org.kde.akonadi.contactsconfig",
                                  "ConfigurationPage")

#include "contactsconfigquick.moc"
#include "moc_contactsconfigquick.cpp"
