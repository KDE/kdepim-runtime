/*
    SPDX-FileCopyrightText: 2008 Omat Holding B.V. <info@omat.nl>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "uidvalidityattribute.h"

#include <limits>

#include <QByteArray>

UidValidityAttribute::UidValidityAttribute(qint64 uidvalidity)
    : mUidValidity(uidvalidity)
{
}

void UidValidityAttribute::setUidValidity(qint64 uidvalidity)
{
    mUidValidity = uidvalidity;
}

qint64 UidValidityAttribute::uidValidity() const
{
    return mUidValidity;
}

QByteArray UidValidityAttribute::type() const
{
    static const QByteArray sType("uidvalidity");
    return sType;
}

Akonadi::Attribute *UidValidityAttribute::clone() const
{
    return new UidValidityAttribute(mUidValidity);
}

QByteArray UidValidityAttribute::serialized() const
{
    return QByteArray::number(mUidValidity);
}

void UidValidityAttribute::deserialize(const QByteArray &data)
{
    mUidValidity = data.toLongLong();
    // UIDVALIDITY is an unsigned 32-bit number (RFC 3501/9051). Older versions stored it
    // as a signed int, so values above INT_MAX ended up negative in the cache; repair them.
    if (mUidValidity < 0 && mUidValidity >= std::numeric_limits<qint32>::min()) {
        mUidValidity += Q_INT64_C(4294967296);
    }
}
