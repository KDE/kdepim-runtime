#
#  SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>
#
#  SPDX-License-Identifier: LGPL-2.0-or-later

add_definitions(-DTRANSLATION_DOMAIN=\"akonadi_pimcalendar_agent\")

kde_enable_exceptions()

add_executable(akonadi_pimcalendar_agent)

target_sources(
    akonadi_pimcalendar_agent
    PRIVATE
        pimcalendaragent.cpp
        pimcalendaragent.h
)

target_link_libraries(
    akonadi_pimcalendar_agent
    KPim6::AkonadiAgentBase
    KPim6::AkonadiCore
)

install(
    TARGETS
        akonadi_pimcalendar_agent
        ${KDE_INSTALL_TARGETS_DEFAULT_ARGS}
)
install(FILES pimcalendar.desktop DESTINATION "${KDE_INSTALL_DATAROOTDIR}/akonadi/agents")
