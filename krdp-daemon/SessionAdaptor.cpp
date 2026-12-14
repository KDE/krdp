// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
//
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "SessionAdaptor.h"
#include <QDBusError>

using namespace Qt::StringLiterals;

namespace KRdp
{

SessionAdaptor::SessionAdaptor(QObject *parent)
    : QObject(parent)
{
}

void SessionAdaptor::enqueueConnection(qintptr socket)
{
    QDBusUnixFileDescriptor fd;
    fd.giveFileDescriptor(socket);
    m_connections.enqueue(std::move(fd));
    Q_EMIT SessionAvailable();
}

QDBusUnixFileDescriptor SessionAdaptor::GetNextSession()
{
    if (m_connections.isEmpty()) {
        sendErrorReply(u"org.kde.krdpd.Error.NoPendingSessions"_s, u"No pending sessions"_s);
        return {};
    }
    return m_connections.dequeue();
}

}
