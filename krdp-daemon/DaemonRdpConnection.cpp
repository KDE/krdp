// SPDX-FileCopyrightText: 2023 Arjen Hiemstra <ahiemstra@heimr.nl>
//
// This file is roughly based on grd-session-rdp.c from gnome-remote-desktop,
// which is:
//
// SPDX-FileCopyrightText: 2020-2023 Pascal Nowack
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DaemonRdpConnection.h"

#include <filesystem>

#include <QStandardPaths>
#include <QTemporaryFile>

#include <freerdp/freerdp.h>
#include <freerdp/peer.h>
#include <freerdp/redirection.h>

#include "DaemonServer.h"

#include "krdpd_logging.h"

namespace fs = std::filesystem;

namespace KRdp
{

/**
 * Create the "sam" file used by FreeRDP for reading username and password
 * information. It hashes the password in the appropriate format and writes that
 * along with the username to the provided temporary file.
 */
static bool createSamFile(QTemporaryFile &file, const QList<User> &users)
{
    auto runtimePath = fs::path(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation).toStdString());

    auto path = runtimePath / "krdp";
    fs::create_directories(path);

    file.setFileTemplate(QString::fromStdString(path / "rdp-sam-XXXXXX"));
    if (!file.open()) {
        qCWarning(KRDPD) << "Could not open SAM file";
        return false;
    }

    QString data;

    for (const auto &user : users) {
        auto username = user.name;
        auto password = user.password.toUtf8();

        std::array<uint8_t, 16> hash;
        NTOWFv1A((LPSTR)password.data(), password.size(), hash.data());

        auto entry = QStringLiteral("%1:::").arg(username);
        for (int i = 0; i < 16; ++i) {
            entry.append(QStringLiteral("%1").arg(hash[i], 2, 16, QLatin1Char('0')));
        }
        entry.append(QStringLiteral(":::\n"));
        data.append(entry);
    }

    file.write(data.toUtf8());
    file.close();

    return true;
}

/**
 * FreeRDP callback for the post connect event.
 */
BOOL peerPostConnect(freerdp_peer *)
{
    return TRUE;
}

/**
 * FreeRDP callback for the activate event.
 */
BOOL peerActivate(freerdp_peer *peer)
{
    auto connection = static_cast<DaemonRdpConnection *>(peer->ContextExtra);
    return connection->onActivate() ? TRUE : FALSE;
}

class DaemonRdpConnection::Private
{
public:
    DaemonServer *server = nullptr;

    State state = State::Initial;

    qintptr socketHandle;

    freerdp_peer *peer = nullptr;
    bool redirected = false;

    std::jthread thread;

    // Manual-reset event the run thread waits on alongside the peer transport
    // handles. Signalling it wakes the thread for teardown without any protocol
    // I/O on the peer from the calling thread.
    HANDLE stopEvent = nullptr;

    // Ask the run thread to finish, from any thread. It owns the peer and closes
    // it as it exits, so callers never touch the peer themselves.
    void requestStop()
    {
        thread.request_stop();
        if (stopEvent) {
            SetEvent(stopEvent);
        }
    }

    QTemporaryFile samFile;
};

DaemonRdpConnection::DaemonRdpConnection(DaemonServer *server, qintptr socketHandle)
    : QObject(nullptr)
    , d(std::make_unique<Private>())
{
    d->server = server;
    d->socketHandle = socketHandle;

    QMetaObject::invokeMethod(this, &DaemonRdpConnection::initialize, Qt::QueuedConnection);
}

DaemonRdpConnection::~DaemonRdpConnection()
{
    // The run thread owns the peer transport and closes it as it exits, so just
    // wake it (stopEvent) and join before we free. Closing the peer here, while
    // the run thread still reads the same transport, races inside FreeRDP and
    // crashes on shutdown.
    if (d->thread.joinable()) {
        d->requestStop();
        d->thread.join();
    } else if (d->peer && d->state != State::Closed) {
        // The run thread was never started (peer set up but initialize failed):
        // nothing else touches the peer, so close it here before freeing.
        d->peer->Close(d->peer);
    }

    if (d->peer) {
        // freerdp_peer_free() does not free the context allocated by
        // freerdp_peer_context_new_ex().
        freerdp_peer_context_free(d->peer);
        freerdp_peer_free(d->peer);
    }

    if (d->stopEvent) {
        CloseHandle(d->stopEvent);
    }
}

void DaemonRdpConnection::setState(State newState)
{
    if (newState == d->state) {
        return;
    }

    d->state = newState;
    Q_EMIT stateChanged(newState);
}

bool DaemonRdpConnection::sendRedirection(const QByteArray &routingToken)
{
    auto *redirection = redirection_new();
    if (!redirection) {
        qCWarning(KRDPD) << "Failed to create redirection PDU";
        return false;
    }

    if (!redirection_set_byte_option(redirection, LB_LOAD_BALANCE_INFO, reinterpret_cast<const BYTE *>(routingToken.constData()), routingToken.size())) {
        redirection_free(redirection);
        return false;
    }
    redirection_set_flags(redirection, LB_LOAD_BALANCE_INFO);

    uint32_t incorrectFlags = 0;
    if (!redirection_settings_are_valid(redirection, &incorrectFlags)) {
        qCWarning(KRDPD) << "Invalid redirection PDU flags:" << incorrectFlags;
        redirection_free(redirection);
        return false;
    }

    const bool sent = d->peer->SendServerRedirection(d->peer, redirection);
    if (!sent) {
        qCWarning(KRDPD) << "Failed to send server redirection";
    }
    redirection_free(redirection);
    return sent;
}

void DaemonRdpConnection::initialize()
{
    setState(State::Starting);

    d->peer = freerdp_peer_new(d->socketHandle);
    if (!d->peer) {
        qCWarning(KRDPD) << "Failed to create peer";
        return;
    }

    d->peer->ContextExtra = this;

    auto result = freerdp_peer_context_new_ex(d->peer, d->server->rdpSettings());
    if (!result) {
        qCWarning(KRDPD) << "Failed to create peer context";
        return;
    }

    auto settings = d->peer->context->settings;

    if (!createSamFile(d->samFile, d->server->users())) {
        qFatal("Failed to create SAM database");
        return;
    }

    if (!freerdp_settings_set_string(settings, FreeRDP_NtlmSamFile, d->samFile.fileName().toUtf8().constData())) {
        qFatal("Failed to set SAM database");
        return;
    }

    auto certificate = freerdp_certificate_new_from_file(d->server->tlsCertificate().string().data());
    if (!certificate) {
        qCWarning(KRDPD) << "Could not read certificate file" << d->server->tlsCertificate().string();
        return;
    }
    freerdp_settings_set_pointer_len(settings, FreeRDP_RdpServerCertificate, certificate, 1);

    auto key = freerdp_key_new_from_file(d->server->tlsCertificateKey().string().data());
    if (!key) {
        qCWarning(KRDPD) << "Could not read key file" << d->server->tlsCertificateKey().string();
        return;
    }
    freerdp_settings_set_pointer_len(settings, FreeRDP_RdpServerRsaKey, key, 1);

    freerdp_settings_set_bool(settings, FreeRDP_RdpSecurity, false);
    freerdp_settings_set_bool(settings, FreeRDP_TlsSecurity, false);
    freerdp_settings_set_bool(settings, FreeRDP_NlaSecurity, true);
    freerdp_settings_set_bool(settings, FreeRDP_ExtSecurity, false);

    freerdp_settings_set_uint32(settings, FreeRDP_OsMajorType, OSMAJORTYPE_UNIX);
    // PSEUDO_XSERVER is apparently required for things to work properly.
    freerdp_settings_set_uint32(settings, FreeRDP_OsMinorType, OSMINORTYPE_PSEUDO_XSERVER);

    freerdp_settings_set_uint32(settings, FreeRDP_ColorDepth, 32);

    d->peer->Activate = peerActivate;
    d->peer->PostConnect = peerPostConnect;

    if (!d->peer->Initialize(d->peer)) {
        qCWarning(KRDPD) << "Unable to initialize peer";
        return;
    }

    qCDebug(KRDPD) << "Session setup completed, start processing...";

    // Manual-reset event the run thread waits on, so teardown can wake it
    // without protocol I/O on the peer. Created before the thread starts.
    d->stopEvent = CreateEvent(nullptr, TRUE, FALSE, nullptr);

    // Perform actual communication on a separate thread.
    d->thread = std::jthread(std::bind(&DaemonRdpConnection::run, this, std::placeholders::_1));
    pthread_setname_np(d->thread.native_handle(), "krdp_session");
}

void DaemonRdpConnection::run(std::stop_token stopToken)
{
    setState(State::Running);

    while (!stopToken.stop_requested()) {
        // events[0] = stopEvent (signalled for teardown), the rest = peer
        // transport handles.
        std::array<HANDLE, 32> events{d->stopEvent};
        auto handleCount = d->peer->GetEventHandles(d->peer, events.data() + 1, 31);
        if (handleCount <= 0) {
            qCDebug(KRDPD) << "Unable to get transport event handles";
            break;
        }
        // Wait for something to happen on the connection.
        WaitForMultipleObjects(1 + handleCount, events.data(), FALSE, INFINITE);

        // Bail out before touching the peer transport if we were asked to stop,
        // so teardown stays race-free.
        if (stopToken.stop_requested()) {
            break;
        }

        // Read data from the socket and have FreeRDP process it.
        if (d->peer->CheckFileDescriptor(d->peer) != TRUE) {
            qCDebug(KRDPD) << "Unable to check file descriptor";
            break;
        }
    }

    qCDebug(KRDPD) << "Closing session";

    // Close the peer here, on the thread that owns it. Every other close path
    // just asks this thread to stop, so once a run thread exists this is the
    // only place the transport is driven - keeping teardown single-threaded.
    d->peer->Close(d->peer);

    setState(State::Closed);
}

bool DaemonRdpConnection::onActivate()
{
    if (d->redirected) {
        return false;
    }
    const auto token = d->server->issueRoutingToken();
    if (token.isEmpty()) {
        qCWarning(KRDPD) << "Failed to create a routing token";
        return false;
    }
    if (!sendRedirection(token)) {
        d->server->revokeRoutingToken(token);
        return false;
    }
    d->redirected = true;
    setState(State::Activated);
    return true;
}

}

#include "moc_DaemonRdpConnection.cpp"
