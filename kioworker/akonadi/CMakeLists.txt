add_library(
    kio_akonadi
    MODULE
    akonadiworker.cpp
    akonadiworker.h
)

if(COMPILE_WITH_UNITY_CMAKE_SUPPORT)
    set_target_properties(
        kio_akonadi
        PROPERTIES
            UNITY_BUILD
                ON
    )
endif()

ecm_qt_declare_logging_category(kio_akonadi HEADER akonadiworker_debug.h IDENTIFIER AKONADIWORKER_LOG CATEGORY_NAME org.kde.pim.akonadiworker
    DESCRIPTION "kioworker (akonadi)"
    OLD_CATEGORY_NAMES log_akonadislave org.kde.pim.akonadislave
    EXPORT KDEPIMRUNTIME
)

target_link_libraries(
    kio_akonadi
    KF6::KIOCore
    KPim6::AkonadiCore
    KF6::I18n
    Qt::Widgets
)
set_target_properties(
    kio_akonadi
    PROPERTIES
        OUTPUT_NAME
            "akonadi"
)

install(TARGETS kio_akonadi DESTINATION ${KDE_INSTALL_PLUGINDIR}/kf6/kio)
