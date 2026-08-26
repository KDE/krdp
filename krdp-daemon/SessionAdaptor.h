// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
//
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <QDBusContext>
#include <QDBusUnixFileDescriptor>
#include <QObject>
#include <QQueue>

namespace KRdp
{

class SessionAdaptor : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.krdpd.Sessions")

public:
    explicit SessionAdaptor(QObject *parent = nullptr);
    void enqueueConnection(qintptr socket);

public Q_SLOTS:
    QDBusUnixFileDescriptor GetNextSession();

Q_SIGNALS:
    void SessionAvailable();

private:
    QQueue<QDBusUnixFileDescriptor> m_connections;
};

}
