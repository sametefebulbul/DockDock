cmake_minimum_required(VERSION 3.20)
project(dockdock-plasma VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(ECM 6.0 REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${CMAKE_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(ECMQmlModule)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick DBus)
find_package(KF6CoreAddons REQUIRED)
find_package(Plasma 6.0 REQUIRED)

plasma_add_applet(org.dockdock.plasma
    QML_SOURCES
        package/contents/ui/main.qml
    CPP_SOURCES
        dockdockapplet.cpp
        dockdockapplet.h
)

target_compile_features(org.dockdock.plasma PRIVATE cxx_std_20)
target_link_libraries(org.dockdock.plasma PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::DBus
    KF6::CoreAddons
    Plasma::Plasma
)

plasma_install_package(package org.dockdock.plasma)
