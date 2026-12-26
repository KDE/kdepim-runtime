add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_icaldir_resource\")

kconfig_add_kcfg_files(icaldirresource_common_SRCS
    settings.kcfgc
)
########### next target ###############

set(icaldirresource_SRCS
    icaldirresource.cpp
    icaldirresource.h
    ${icaldirresource_common_SRCS}
)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/icaldirresource.kcfg org.kde.Akonadi.ICalDirectory.Settings)
qt_add_dbus_adaptor(icaldirresource_SRCS
  ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.ICalDirectory.Settings.xml settings.h IcalDirResourceSettings
)

install(FILES icaldirresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")

add_executable(akonadi_icaldir_resource ${icaldirresource_SRCS})
if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_icaldir_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

if(APPLE)
    embed_info_plist(
        akonadi_icaldir_resource
        "org.kde.Akonadi.IcalDir"
        "KDE Akonadi ICalDir Resource"
    )
endif()

target_link_libraries(
    akonadi_icaldir_resource
    KPim6::AkonadiCore
    KPim6::AkonadiAgentBase
    KF6::CalendarCore
    KF6::I18n
)

install(
    TARGETS
        akonadi_icaldir_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)

############################## Config plugin ################################
if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(icaldirconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            icaldirconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    ki18n_wrap_ui(icaldirconfig icaldirsagentsettingswidget.ui)

    target_sources(
        icaldirconfig
        PRIVATE
            icaldirsettingswidget.cpp
            icaldirsettingswidget.h
            ${icaldirresource_common_SRCS}
    )

    target_link_libraries(
        icaldirconfig
        KPim6::AkonadiCore
        KF6::CalendarCore
        KPim6::AkonadiAgentBase
        KF6::Contacts
        KPim6::AkonadiWidgets
        KF6::I18n
        KF6::KIOWidgets
    )

    if(HAVE_ACTIVITY_SUPPORT)
        target_link_libraries(icaldirconfig KPim6::PimCommonActivities)
    endif()
endif()

################################ Quick config plugin #########################

if(KDEPIM_BUILD_QTQUICK_CONFIG)
    kconfig_add_kcfg_files(icaldirconfigquick_SRCS
        configquicksettings.kcfgc
    )

    include(../shared/directoryresource/DirectoryResourceConfigQuick.cmake)
    add_directoryresource_config_quick(icaldirconfigquick
        URI org.kde.akonadi.icaldirconfig
        SOURCES
            icaldirconfigquick.cpp
            icaldirconfigquick.h
            ${icaldirconfigquick_SRCS}
    )
endif()
