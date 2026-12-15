// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "RoutingTokens.h"

#include <QMutexLocker>

#include <openssl/rand.h>

using namespace std::chrono_literals;

namespace KRdp
{

QByteArray RoutingTokens::issue(quint32 uid)
{
    QMutexLocker lock(&m_mutex);
    const auto now = Clock::now();
    removeExpired(now);
    // Bound the memory used by clients that authenticate but never reconnect.
    if (!m_enabled || m_tokens.size() >= 1024) {
        return {};
    }

    QByteArray random(32, Qt::Uninitialized);
    QByteArray token;
    do {
        if (RAND_bytes(reinterpret_cast<unsigned char *>(random.data()), random.size()) != 1) {
            return {};
        }
        token = random.toHex();
    } while (m_tokens.contains(token));

    m_tokens.insert(token, {now + 60s, uid});
    return token;
}

std::optional<quint32> RoutingTokens::consume(const QByteArray &token)
{
    QMutexLocker lock(&m_mutex);
    removeExpired(Clock::now());
    const auto it = m_tokens.find(token);
    if (it == m_tokens.end()) {
        return std::nullopt;
    }
    const auto uid = it->uid;
    m_tokens.erase(it);
    return uid;
}

void RoutingTokens::revoke(const QByteArray &token)
{
    QMutexLocker lock(&m_mutex);
    m_tokens.remove(token);
}

void RoutingTokens::setEnabled(bool enabled)
{
    QMutexLocker lock(&m_mutex);
    m_enabled = enabled;
    if (!enabled) {
        m_tokens.clear();
    }
}

void RoutingTokens::removeExpired(Clock::time_point now)
{
    auto it = m_tokens.begin();
    while (it != m_tokens.end()) {
        if (it->expires <= now) {
            it = m_tokens.erase(it);
        } else {
            ++it;
        }
    }
}

}
