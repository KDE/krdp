// SPDX-FileCopyrightText: 2023 Arjen Hiemstra <ahiemstra@heimr.nl>
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

#include <csignal>
#include <filesystem>
#include <unistd.h>

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QSettings>

#include <KAboutData>
#include <KSignalHandler>
#include <KUser>

#include "DaemonServer.h"
#include "SessionAdaptor.h"
#include "krdp_version.h"

using namespace Qt::StringLiterals;

int main(int argc, char **argv)
{
    QCoreApplication application{argc, argv};
    application.setApplicationName(u"krdp-daemon"_s);

    KAboutData about(u"krdp-daemon"_s, u"KRDP Daemon"_s, QStringLiteral(KRdp_VERSION_STRING));
    KAboutData::setApplicationData(about);

    QCommandLineParser parser;
    parser.setApplicationDescription(u"Network and authentication daemon for KRDP."_s);
    parser.addOption({u"config"_s, u"System configuration file."_s, u"path"_s, u"/etc/krdp/krdpd.conf"_s});
    about.setupCommandLine(&parser);
    parser.process(application);
    about.processCommandLine(&parser);

    KSignalHandler::self()->watchSignal(SIGINT);
    KSignalHandler::self()->watchSignal(SIGTERM);
    QObject::connect(KSignalHandler::self(), &KSignalHandler::signalReceived, &application, [](int) {
        QCoreApplication::quit();
    });

    const auto configPath = parser.value(u"config"_s);
    const QFileInfo configFile(configPath);
    if (!configFile.isFile() || !configFile.isReadable()) {
        qCritical() << "Cannot read daemon configuration:" << configPath;
        return 1;
    }
    const auto permissions = configFile.permissions();
    if ((configFile.ownerId() != 0 && configFile.ownerId() != geteuid())
        || (permissions & (QFile::ReadOther | QFile::WriteOther | QFile::ExeOther | QFile::WriteGroup))
        || ((permissions & QFile::ReadGroup) && configFile.groupId() != getegid())) {
        qCritical() << "Daemon configuration must be owned by root or the daemon user and accessible only to the daemon user and group:" << configPath;
        return 1;
    }
    QSettings config(configPath, QSettings::IniFormat);
    const QHostAddress address(config.value(u"ListenAddress"_s, u"0.0.0.0"_s).toString());
    bool validPort = false;
    const uint port = config.value(u"ListenPort"_s, 3389).toString().toUInt(&validPort);
    const auto certificate = config.value(u"Certificate"_s, u"/etc/krdp/server.crt"_s).toString();
    const auto certificateKey = config.value(u"CertificateKey"_s, u"/etc/krdp/server.key"_s).toString();
    if (address.isNull() || !validPort || port == 0 || port > 65535) {
        qCritical() << "Invalid listen address or port in" << configPath;
        return 1;
    }

    QList<KRdp::User> users;
    config.beginGroup(u"Users"_s);
    for (const auto &name : config.childKeys()) {
        const auto password = config.value(name).toString();
        const KUser localUser(name);
        if (!localUser.isValid() || name.contains(QLatin1Char(':')) || name.contains(QLatin1Char('\\')) || name.contains(QLatin1Char('\n'))
            || password.isEmpty()) {
            qCritical() << "Invalid user or empty password in daemon configuration:" << name;
            return 1;
        }
        users.append({name, password, static_cast<quint32>(localUser.userId().nativeId())});
    }
    config.endGroup();
    if (config.status() != QSettings::NoError || users.isEmpty()) {
        qCritical() << "Daemon configuration must contain at least one valid user:" << configPath;
        return 1;
    }

    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        qCritical() << "Cannot connect to the system D-Bus:" << bus.lastError().message();
        return 1;
    }
    KRdp::DaemonServer server;
    KRdp::SessionAdaptor sessions(bus);
    if (!bus.registerObject(u"/Sessions"_s, &sessions, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals)
        || !bus.registerService(u"org.kde.krdpd"_s)) {
        qCritical() << "Failed to register daemon D-Bus interface:" << bus.lastError().message();
        return 1;
    }
    QObject::connect(&server, &KRdp::DaemonServer::routedConnection, &sessions, &KRdp::SessionAdaptor::enqueueConnection);
    server.setAddress(address);
    server.setPort(static_cast<quint16>(port));
    server.setTlsCertificate(std::filesystem::path(certificate.toStdString()));
    server.setTlsCertificateKey(std::filesystem::path(certificateKey.toStdString()));
    server.setUsers(users);

    if (!server.start()) {
        return 1;
    }
    return application.exec();
}
