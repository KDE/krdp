// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <chrono>

#include <QByteArray>
#include <QHash>
#include <QMutex>

namespace KRdp
{

// Tokens are issued on RDP session threads and consumed on the server thread.
// The RDP routing cookie is sent before TLS; a token alone must not replace
// authentication of the redirected connection.
class RoutingTokens
{
public:
    QByteArray issue();
    bool consume(const QByteArray &token);
    void revoke(const QByteArray &token);
    void setEnabled(bool enabled);

private:
    using Clock = std::chrono::steady_clock;
    void removeExpired(Clock::time_point now);

    QMutex m_mutex;
    bool m_enabled = false;
    QHash<QByteArray, Clock::time_point> m_tokens;
};

}
