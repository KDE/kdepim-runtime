add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_imap_resource\")

set(WITH_GMAIL_XOAUTH2 TRUE)

configure_file(config-imap.h.in ${CMAKE_CURRENT_BINARY_DIR}/config-imap.h)

set(imap_common_SRCS
    settings.cpp
    settings.h
    imapaccount.cpp
    imapaccount.h
    oauthprovider.h
)

ecm_qt_declare_logging_category(imap_common_SRCS
    HEADER imapresource_debug.h
    IDENTIFIER IMAPRESOURCE_LOG
    CATEGORY_NAME org.kde.pim.imapresource
    DESCRIPTION "imap resource (kdepim-runtime)"
    OLD_CATEGORY_NAMES log_imapresource
    EXPORT KDEPIMRUNTIME
)
ecm_qt_declare_logging_category(imap_common_SRCS
    HEADER imapresource_trace.h
    IDENTIFIER IMAPRESOURCE_TRACE
    CATEGORY_NAME org.kde.pim.imapresource.trace
    DESCRIPTION "imap resource trace (kdepim-runtime)"
    EXPORT KDEPIMRUNTIME
)

kcfg_generate_dbus_interface(${CMAKE_CURRENT_SOURCE_DIR}/imapresource.kcfg org.kde.Akonadi.Imap.Settings)
kconfig_add_kcfg_files(imap_common_SRCS settingsbase.kcfgc)

qt_add_dbus_adaptor(imap_common_SRCS
    ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.Imap.Settings.xml settings.h Settings
)

########### next target ###############

set(imapresource_LIB_SRCS
    addcollectiontask.cpp
    additemtask.cpp
    batchfetcher.cpp
    changecollectiontask.cpp
    changeitemsflagstask.cpp
    changeitemtask.cpp
    expungecollectiontask.cpp
    highestmodseqattribute.cpp
    imapresource.cpp
    imapflags.cpp
    messagehelper.cpp
    movecollectiontask.cpp
    moveitemstask.cpp
    noselectattribute.cpp
    noinferiorsattribute.cpp
    passwordrequesterinterface.cpp
    removecollectionrecursivetask.cpp
    resourcestateinterface.cpp
    resourcetask.cpp
    retrievecollectionmetadatatask.cpp
    retrievecollectionstask.cpp
    retrieveitemtask.cpp
    retrieveitemstask.cpp
    searchtask.cpp
    sessionpool.cpp
    uidvalidityattribute.cpp
    uidnextattribute.cpp
    imapidlemanager.cpp
    resourcestate.cpp
    collectionmetadatahelper.cpp
    addcollectiontask.h
    additemtask.h
    batchfetcher.h
    changecollectiontask.h
    changeitemsflagstask.h
    changeitemtask.h
    expungecollectiontask.h
    highestmodseqattribute.h
    imapflags.h
    imapresource.h
    messagehelper.h
    movecollectiontask.h
    moveitemstask.h
    noselectattribute.h
    noinferiorsattribute.h
    passwordrequesterinterface.h
    removecollectionrecursivetask.h
    resourcestateinterface.h
    resourcetask.h
    retrievecollectionmetadatatask.h
    retrievecollectionstask.h
    retrieveitemtask.h
    retrieveitemstask.h
    searchtask.h
    sessionpool.h
    uidvalidityattribute.h
    uidnextattribute.h
    imapidlemanager.h
    resourcestate.h
    collectionmetadatahelper.h
    ${imap_common_SRCS}
)

qt_generate_dbus_interface( ${CMAKE_CURRENT_SOURCE_DIR}/imapresource.h org.kde.Akonadi.Imap.Resource.xml OPTIONS -a)
qt_add_dbus_adaptor(imapresource_LIB_SRCS
    ${CMAKE_CURRENT_BINARY_DIR}/org.kde.Akonadi.Imap.Resource.xml
    imapresource.h ImapResource
)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_library(imapresource STATIC ${imapresource_LIB_SRCS})

if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        imapresource
        PROPERTIES
            UNITY_BUILD
                ON
    )
    # They need PasswordRequester, which only akonadi_imap_resource provides: keep them out of the objects the autotests pull in
    set_source_files_properties(
        imapresource.cpp
        resourcestate.cpp
        ${CMAKE_CURRENT_BINARY_DIR}/resourceadaptor.cpp
        PROPERTIES
            SKIP_UNITY_BUILD_INCLUSION
                ON
    )
endif()

target_link_libraries(
    imapresource
    PUBLIC
        Qt::DBus
        Qt::Network
        KF6::ConfigGui
        KF6::I18n
        KF6::Notifications
        KPim6::AkonadiAgentWidgetBase # Widgets due to KMessageBox in ResourceState TODO FIXME
        KPim6::AkonadiCore
        KPim6::AkonadiMime
        KPim6::IdentityManagementCore
        KPim6::IMAP
        KPim6::MailTransport
        KF6::Mime
        KF6::KIOWidgets # SslUi
        qt6keychain
        akonadi-singlefileresource
)

########### next target ###############

add_executable(akonadi_imap_resource)
target_sources(
    akonadi_imap_resource
    PRIVATE
        main.cpp
        settingspasswordrequester.cpp
        passwordrequester.cpp
        gmailpasswordrequester.cpp
        outlookpasswordrequester.cpp
        oauthclients.h
        settingspasswordrequester.h
        passwordrequester.h
        gmailpasswordrequester.h
        outlookpasswordrequester.h
)

install(FILES imapresource.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")

install(FILES akonadi_imap_resource.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})

if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        akonadi_imap_resource
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

if(APPLE)
    embed_info_plist(
	akonadi_imap_resource
	"org.kde.Akonadi.Imap"
	"KDE Akonadi IMAP Resource"
    )
endif()

target_link_libraries(
    akonadi_imap_resource
    PUBLIC
        Qt::DBus
        KPim6::AkonadiCore
        KPim6::IMAP
        KPim6::MailTransport
        KF6::Mime
        KPim6::AkonadiMime
        KPim6::AkonadiAgentWidgetBase # Widgets due to KMessageBox in ResourceState TODO FIXME
        KPim6::IdentityManagementCore
        KPim6::GAPICore
        KF6::I18n
        KF6::ConfigGui
        imapresource
)

install(FILES org.kde.akonadi_imap_resource.desktop DESTINATION ${KDE_INSTALL_APPDIR})

install(
    TARGETS
        akonadi_imap_resource
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)

if(BUILD_TESTING)
    add_subdirectory(autotests)
    add_subdirectory(tests)
endif()

################################## Config plugin ##############################
if(KDEPIM_BUILD_WIDGETS_CONFIG)
    kcoreaddons_add_plugin(imapconfig
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            imapconfig
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    ki18n_wrap_ui(imapconfig setupserverview_desktop.ui)

    target_sources(
        imapconfig
        PRIVATE
            imapconfig.cpp
            serverinfodialog.cpp
            setupserver.cpp
            subscriptiondialog.cpp
            serverinfodialog.h
            setupserver.h
            subscriptiondialog.h
            ${imap_common_SRCS}
    )

    target_link_libraries(
        imapconfig
        PUBLIC
            KF6::WidgetsAddons
            KF6::I18n
            KF6::Notifications
            KPim6::AkonadiCore
            KPim6::IMAP
            KPim6::MailTransport
            KPim6::AkonadiWidgets
            KPim6::AkonadiAgentWidgetBase
            KPim6::AkonadiMime
            KPim6::IdentityManagementCore
            KPim6::IdentityManagementWidgets
            KF6::KIOWidgets # SslUi
            qt6keychain
            folderarchivesettings
    )

    if(HAVE_ACTIVITY_SUPPORT)
        target_link_libraries(imapconfig PUBLIC KPim6::PimCommonActivities)
    endif()
endif()

################################## Quick config plugin ########################
if(KDEPIM_BUILD_QTQUICK_CONFIG)
    kcoreaddons_add_plugin(imapconfigquick
        INSTALL_NAMESPACE "pim6/akonadi/config"
    )

    if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
        set_target_properties(
            imapconfigquick
            PROPERTIES
                UNITY_BUILD
                    ON
        )
    endif()

    target_sources(
        imapconfigquick
        PRIVATE
            imapconfigquick.cpp
            imapconfigquick.h
            oauthclients.h
            ${imap_common_SRCS}
    )

    qt_add_qml_module(imapconfigquick
        URI org.kde.akonadi.imapconfig
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/org/kde/akonadi/imapconfig
        RESOURCE_PREFIX /qt/qml
        NO_PLUGIN
        DEPENDENCIES org.kde.akonadi org.kde.ki18n
        QML_FILES ConfigurationPage.qml
    )

    target_link_libraries(
        imapconfigquick
        PRIVATE
            Qt6::DBus
            Qt6::Qml
            Qt6::Quick
            KF6::ConfigGui
            KF6::CoreAddons
            KF6::I18n
            KF6::Notifications
            KPim6::AkonadiCore
            KPim6::GAPICore
            KPim6::IMAP
            KPim6::MailTransport
            qt6keychain
    )
endif()
