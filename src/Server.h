// SPDX-FileCopyrightText: 2023 Arjen Hiemstra <ahiemstra@heimr.nl>
//
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#pragma once

#include <filesystem>
#include <memory>

#include <QSslCertificate>
#include <QSslKey>
#include <QTcpServer>

#include <freerdp/settings.h>

#include "krdp_export.h"

namespace KRdp
{

class RdpConnection;

/**
 * Data required per user that is allowed to connect to the server.
 */
struct User {
    QString name; ///< The user name used to connect.
    QString password; ///< The password for the user.
    bool readOnly = false; ///< Whether this user is allowed to control the session.
};

/**
 * Core RDP server class.
 *
 * Creates a new RDP connection for each socket handed to it. It takes care of
 * basic system initialisation and stores connection and security settings.
 */
class KRDP_EXPORT Server : public QObject
{
    Q_OBJECT

public:
    explicit Server(QObject *parent = nullptr);
    ~Server() override;

    /**
     * Initialise the server before passing it incoming connections.
     */
    bool start();
    /**
     * Stop listening for incoming connections.
     */
    void stop();

    void setFd(int fd);

    /** Accept an incoming socket after start(). Takes ownership of the descriptor. */
    void incomingConnection(qintptr handle);

    /**
     * The list of users allowed to log in to the server.
     *
     * At least one user is required for the server to work.
     */
    QList<User> users() const;
    void setUsers(const QList<User> &users);
    void addUser(const User &user);


    /** Whether to authenticate against PAM for the user running the daemon
     */
    bool usePAMAuthentication() const;
    void setUsePAMAuthentication(bool usePAM);

    /**
     * Whether to automatically generate the TLS certificate and key if they do
     * not exist.
     *
     * By default this is disabled: the server will fail if the TLS
     * certificate/key cannot be found.
     */
    bool autogenerateCertificate() const;
    void setAutogenerateCertificate(const bool autogenerateCertificate);

    /**
     * The path of a certificate file to use for encrypting communications.
     *
     * This is required to be set to a valid file, as the RDP login process only
     * works over an encrypted connection.
     */
    QSslCertificate tlsCertificate() const;
    void setTlsCertificate(const std::filesystem::path &tlsCertificatePath);

    /**
     * The path of a certificate key to use for encrypting communications.
     *
     * This is required to be set to a valid file, as the RDP login process only
     * works over an encrypted connection.
     */
    QSslKey tlsKey() const;
    void setTlsKey(const std::filesystem::path &tlsKeyPath);

    /**
     * Emitted whenever a new connection is started.
     *
     * \param connection The new connection that was just started.
     */
    Q_SIGNAL void newConnectionCreated(RdpConnection *connection);

private:
    bool generateCertificate();

    friend class RdpConnection;
    rdp_settings *rdpSettings() const;

    class Private;
    const std::unique_ptr<Private> d;
};

}
