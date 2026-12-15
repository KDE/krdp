// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
//
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "SessionAdaptor.h"
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusReply>

using namespace Qt::StringLiterals;

namespace KRdp
{

SessionAdaptor::SessionAdaptor(const QDBusConnection &bus, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
{
    if (!m_bus.connect(u"org.freedesktop.DBus"_s,
                       u"/org/freedesktop/DBus"_s,
                       u"org.freedesktop.DBus"_s,
                       u"NameOwnerChanged"_s,
                       this,
                       SLOT(onNameOwnerChanged(QString, QString, QString)))) {
        qWarning() << "Failed to watch D-Bus clients:" << m_bus.lastError().message();
    }
}

void SessionAdaptor::onNameOwnerChanged(const QString &name, const QString &, const QString &newOwner)
{
    if (name.startsWith(QLatin1Char(':')) && newOwner.isEmpty()) {
        m_receivers.remove(name);
    }
}

void SessionAdaptor::enqueueConnection(qintptr socket, quint32 uid)
{
    QDBusUnixFileDescriptor fd;
    fd.giveFileDescriptor(socket);
    m_connections[uid].enqueue(std::move(fd));
    for (auto it = m_receivers.cbegin(); it != m_receivers.cend(); ++it) {
        if (it.value() == uid) {
            if (!m_bus.send(QDBusMessage::createTargetedSignal(it.key(), u"/Sessions"_s, u"org.kde.krdpd.Sessions"_s, u"SessionAvailable"_s))) {
                qWarning() << "Failed to notify D-Bus client:" << m_bus.lastError().message();
            }
        }
    }
}

QDBusUnixFileDescriptor SessionAdaptor::GetNextSession()
{
    const auto uid = callerUid();
    if (!uid) {
        return {};
    }
    auto it = m_connections.find(*uid);
    if (it == m_connections.end()) {
        sendErrorReply(u"org.kde.krdpd.Error.NoPendingSessions"_s, u"No pending sessions"_s);
        return {};
    }
    auto fd = it->dequeue();
    if (it->isEmpty()) {
        m_connections.erase(it);
    }
    return fd;
}

void SessionAdaptor::RegisterReceiver()
{
    const auto uid = callerUid();
    if (uid) {
        m_receivers.insert(message().service(), *uid);
    }
}

std::optional<quint32> SessionAdaptor::callerUid()
{
    if (!calledFromDBus() || !m_bus.interface()) {
        sendErrorReply(QDBusError::AccessDenied, u"Unable to identify D-Bus caller"_s);
        return std::nullopt;
    }
    const QDBusReply<uint> uid = m_bus.interface()->serviceUid(message().service());
    if (!uid.isValid()) {
        sendErrorReply(QDBusError::AccessDenied, u"Unable to identify D-Bus caller"_s);
        return std::nullopt;
    }
    return uid.value();
}
}
