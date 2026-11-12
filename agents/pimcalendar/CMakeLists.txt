#
#  SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>
#
#  SPDX-License-Identifier: LGPL-2.0-or-later

add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_pimcalendar_agent\")

kde_enable_exceptions()

add_executable(akonadi_pimcalendar_agent interfaces/pimcalendar_types.h)

ecm_qt_declare_logging_category(pimcalendar_common_SRCS HEADER pimcalendar_debug.h IDENTIFIER PIMCALENDAR_LOG CATEGORY_NAME org.kde.pim.pimcalendar
        DESCRIPTION "pimcalendar agent (kdepim-runtime)"
        OLD_CATEGORY_NAMES log_pimcalendar
        EXPORT KDEPIMRUNTIME
)

qt_add_dbus_adaptor(pimcalendaragent_SRCS
        interfaces/org.kde.pim.calendar1.Management.xml
        pimcalendaragent.h
        Akonadi::PimCalendarAgent
)

qt_add_dbus_adaptor(pimcalendaragent_SRCS
        interfaces/org.kde.pim.calendar1.Server.xml
        pimcalendarserver.h
        Akonadi::PimCalendarServer
)

qt_add_dbus_adaptor(pimcalendaragent_SRCS
        interfaces/org.kde.pim.calendar1.Server.Calendar.xml
        pimcalendarcalendar.h
        Akonadi::PimCalendarCalendar
)

target_sources(
    akonadi_pimcalendar_agent
    PRIVATE
        pimcalendaragent.cpp
        pimcalendaragent.h
        pimcalendarserver.cpp
        pimcalendarserver.h
        pimcalendarcalendar.cpp
        pimcalendarcalendar.h
        ${pimcalendaragent_SRCS}
        ${pimcalendar_common_SRCS}
)

target_link_libraries(
    akonadi_pimcalendar_agent
    KPim6::AkonadiAgentBase
    KPim6::AkonadiCore
    KF6::CalendarCore
    Qt6::DBus
)

install(
    TARGETS
        akonadi_pimcalendar_agent
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)
install(FILES pimcalendar.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")
