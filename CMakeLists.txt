cmake_minimum_required(VERSION 3.5)

project(coinbrowser LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# QtCreator supports the following variables for Android, which are identical to qmake Android variables.
# Check https://doc.qt.io/qt/deployment-android.html for more information.
# They need to be set before the find_package( ...) calls below.

#if(ANDROID)
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
#    if (ANDROID_ABI STREQUAL "armeabi-v7a")
#        set(ANDROID_EXTRA_LIBS
#            ${CMAKE_CURRENT_SOURCE_DIR}/path/to/libcrypto.so
#            ${CMAKE_CURRENT_SOURCE_DIR}/path/to/libssl.so)
#    endif()
#endif()

find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets Sql Network REQUIRED)
#find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Gui REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Widgets REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Sql REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Network REQUIRED)
find_package(OpenSSL REQUIRED)



set(PROJECT_SOURCES
        main.cpp
        mainwindow.cpp
        mainwindow.h
        mainwindow.ui
        coinfilterdialog.cpp
        coinfilterdialog.h
        coinfilterdialog.ui
        settingsdialog.cpp
        settingsdialog.h
        settingsdialog.ui
        resources.qrc
        stocksdialog.cpp
        stocksdialog.h
        stocksdialog.ui
        worker.cpp
        worker.h
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(coinbrowser
        ${PROJECT_SOURCES}
    )
else()
    if(ANDROID)
        add_library(coinbrowser SHARED
            ${PROJECT_SOURCES}
        )
    else()
        add_executable(coinbrowser
            ${PROJECT_SOURCES}
        )
    endif()
endif()

# The program's icon in Explorer, on shortcuts and in the taskbar.
if(WIN32)
    target_sources(coinbrowser PRIVATE coinbrowser.rc)
    # A windowed program: no console window opening beside it.
    set_target_properties(coinbrowser PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_link_libraries(coinbrowser PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)
#target_link_libraries(coinbrowser PRIVATE Qt${QT_VERSION_MAJOR}::Gui)
target_link_libraries(coinbrowser PRIVATE Qt${QT_VERSION_MAJOR}::Sql)
target_link_libraries(coinbrowser PRIVATE Qt${QT_VERSION_MAJOR}::Network)
#target_link_libraries(coinbrowser OpenSSL::SSL)
target_link_libraries(coinbrowser PRIVATE OpenSSL::applink)

# Linux: "cmake --install" puts the program in the application menu with its
# icon, and packaging/build-rpm.sh wraps the same files in an RPM.
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    set(COINBROWSER_VERSION "0.1.0" CACHE STRING "Version written into packages")

    install(TARGETS coinbrowser RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    # The menu entry runs this, which starts the program in Documents/CoinBrowser.
    install(PROGRAMS packaging/linux/coinbrowser-launch DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES packaging/linux/coinbrowser.desktop
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    # The same drawings as icons/c_black.ico, one PNG per size.
    set(icon_dirs "")
    foreach(size 16 24 32 48 64 128 256)
        install(FILES packaging/linux/icons/${size}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
                RENAME coinbrowser.png)
        list(APPEND icon_dirs
             /usr/share/icons/hicolor/${size}x${size}
             /usr/share/icons/hicolor/${size}x${size}/apps)
    endforeach()

    set(CPACK_PACKAGE_NAME "coinbrowser")
    set(CPACK_PACKAGE_VERSION "${COINBROWSER_VERSION}")
    set(CPACK_PACKAGE_VENDOR "QTinman")
    set(CPACK_PACKAGE_CONTACT "QTinman <https://github.com/QTinman/CoinBrowser>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Cryptocurrency tool for Freqtrade")
    set(CPACK_PACKAGE_DESCRIPTION "Shows what every pair on an exchange is doing, filters that list down to the ones worth trading, and writes the result as a pair list Freqtrade can use.")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_STRIP_FILES ON)
    set(CPACK_RPM_PACKAGE_URL "https://github.com/QTinman/CoinBrowser")
    set(CPACK_RPM_FILE_NAME "RPM-DEFAULT")
    set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
    # These folders belong to the system; the package only owns its own files in them.
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
        /usr/share/applications /usr/share/icons /usr/share/icons/hicolor ${icon_dirs})
    include(CPack)
endif()
