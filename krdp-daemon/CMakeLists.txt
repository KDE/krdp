# SPDX-FileCopyrightText: 2023 Arjen Hiemstra <ahiemstra@heimr.nl>
# SPDX-License-Identifier: BSD-2-Clause

add_definitions(-DTRANSLATION_DOMAIN=\"krdp-daemon\")

add_executable(krdp-daemon)

ecm_qt_declare_logging_category(krdp-daemon
    HEADER krdpd_logging.h
    IDENTIFIER KRDPD
    CATEGORY_NAME org.kde.krdp.daemon
    DESCRIPTION "KRdp daemon"
)

target_sources(krdp-daemon PRIVATE
    main.cpp
    DaemonServer.cpp
    DaemonRdpConnection.cpp
    DaemonPeerContext.cpp
    SessionAdaptor.cpp
    RoutingTokens.cpp
)

target_include_directories(krdp-daemon PRIVATE ${FreeRDP_INCLUDE_DIR} ${WinPR_INCLUDE_DIR} ${FreeRDP_Server_INCLUDE_DIR})

target_include_directories(krdp-daemon PRIVATE ${CMAKE_BINARY_DIR})

target_link_libraries(krdp-daemon PRIVATE Qt6::DBus Qt6::Network KF6::CoreAddons

    freerdp
    winpr
    freerdp-server
    OpenSSL::Crypto
)

configure_file(krdp-daemon.service.in ${CMAKE_CURRENT_BINARY_DIR}/krdp-daemon.service @ONLY)
install(TARGETS krdp-daemon DESTINATION ${KDE_INSTALL_BINDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/krdp-daemon.service DESTINATION ${KDE_INSTALL_SYSTEMDUNITDIR}/system)
install(FILES krdp-sysusers.conf DESTINATION lib/sysusers.d RENAME krdp.conf)
install(FILES org.kde.krdpd.conf DESTINATION ${KDE_INSTALL_DBUSDIR}/system.d)
install(FILES krdpd.conf.example DESTINATION ${KDE_INSTALL_DATADIR}/krdp)
