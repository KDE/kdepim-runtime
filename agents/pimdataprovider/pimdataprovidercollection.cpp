/*
    SPDX-FileCopyrightText: 2026 Kenny Lorin <kenny.lorin@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimdataprovidercollection.h"

namespace Akonadi
{
PimDataProviderCollection::PimDataProviderCollection(const Collection &collection, QObject *parent)
    : QObject(parent)
    , mId(collection.remoteId())
{
}

QString PimDataProviderCollection::id() const
{
    return mId;
}

}
