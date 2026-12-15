// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <chrono>

#include <QByteArray>
#include <QHash>
#include <QMutex>
#include <optional>

namespace KRdp
{

// Tokens are issued on RDP session threads and consumed on the server thread.
// The RDP routing cookie is sent before TLS; a token alone must not replace
// authentication of the redirected connection.
class RoutingTokens
{
public:
    QByteArray issue(quint32 uid);
    std::optional<quint32> consume(const QByteArray &token);
    void revoke(const QByteArray &token);
    void setEnabled(bool enabled);

private:
    using Clock = std::chrono::steady_clock;
    void removeExpired(Clock::time_point now);

    QMutex m_mutex;
    bool m_enabled = false;
    struct Token {
        Clock::time_point expires;
        quint32 uid;
    };
    QHash<QByteArray, Token> m_tokens;
};

}
