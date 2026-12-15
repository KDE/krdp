// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <QObject>

namespace KRdp
{
class Server;
}

class DaemonConnection : public QObject
{
    Q_OBJECT
public:
    explicit DaemonConnection(KRdp::Server *server);

private Q_SLOTS:
    void sessionAvailable();

private:
    void registerReceiver();
    void requestNextSession();

    KRdp::Server *const m_server;
    bool m_registrationInFlight = false;
    bool m_registerAgain = false;
    bool m_requestInFlight = false;
    bool m_requestAgain = false;
};
