# SPDX-FileCopyrightText: 2025 Carl Schwan <carl@carlschwan.eu>

add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_davgroupware_resource\")

set(davgroupwareresource_common_SRCS
    attributes/davprotocolattribute.cpp
    attributes/davprotocolattribute.h
    attributes/davpushattribute.cpp
    attributes/davpushattribute.h
    attributes/ctagattribute.cpp
    attributes/ctagattribute.h
    attributes/remotectagattribute.cpp
    attributes/remotectagattribute.h
    attributes/synctokenattribute.cpp
    attributes/synctokenattribute.h
    attributes/remotesynctokenattribute.cpp
    attributes/remotesynctokenattribute.h
    settings.cpp
    settings.h
    davstate.cpp
    davstate.h
    utils.cpp
    utils.h
)

ecm_qt_declare_logging_category(davgroupwareresource_common_SRCS HEADER davresource_debug.h IDENTIFIER DAVRESOURCE_LOG CATEGORY_NAME org.kde.pim.davresource
    DESCRIPTION "dav resource (kdepim-runtime)"
    OLD_CATEGORY_NAMES log_davresource
    EXPORT KDEPIMRUNTIME
)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/davgroupwareresource.kcfg org.kde.Akonadi.davGroupware.Settings)
qt_add_dbus_adaptor(davgroupwareresource_common_SRCS
    ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.davGroupware.Settings.xml settings.h Settings
)
kconfig_add_kcfg_files(davgroupwareresource_common_SRCS settingsbase.kcfgc)

###### next target #####

if(WIN32)
    set(LIB_INSTALL_DIR
        ${KDE_INSTALL_LIBDIR}
        RUNTIME
        DESTINATION
        ${KDE_INSTALL_BINDIR}
        LIBRARY
        DESTINATION
        ${KDE_INSTALL_LIBDIR}
        ARCHIVE
        DESTINATION
        ${KDE_INSTALL_LIBDIR}
    )
endif()

########### next target ###############

set(davgroupwareresource_SRCS
    ${davgroupwareresource_common_SRCS}
    daverror-kdepim-runtime.cpp
    davitemcache.cpp
    davfreebusyhandler.cpp
    davgroupwareresource.cpp
    daverror-kdepim-runtime.h
    davitemcache.h
    davfreebusyhandler.h
    davgroupwareresource.h
    davetagcache.h
    task/resourcestateinterface.cpp
    task/resourcestateinterface.h
    task/resourcestate.cpp
    task/resourcestate.h
    task/resourcetask.cpp
    task/resourcetask.h
    task/removeitemstask.cpp
    task/removeitemstask.h
    task/moveitemstask.cpp
    task/moveitemstask.h
)

install(FILES davgroupwareresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")
install(FILES org.kde.akonadi_davgroupware_resource.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES akonadi_davgroupware_resource.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})

file(GLOB providersFiles "../services/*.desktop")
install(FILES ${providersFiles} DESTINATION "${KDE_INSTALL_DATADIR}/akonadi/davgroupware-providers")

add_executable(akonadi_davgroupware_resource ${davgroupwareresource_SRCS})
if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_davgroupware_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

if(APPLE)
    embed_info_plist(
	akonadi_davgroupware_resource
	"org.kde.Akonadi.Dav"
	"KDE Akonadi DAV Groupware Resource"
    )
endif()

target_link_libraries(
    akonadi_davgroupware_resource
    Qt::Xml
    KF6::I18n
    KF6::Contacts
    KF6::KIOWidgets
    KF6::CalendarCore
    KF6::ConfigCore
    KF6::DAV
    KPim6::AkonadiAgentWidgetBase
    KPim6::AkonadiCore
    KPim6::AkonadiCalendarCore
    KF6::Notifications
    qt6keychain
)
if(DAV_ENABLE_PUSH_NOTIFICATIONS)
    target_link_libraries(akonadi_davgroupware_resource KUnifiedPush)
endif()

install(
    TARGETS
        akonadi_davgroupware_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)

################################## Config plugin ##############################
if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(davgroupwareconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            davgroupwareconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    target_sources(
        davgroupwareconfig
        PRIVATE
            ${davgroupwareresource_common_SRCS}
            davgroupwareconfig.cpp
            urlconfigurationdialog.cpp
            urlconfigurationdialog.h
            configwidget.cpp
            searchdialog.cpp
            setupwizard.cpp
            configwidget.h
            searchdialog.h
            setupwizard.h
    )

    ki18n_wrap_ui(davgroupwareconfig configwidget.ui urlconfigurationdialog.ui searchdialog.ui)

    target_link_libraries(
        davgroupwareconfig
        PUBLIC
            KF6::Completion
            KF6::WidgetsAddons
            KF6::I18n
            KF6::CalendarCore
            KF6::Notifications
            KF6::DAV
            KF6::Service
            KF6::Contacts
            KPim6::AkonadiCore
            KPim6::AkonadiWidgets
            KPim6::AkonadiAgentBase
            qt6keychain
    )
    if(HAVE_ACTIVITY_SUPPORT)
        target_link_libraries(davgroupwareconfig PUBLIC KPim6::PimCommonActivities)
    endif()
endif()

################################## Quick config plugin ########################
if(KDEPIM_BUILD_QTQUICK_CONFIG)
    kcoreaddons_add_plugin(davgroupwareconfigquick
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            davgroupwareconfigquick
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    target_sources(
        davgroupwareconfigquick
        PRIVATE
            ${davgroupwareresource_common_SRCS}
            davgroupwareconfigquick.cpp
            davgroupwareconfigquick.h
    )

    qt_add_qml_module(davgroupwareconfigquick
        URI org.kde.akonadi.davgroupwareconfig
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/org/kde/akonadi/davgroupwareconfig
        RESOURCE_PREFIX /qt/qml
        NO_PLUGIN
        DEPENDENCIES org.kde.akonadi org.kde.ki18n
        QML_FILES ConfigurationPage.qml EndpointDialog.qml
    )

    target_link_libraries(
        davgroupwareconfigquick
        PRIVATE
            Qt6::Qml
            Qt6::Quick
            KF6::ConfigGui
            KF6::CoreAddons
            KF6::I18n
            KF6::DAV
            KF6::CalendarCore
            KF6::Contacts
            KPim6::AkonadiCore
            qt6keychain
    )
endif()
