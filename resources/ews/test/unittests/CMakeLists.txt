#
#  SPDX-FileCopyrightText: 2015-2018 Krzysztof Nowicki <krissn@op.pl>
#
#  SPDX-License-Identifier: LGPL-2.0-or-later

kde_enable_exceptions()

add_library(
    uttesthelpers
    STATIC
    faketransferjob.cpp
    faketransferjob.h
)
target_link_libraries(
    uttesthelpers
    Qt::Core
    KF6::KIOCore
)

macro(akonadi_ews_add_ut_advanced utname extra_SRCS)
    add_executable(
        ${utname}
        ${utname}.cpp
        ${extra_SRCS}
    )
    target_link_libraries(
        ${utname}
        Qt::Test
        uttesthelpers
    )
    add_test(NAME ${utname} COMMAND ${utname})
endmacro(
    akonadi_ews_add_ut_advanced
    utname
)

macro(akonadi_ews_add_ut utname)
    akonadi_ews_add_ut_advanced(${utname} "")
    target_link_libraries(${utname} ewsclient)
endmacro(
    akonadi_ews_add_ut
    utname
)

# These stub the HTTP transfer through a KIO::http_post override (fakehttppost.h),
# but EwsRequest has sent its requests through a TransferJob of its own since 2024,
# so the stub no longer intercepts them and every one of them fails with an unknown
# protocol. Not built until the stub is ported to the transfer job:
# ewsmoveitemrequest_ut, ewsdeleteitemrequest_ut, ewsgetitemrequest_ut and
# ewsunsubscriberequest_ut.

akonadi_ews_add_ut(ewsattachment_ut)

akonadi_ews_add_ut(ewspkeyauthjob_ut)
target_link_libraries(
    ewspkeyauthjob_ut
    Qt::Network
    OpenSSL::Crypto
)

if(TARGET Qt::NetworkAuth)
    set(ewsoauth_ut_SRCS
        ewsoauth_ut_mock.cpp
        ewsoauth_ut_mock.h
        ${CMAKE_CURRENT_SOURCE_DIR}/../../ewsclient/auth/ewsabstractauth.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../ewsclient/auth/ewsoauth.cpp
    )
    akonadi_ews_add_ut_advanced(ewsoauth_ut "${ewsoauth_ut_SRCS}")
    target_link_libraries(
        ewsoauth_ut
        Qt::Widgets
        KF6::I18n
        Qt::WebEngineWidgets
    )
    target_compile_definitions(ewsoauth_ut PUBLIC -DEWSOAUTH_UNITTEST)
endif()

# The last test needs the client library and KCalendarCore only, so it is built
# while the ones above are not.
akonadi_ews_add_ut(ewsoccurrenceexclusions_ut)
target_link_libraries(ewsoccurrenceexclusions_ut KF6::CalendarCore)

# Runs the request against a local QTcpServer, so it does not need the stub above.
akonadi_ews_add_ut(ewsgetstreamingeventsrequest_ut)
target_link_libraries(ewsgetstreamingeventsrequest_ut Qt::Network)
