add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_vcarddir_resource\")

########### next target ###############

set(vcarddirresource_common_SRCS)

kconfig_add_kcfg_files(vcarddirresource_common_SRCS
    settings.kcfgc
)

set(vcarddirresource_SRCS
    ${vcarddirresource_common_SRCS}
    vcarddirresource.cpp
    vcarddirresource.h
)
ecm_qt_declare_logging_category(vcarddirresource_SRCS HEADER vcarddirresource_debug.h IDENTIFIER VCARDDIRRESOURCE_LOG CATEGORY_NAME org.kde.pim.vcarddirresource
        DESCRIPTION "vcarddir resource (kdepim-runtime)"
        EXPORT KDEPIMRUNTIME
)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/vcarddirresource.kcfg org.kde.Akonadi.VCardDirectory.Settings)
qt_add_dbus_adaptor(vcarddirresource_SRCS
  ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.VCardDirectory.Settings.xml settings.h VcardDirResourceSettings
)

install(FILES vcarddirresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")

add_executable(akonadi_vcarddir_resource ${vcarddirresource_SRCS})

if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_vcarddir_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

if(APPLE)
    embed_info_plist(
	akonadi_vcarddir_resource
	"org.kde.Akonadi.VCardDir"
	"KDE Akonadi VCardDir Resource"
    )
endif()

target_link_libraries(
    akonadi_vcarddir_resource
    KPim6::AkonadiCore
    KPim6::AkonadiAgentBase
    KF6::Contacts
    KF6::I18n
    KF6::WindowSystem
    Qt::DBus
)

add_dependencies(akonadi_vcarddir_resource akonadi-singlefileresource)

install(
    TARGETS
        akonadi_vcarddir_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)

install(FILES org.kde.akonadi_vcarddir_resource.desktop DESTINATION ${KDE_INSTALL_APPDIR})

############################## Config plugin ################################
if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(vcarddirconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            vcarddirconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    ki18n_wrap_ui(vcarddirconfig vcarddiragentsettingswidget.ui)

    target_sources(
        vcarddirconfig
        PRIVATE
            vcarddirsettingswidget.cpp
            vcarddirsettingswidget.h
            ${vcarddirresource_common_SRCS}
    )

    target_link_libraries(
        vcarddirconfig
        KPim6::AkonadiCore
        KF6::CalendarCore
        KPim6::AkonadiAgentBase
        KPim6::AkonadiWidgets
        KF6::I18n
        KF6::KIOWidgets
    )
    if(HAVE_ACTIVITY_SUPPORT)
        target_link_libraries(vcarddirconfig KPim6::PimCommonActivities)
    endif()
endif()

################################ Quick config plugin #########################

if(KDEPIM_BUILD_QTQUICK_CONFIG)
    kconfig_add_kcfg_files(vcarddirconfigquick_SRCS
        configquicksettings.kcfgc
    )

    include(../shared/directoryresource/DirectoryResourceConfigQuick.cmake)
    add_directoryresource_config_quick(vcarddirconfigquick
        URI org.kde.akonadi.vcarddirconfig
        SOURCES
            vcarddirconfigquick.cpp
            vcarddirconfigquick.h
            ${vcarddirconfigquick_SRCS}
    )
endif()
