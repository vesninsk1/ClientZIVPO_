cmake_minimum_required(VERSION 3.19)
project(ClientApp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)
qt_standard_project_setup()

qt_add_resources(APP_RESOURCES resources.qrc)

qt_add_executable(ClientApp
#   WIN32
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    traymanager.cpp
    traymanager.h
    TaskbarCreatedFilter.h
    ${APP_RESOURCES}
)

target_link_libraries(ClientApp
    PRIVATE
        Qt::Core
        Qt::Widgets
)

install(TARGETS ClientApp
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

qt_generate_deploy_app_script(
    TARGET ClientApp
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})