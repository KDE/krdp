// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "RoutingTokens.h"

#include <QMutexLocker>

#include <openssl/rand.h>

using namespace std::chrono_literals;

namespace KRdp
{

QByteArray RoutingTokens::issue()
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

    m_tokens.insert(token, now + 60s);
    return token;
}

bool RoutingTokens::consume(const QByteArray &token)
{
    QMutexLocker lock(&m_mutex);
    removeExpired(Clock::now());
    return m_tokens.remove(token) == 1;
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
        if (it.value() <= now) {
            it = m_tokens.erase(it);
        } else {
            ++it;
        }
    }
}

}
