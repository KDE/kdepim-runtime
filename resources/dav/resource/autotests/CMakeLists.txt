# SPDX-FileCopyrightText: 2026 Till Adam <adam@kde.org>
# SPDX-License-Identifier: GPL-2.0-or-later

include(ECMAddTests)

ecm_add_test(
    davutilstest.cpp
    ../utils.cpp
    ../attributes/ctagattribute.cpp
    ../attributes/davprotocolattribute.cpp
    ../attributes/davpushattribute.cpp
    ../attributes/remotectagattribute.cpp
    ../attributes/remotesynctokenattribute.cpp
    ../attributes/synctokenattribute.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/../davresource_debug.cpp
    TEST_NAME davutilstest
    NAME_PREFIX "dav-"
    LINK_LIBRARIES
        Qt::Test
        KF6::CalendarCore
        KF6::Contacts
        KF6::DAV
        KF6::I18n
        KPim6::AkonadiCore
)
target_include_directories(
    davutilstest
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_CURRENT_BINARY_DIR}/..
)
