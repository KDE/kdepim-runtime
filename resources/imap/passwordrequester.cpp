/*
    SPDX-FileCopyrightText: 2016 Daniel Vrátil <dvratil@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "passwordrequester.h"
#include "imapresource.h"
#include "settings.h"
#include <config-imap.h>

#include "gmailpasswordrequester.h"
#include "oauthprovider.h"
#include "outlookpasswordrequester.h"
#include "settingspasswordrequester.h"

namespace
{

XOAuthPasswordRequester *createXOAuthPasswordRequester(ImapResource *resource, QObject *parent)
{
    switch (imapOAuthProvider(resource->settings()->imapServer())) {
    case ImapOAuthProvider::Gmail:
        return new GmailPasswordRequester(resource, parent);
    case ImapOAuthProvider::Outlook:
        return new OutlookPasswordRequester(resource, parent);
    case ImapOAuthProvider::None:
        return nullptr;
    }
    return nullptr;
}

}

PasswordRequester::PasswordRequester(ImapResource *resource, QObject *parent)
    : PasswordRequesterInterface(parent)
    , mResource(resource)
{
}

PasswordRequester::~PasswordRequester() = default;

PasswordRequesterInterface *PasswordRequester::requesterImpl()
{
    const auto settings = mResource->settings();
    const bool isXOAuth = settings->authentication() == MailTransport::Transport::EnumAuthenticationType::XOAUTH2;
    const auto oauthServer = isXOAuth ? settings->imapServer() : QString();
    if (!mImpl || isXOAuth != mIsXOAuth || oauthServer != mOAuthServer) {
        if (mImpl) {
            mImpl->disconnect(this);
            mImpl->cancelPasswordRequests();
            mImpl->deleteLater();
        }
        mIsXOAuth = isXOAuth;
        mOAuthServer = oauthServer;
        if (isXOAuth) {
            mImpl = createXOAuthPasswordRequester(mResource, this);
        }
        if (!isXOAuth || !mImpl) {
            // Fallback to SettingsPasswordRequester even if XOAuth is configured, but we don't support
            // the provider as of now.
            mImpl = new SettingsPasswordRequester(mResource, this);
        }
        connect(mImpl, &PasswordRequesterInterface::done, this, &PasswordRequesterInterface::done);
    }

    return mImpl;
}

void PasswordRequester::cancelPasswordRequests()
{
    if (mImpl) {
        mImpl->cancelPasswordRequests();
    }
}

void PasswordRequester::requestPassword(RequestType request, const QString &serverError)
{
    requesterImpl()->requestPassword(request, serverError);
}

#include "moc_passwordrequester.cpp"
