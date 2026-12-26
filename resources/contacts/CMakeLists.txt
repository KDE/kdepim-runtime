add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_contacts_resource\")

set(contactsresource_common_SRCS)

kconfig_add_kcfg_files(contactsresource_common_SRCS
    settings.kcfgc
)
########### next target ###############

set(contactsresource_SRCS
    contactsresource.cpp
    contactsresource.h
    ${contactsresource_common_SRCS}
)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/contactsresource.kcfg org.kde.Akonadi.Contacts.Settings)
qt_add_dbus_adaptor(contactsresource_SRCS
    ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.Contacts.Settings.xml settings.h ContactsResourceSettings contactsresourcesettingsadaptor ContactsResourceSettingsAdaptor
)

ecm_qt_declare_logging_category(contactsresource_SRCS HEADER contacts_resources_debug.h IDENTIFIER CONTACTSRESOURCES_LOG CATEGORY_NAME org.kde.pim.resources_contacts
    DESCRIPTION "contacts resource (kdepim-runtime)"
    OLD_CATEGORY_NAMES log_resources_contacts
    EXPORT KDEPIMRUNTIME
)

install(FILES contactsresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")

add_executable(akonadi_contacts_resource ${contactsresource_SRCS})
if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_contacts_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

if(APPLE)
    embed_info_plist(
	akonadi_contacts_resource
	"org.kde.Akonadi.Contacts"
	"KDE Akonadi Contacts Resource"
    )
endif()

target_link_libraries(
    akonadi_contacts_resource
    KPim6::AkonadiCore
    KPim6::AkonadiAgentBase
    KF6::Contacts
    KF6::I18n
)

install(
    TARGETS
        akonadi_contacts_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)

install(FILES org.kde.akonadi_contacts_resource.desktop DESTINATION ${KDE_INSTALL_APPDIR})

############################## Config plugin ################################
if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(contactsconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            contactsconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    ki18n_wrap_ui(contactsconfig contactsagentsettingswidget.ui)

    target_sources(
        contactsconfig
        PRIVATE
            contactssettingswidget.cpp
            contactssettingswidget.h
            ${contactsresource_common_SRCS}
    )

    target_link_libraries(
        contactsconfig
        KPim6::AkonadiCore
        KF6::CalendarCore
        KF6::Codecs
        KPim6::AkonadiAgentBase
        KF6::Contacts
        KPim6::AkonadiWidgets
        KF6::I18n
        KF6::KIOWidgets
    )
    if(HAVE_ACTIVITY_SUPPORT)
        target_link_libraries(contactsconfig KPim6::PimCommonActivities)
    endif()
endif()

if(KDEPIM_BUILD_QTQUICK_CONFIG)
    kcoreaddons_add_plugin(contactsconfigquick
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    target_sources(
        contactsconfigquick
        PRIVATE
            contactsconfigquick.cpp
            contactsconfigquick.h
            ${contactsresource_common_SRCS}
    )

    qt_add_qml_module(contactsconfigquick
        URI org.kde.akonadi.contactsconfig
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/org/kde/akonadi/contactsconfig
        RESOURCE_PREFIX /qt/qml
        NO_PLUGIN
        DEPENDENCIES org.kde.akonadi org.kde.ki18n
        QML_FILES ConfigurationPage.qml
    )

    target_link_libraries(
        contactsconfigquick
        PRIVATE
            Qt6::Qml
            Qt6::Quick
            KF6::ConfigGui
            KF6::CoreAddons
            KF6::I18n
            KPim6::AkonadiCore
    )
endif()
