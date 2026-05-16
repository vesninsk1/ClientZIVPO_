cmake_minimum_required(VERSION 3.20)
project(ClientZIVPO LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

qt_add_executable(ClientZIVPO
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    traymanager.cpp
    traymanager.h
    servicebridge.h
    TaskbarCreatedFilter.h
    resources.qrc
)

target_compile_definitions(ClientZIVPO PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

target_link_libraries(ClientZIVPO PRIVATE
    Qt6::Widgets
    advapi32
    rpcrt4
)

# Windows subsystem (GUI app, no console window)
set_target_properties(ClientZIVPO PROPERTIES
    WIN32_EXECUTABLE TRUE
)
