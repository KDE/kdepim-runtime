#
#  SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>
#
#  SPDX-License-Identifier: LGPL-2.0-or-later

add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_pimdataprovider_agent\")

kde_enable_exceptions()

add_executable(akonadi_pimdataprovider_agent pimdataprovider_types.h)

ecm_qt_declare_logging_category(pimdataprovider_common_SRCS
        HEADER pimdataprovider_debug.h
        IDENTIFIER PIMDATAPROVIDER_LOG
        CATEGORY_NAME org.kde.pim.pimdataprovider
        DESCRIPTION "pimdataprovider agent (kdepim-runtime)"
        OLD_CATEGORY_NAMES log_pimdataprovider
        EXPORT KDEPIMRUNTIME
)

qt_add_dbus_adaptor(pimdataprovideragent_SRCS
        interfaces/org.pim.dataprovider.Calendar.Management.xml
        calendarservermanager.h
        Akonadi::CalendarServerManager
        calendarmanagementadaptor
        CalendarManagementAdaptor
)

qt_add_dbus_adaptor(pimdataprovideragent_SRCS
        interfaces/org.pim.dataprovider.Contact.Management.xml
        contactservermanager.h
        Akonadi::ContactServerManager
        contactmanagementadaptor
        ContactManagementAdaptor
)

qt_add_dbus_adaptor(pimdataprovideragent_SRCS
        interfaces/org.pim.dataprovider.Calendar.Server.xml
        calendarserver.h
        Akonadi::CalendarServer
        calendarserveradaptor
        CalendarServerAdaptor
)

qt_add_dbus_adaptor(pimdataprovideragent_SRCS
        interfaces/org.pim.dataprovider.Contact.Server.xml
        contactserver.h
        Akonadi::ContactServer
        contactserveradaptor
        ContactServerAdaptor
)

qt_add_dbus_adaptor(pimdataprovideragent_SRCS
        interfaces/org.pim.dataprovider.Calendar.Server.Calendar.xml
        pimdataprovidercalendar.h
        Akonadi::PimDataProviderCalendar
        calendaradaptor
        CalendarAdaptor
)

qt_add_dbus_adaptor(pimdataprovideragent_SRCS
        interfaces/org.pim.dataprovider.Contact.Server.Contact.xml
        pimdataprovidercontact.h
        Akonadi::PimDataProviderContact
        contactadaptor
        ContactAdaptor
)

target_sources(
    akonadi_pimdataprovider_agent
    PRIVATE
        helpers.cpp
        helpers.h
        pimdataprovideragent.cpp
        pimdataprovideragent.h
        managerbase.cpp
        managerbase.h
        calendarservermanager.cpp
        calendarservermanager.h
        contactservermanager.cpp
        contactservermanager.h
        serverbase.cpp
        serverbase.h
        calendarserver.cpp
        calendarserver.h
        contactserver.cpp
        contactserver.h
        pimdataprovidercollection.cpp
        pimdataprovidercollection.h
        pimdataprovidercalendar.cpp
        pimdataprovidercalendar.h
        pimdataprovidercontact.cpp
        pimdataprovidercontact.h
        ${pimdataprovideragent_SRCS}
        ${pimdataprovider_common_SRCS}
)

target_link_libraries(
    akonadi_pimdataprovider_agent
    KPim6::AkonadiAgentBase
    KPim6::AkonadiCore
    KF6::CalendarCore
    KF6::Contacts
    KF6::ConfigCore
    Qt6::DBus
)

install(
    TARGETS
        akonadi_pimdataprovider_agent
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)
install(FILES pimdataprovider.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")
