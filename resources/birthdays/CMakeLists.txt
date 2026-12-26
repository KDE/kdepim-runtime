add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_birthdays_resource\")

set(birthdayresource_common_SRCS)

kconfig_add_kcfg_files(birthdayresource_common_SRCS
    settings.kcfgc
)

set(birthdayresource_srcs
    birthdaysresource.cpp
    birthdaysresource.h
    ${birthdayresource_common_SRCS}
)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/birthdaysresource.kcfg org.kde.Akonadi.Birthdays.Settings)

qt_add_dbus_adaptor(birthdayresource_srcs
    ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.Birthdays.Settings.xml settings.h Settings
)

ecm_qt_declare_logging_category(birthdayresource_srcs HEADER birthdays_debug.h IDENTIFIER BIRTHDAYS_LOG CATEGORY_NAME org.kde.pim.birthdays
    DESCRIPTION "birthdays resource (kdepim-runtime)"
    OLD_CATEGORY_NAMES log_birthdays
    EXPORT KDEPIMRUNTIME
)

add_executable(akonadi_birthdays_resource ${birthdayresource_srcs})
if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_birthdays_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

if(APPLE)
    embed_info_plist(
        akonadi_birthdays_resource
        "org.kde.Akonadi.Birthdays"
        "KDE Akonadi Birthdays Resource"
    )
endif()

target_link_libraries(
    akonadi_birthdays_resource
    KPim6::AkonadiCore
    KF6::CalendarCore
    KPim6::AkonadiAgentBase
    KF6::Contacts
    KF6::I18n
    KF6::Codecs
)

install(
    TARGETS
        akonadi_birthdays_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)
install(FILES birthdaysresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")

############################# Config plugin ################################
if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(birthdaysconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            birthdaysconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    ki18n_wrap_ui(birthdaysconfig birthdaysconfigwidget.ui)
    target_sources(
        birthdaysconfig
        PRIVATE
            birthdaysconfigagentwidget.cpp
            birthdaysconfigagentwidget.h
            ${birthdayresource_common_SRCS}
    )

    target_link_libraries(
        birthdaysconfig
        PUBLIC
            KPim6::AkonadiCore
            KF6::CalendarCore
            KF6::Contacts
            KPim6::AkonadiWidgets
            KF6::I18n
    )

    if(HAVE_ACTIVITY_SUPPORT)
        target_link_libraries(birthdaysconfig PUBLIC KPim6::PimCommonActivities)
    endif()
endif()

################################ Quick config plugin #########################

if(KDEPIM_BUILD_QTQUICK_CONFIG)
    kcoreaddons_add_plugin(birthdaysconfigquick
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    target_sources(
        birthdaysconfigquick
        PRIVATE
            birthdaysconfigquick.cpp
            birthdaysconfigquick.h
            ${birthdayresource_common_SRCS}
    )

    qt_add_qml_module(birthdaysconfigquick
        URI org.kde.akonadi.birthdaysconfig
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/org/kde/akonadi/birthdaysconfig
        RESOURCE_PREFIX /qt/qml
        NO_PLUGIN
        DEPENDENCIES org.kde.akonadi org.kde.ki18n
        QML_FILES ConfigurationPage.qml
    )

    target_link_libraries(
        birthdaysconfigquick
        PRIVATE
            Qt6::Qml
            Qt6::Quick
            KF6::ConfigGui
            KF6::I18n
            KPim6::AkonadiCore
    )
endif()
