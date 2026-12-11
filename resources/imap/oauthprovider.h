// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include <QStringView>

enum class ImapOAuthProvider {
    None,
    Gmail,
    Outlook,
};

[[nodiscard]] inline ImapOAuthProvider imapOAuthProvider(QStringView server)
{
    if (server.endsWith(u".gmail.com", Qt::CaseInsensitive) || server.endsWith(u".googlemail.com", Qt::CaseInsensitive)) {
        return ImapOAuthProvider::Gmail;
    }
    if (server.endsWith(u".outlook.com", Qt::CaseInsensitive) || server.endsWith(u".office365.com", Qt::CaseInsensitive)
        || server.endsWith(u".hotmail.com", Qt::CaseInsensitive)) {
        return ImapOAuthProvider::Outlook;
    }
    return ImapOAuthProvider::None;
}
