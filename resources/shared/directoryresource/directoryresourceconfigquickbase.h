// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include <Akonadi/AgentConfigurationQuickBase>
#include <KCoreConfigSkeleton>
#include <QUrl>
#include <qqmlregistration.h>

class DirectoryResourceConfigQuickBase : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the resource configuration plugin")
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY settingsChanged)
    Q_PROPERTY(bool pathEditable READ pathEditable NOTIFY settingsChanged)
    Q_PROPERTY(bool pathValid READ pathValid NOTIFY settingsChanged)
    Q_PROPERTY(bool readOnly READ readOnly WRITE setReadOnly NOTIFY settingsChanged)
    Q_PROPERTY(bool readOnlyEditable READ readOnlyEditable NOTIFY settingsChanged)

public:
    DirectoryResourceConfigQuickBase(const KSharedConfigPtr &config, const QString &identifier, KCoreConfigSkeleton *settings, QObject *parent);

    void load() override;
    [[nodiscard]] bool save() override;

    [[nodiscard]] QString path() const;
    void setPath(const QString &path);
    Q_INVOKABLE void setFolderUrl(const QUrl &url);
    [[nodiscard]] bool pathEditable() const;
    [[nodiscard]] bool pathValid() const;
    [[nodiscard]] bool readOnly() const;
    void setReadOnly(bool readOnly);
    [[nodiscard]] bool readOnlyEditable() const;

Q_SIGNALS:
    void settingsChanged();

private:
    [[nodiscard]] QString expandedPath() const;
    [[nodiscard]] bool forceReadOnly() const;
    void updateState();

    KCoreConfigSkeleton *const mSettings;
    QString mPath;
    bool mReadOnly = false;
};
