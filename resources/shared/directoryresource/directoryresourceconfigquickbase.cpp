// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "directoryresourceconfigquickbase.h"

#include <KShell>

#include <QFileInfo>

using namespace Qt::StringLiterals;

DirectoryResourceConfigQuickBase::DirectoryResourceConfigQuickBase(const KSharedConfigPtr &config,
                                                                   const QString &identifier,
                                                                   KCoreConfigSkeleton *settings,
                                                                   QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
    , mSettings(settings)
{
    mSettings->setParent(this);
}

void DirectoryResourceConfigQuickBase::load()
{
    AgentConfigurationQuickBase::load();
    mSettings->load();
    mPath = mSettings->findItem(u"Path"_s)->property().toString();
    mReadOnly = mSettings->findItem(u"ReadOnly"_s)->property().toBool();
    updateState();
}

bool DirectoryResourceConfigQuickBase::save()
{
    if (!pathValid()) {
        return false;
    }
    if (pathEditable()) {
        mSettings->findItem(u"Path"_s)->setProperty(expandedPath());
    }
    if (auto item = mSettings->findItem(u"ReadOnly"_s); !item->isImmutable()) {
        item->setProperty(readOnly());
    }
    return mSettings->save() && AgentConfigurationQuickBase::save();
}

QString DirectoryResourceConfigQuickBase::path() const
{
    return mPath;
}

void DirectoryResourceConfigQuickBase::setPath(const QString &path)
{
    if (!pathEditable() || mPath == path) {
        return;
    }
    mPath = path;
    updateState();
}

void DirectoryResourceConfigQuickBase::setFolderUrl(const QUrl &url)
{
    if (url.isLocalFile()) {
        setPath(url.toLocalFile());
    }
}

bool DirectoryResourceConfigQuickBase::pathEditable() const
{
    return !mSettings->findItem(u"Path"_s)->isImmutable();
}

bool DirectoryResourceConfigQuickBase::pathValid() const
{
    // The resource creates missing directories
    const QFileInfo info(expandedPath());
    return info.isAbsolute() && (!info.exists() || info.isDir());
}

bool DirectoryResourceConfigQuickBase::readOnly() const
{
    return mReadOnly || forceReadOnly();
}

void DirectoryResourceConfigQuickBase::setReadOnly(bool readOnly)
{
    if (!readOnlyEditable() || mReadOnly == readOnly) {
        return;
    }
    mReadOnly = readOnly;
    updateState();
}

bool DirectoryResourceConfigQuickBase::readOnlyEditable() const
{
    return !mSettings->findItem(u"ReadOnly"_s)->isImmutable() && !forceReadOnly();
}

QString DirectoryResourceConfigQuickBase::expandedPath() const
{
    return KShell::tildeExpand(mPath.trimmed());
}

bool DirectoryResourceConfigQuickBase::forceReadOnly() const
{
    const QFileInfo info(expandedPath());
    return info.isDir() && !info.isWritable();
}

void DirectoryResourceConfigQuickBase::updateState()
{
    Q_EMIT settingsChanged();
    Q_EMIT enableOkButton(pathValid());
}

#include "moc_directoryresourceconfigquickbase.cpp"
