# SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
# SPDX-License-Identifier: BSD-3-Clause

set(_directoryresource_quick_dir ${CMAKE_CURRENT_LIST_DIR})

# The base class is compiled into each plugin so its QML type is registered in that plugin's module.
function(add_directoryresource_config_quick target)
    cmake_parse_arguments(ARG "" "URI" "SOURCES" ${ARGN})

    kcoreaddons_add_plugin(${target} INSTALL_NAMESPACE "pim6/akonadi/config")

    target_sources(
        ${target}
        PRIVATE
            ${ARG_SOURCES}
            ${_directoryresource_quick_dir}/directoryresourceconfigquickbase.cpp
            ${_directoryresource_quick_dir}/directoryresourceconfigquickbase.h
    )

    target_include_directories(${target} PRIVATE ${_directoryresource_quick_dir})

    set_source_files_properties(
        ${_directoryresource_quick_dir}/ConfigurationPage.qml
        PROPERTIES
            QT_RESOURCE_ALIAS
                ConfigurationPage.qml
    )

    string(REPLACE "." "/" _target_path ${ARG_URI})
    qt_add_qml_module(${target}
        URI ${ARG_URI}
        VERSION 1.0
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/${_target_path}
        RESOURCE_PREFIX /qt/qml
        NO_PLUGIN
        DEPENDENCIES org.kde.akonadi org.kde.ki18n
        QML_FILES ${_directoryresource_quick_dir}/ConfigurationPage.qml
    )

    target_link_libraries(
        ${target}
        PRIVATE
            KF6::ConfigGui
            KF6::CoreAddons
            KF6::I18n
            KPim6::AkonadiCore
            Qt6::Qml
            Qt6::Quick
    )
endfunction()
