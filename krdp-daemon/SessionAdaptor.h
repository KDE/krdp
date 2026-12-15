// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
//
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusUnixFileDescriptor>
#include <QHash>
#include <QObject>
#include <QQueue>
#include <optional>

namespace KRdp
{

class SessionAdaptor : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.krdpd.Sessions")

public:
    explicit SessionAdaptor(const QDBusConnection &bus, QObject *parent = nullptr);
    void enqueueConnection(qintptr socket, quint32 uid);

public Q_SLOTS:
    Q_SCRIPTABLE QDBusUnixFileDescriptor GetNextSession();
    Q_SCRIPTABLE void RegisterReceiver();

Q_SIGNALS:
    Q_SCRIPTABLE void SessionAvailable();

private:
    std::optional<quint32> callerUid();
    Q_SLOT void onNameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    QDBusConnection m_bus;
    QHash<quint32, QQueue<QDBusUnixFileDescriptor>> m_connections;
    QHash<QString, quint32> m_receivers;
};

}
