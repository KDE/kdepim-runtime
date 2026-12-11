// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include "settings.h"

#include <Akonadi/AgentConfigurationQuickBase>
#include <QUrl>
#include <qqmlregistration.h>

class ContactsConfigQuick : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the agent configuration factory")
    Q_PROPERTY(bool pathEditable READ pathEditable NOTIFY settingsChanged)
    Q_PROPERTY(QUrl folderUrl READ folderUrl NOTIFY settingsChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY settingsChanged)
    Q_PROPERTY(bool readOnlyEditable READ readOnlyEditable NOTIFY settingsChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY settingsChanged)

public:
    ContactsConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent);

    void load() override;
    [[nodiscard]] bool save() override;

    [[nodiscard]] bool pathEditable() const;
    [[nodiscard]] QUrl folderUrl() const;
    Q_INVOKABLE void selectFolder(const QUrl &folder);
    [[nodiscard]] bool readOnly() const;
    void setReadOnly(bool readOnly);
    [[nodiscard]] bool readOnlyEditable() const;
    [[nodiscard]] QString errorMessage() const;

Q_SIGNALS:
    void settingsChanged();

private:
    [[nodiscard]] bool forceReadOnly() const;
    [[nodiscard]] QString validate() const;
    void updateValidation();

    ContactsResourceSettings mSettings;
    QString mPath;
    bool mReadOnly = false;
    QString mErrorMessage;
};
