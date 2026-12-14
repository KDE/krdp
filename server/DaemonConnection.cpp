// SPDX-FileCopyrightText: 2026 David Edmundson <davidedmundson@kde.org>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include "DaemonConnection.h"

#include <utility>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>

#include <Server.h>

using namespace Qt::StringLiterals;

static const QString service = u"org.kde.krdpd"_s;
static const QString path = u"/Sessions"_s;
static const QString interface = u"org.kde.krdpd.Sessions"_s;

DaemonConnection::DaemonConnection(KRdp::Server *server)
    : QObject(server)
    , m_server(server)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.connect(service, path, interface, u"SessionAvailable"_s, this, SLOT(sessionAvailable()))) {
        qWarning() << "Failed to subscribe to daemon connections:" << bus.lastError().message();
    }
    auto watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this]() {
        requestNextSession();
    });
    // Subscribe before checking the queue, so connections arriving during startup cannot be missed.
    requestNextSession();
}

void DaemonConnection::sessionAvailable()
{
    requestNextSession();
}

void DaemonConnection::requestNextSession()
{
    if (m_requestInFlight) {
        m_requestAgain = true;
        return;
    }
    m_requestInFlight = true;
    auto message = QDBusMessage::createMethodCall(service, path, interface, u"GetNextSession"_s);
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        QDBusPendingReply<QDBusUnixFileDescriptor> reply = *watcher;
        watcher->deleteLater();
        m_requestInFlight = false;
        if (reply.isError()) {
            const auto error = reply.error();
            if (error.name() != u"org.kde.krdpd.Error.NoPendingSessions"_s && error.name() != u"org.freedesktop.DBus.Error.ServiceUnknown"_s
                && error.name() != u"org.freedesktop.DBus.Error.NameHasNoOwner"_s) {
                qWarning() << "Failed to retrieve daemon connection:" << error.message();
            }
            if (std::exchange(m_requestAgain, false)) {
                requestNextSession();
            }
            return;
        }
        auto fd = reply.value();
        if (!fd.isValid()) {
            qWarning() << "Daemon returned an invalid connection descriptor";
            return;
        }
        m_server->incomingConnection(fd.takeFileDescriptor());
        m_requestAgain = false;
        requestNextSession();
    });
}

#include "moc_DaemonConnection.cpp"
