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
    SessionAdaptor.cpp
    RoutingTokens.cpp
)

target_include_directories(krdp-daemon PRIVATE ${FreeRDP_INCLUDE_DIR} ${WinPR_INCLUDE_DIR} ${FreeRDP_Server_INCLUDE_DIR})
kconfig_target_kcfg_file(krdp-daemon FILE krdpserversettings.kcfg CLASS_NAME ServerConfig SINGLETON)

target_include_directories(krdp-daemon PRIVATE ${CMAKE_BINARY_DIR})

target_link_libraries(krdp-daemon PRIVATE Qt6::DBus Qt6::Network KF6::CoreAddons KF6::ConfigGui KF6::Crash qt6keychain

    freerdp
    winpr
    freerdp-server
    OpenSSL::Crypto
)
