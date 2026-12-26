add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_ical_resource\")

if(BUILD_TESTING)
    add_subdirectory(autotests)
endif()

set(icalresource_common_SRCS)
kconfig_add_kcfg_files(icalresource_common_SRCS settings.kcfgc)

############################# Resource #################################
add_definitions(-DSETTINGS_NAMESPACE=Akonadi_ICal_Resource)
add_executable(akonadi_ical_resource)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/icalresource.kcfg org.kde.Akonadi.ICal.Settings)
qt_add_dbus_adaptor(icalresource_SRCS
  ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.ICal.Settings.xml settings.h Akonadi_ICal_Resource::Settings icalsettingsadaptor ICalSettingsAdaptor
)

if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_ical_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()
target_sources(
    akonadi_ical_resource
    PRIVATE
        icalresource.cpp
        ${icalresource_common_SRCS}
        ${icalresource_SRCS}
)

if(APPLE)
    embed_info_plist(
	akonadi_ical_resource
	"org.kde.Akonadi.ICal"
	"KDE Akonadi ICal Resource"
    )
endif()

install(FILES icalresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")
target_link_libraries(
    akonadi_ical_resource
    KPim6::AkonadiCore
    KF6::KIOCore
    KF6::CalendarCore
    KPim6::AkonadiAgentBase
    akonadi-singlefileresource
)
if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_ical_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()
install(
    TARGETS
        akonadi_ical_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)

################################ Config plugin ###############################

if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(icalconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            icalconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    target_sources(
        icalconfig
        PRIVATE
            icalconfig.cpp
            ${icalresource_common_SRCS}
    )
    target_link_libraries(
        icalconfig
        KPim6::AkonadiCore
        akonadi-singlefileresource-widget
    )
endif()

if(KDEPIM_BUILD_QTQUICK_CONFIG)
    include(../shared/singlefileresource/SingleFileResourceConfigQuick.cmake)
    add_singlefileresource_config_quick(icalconfigquick
        URI org.kde.akonadi.icalconfig
        SOURCES
            icalconfigquick.cpp
            icalconfigquick.h
            ${icalresource_common_SRCS}
    )
endif()
