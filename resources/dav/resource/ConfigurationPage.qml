// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.ki18n
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.akonadi as Akonadi

Akonadi.AgentConfigurationPage {
    id: root

    readonly property DavGroupwareConfigQuick settings: root.configuration.controller as DavGroupwareConfigQuick

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_davgroupware_resource"
    }

    title: _tr.i18nc("@title:window", "DAV Resource Configuration")

    header: Kirigami.InlineMessage {
        position: Kirigami.InlineMessage.Position.Header
        visible: text.length > 0
        text: root.settings.errorMessage
        type: Kirigami.MessageType.Information
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit
        autoSeparators: true

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Display name:")
            text: root.settings.displayName
            onTextEdited: root.settings.displayName = text
        }

        FormCard.FormSpinBoxDelegate {
            label: _tr.i18nc("@label:spinbox", "Refresh interval (minutes):")
            from: 1
            to: 1440
            value: root.settings.refreshInterval
            onValueModified: root.settings.refreshInterval = value
        }

        FormCard.FormCheckDelegate {
            text: _tr.i18nc("@option:check", "Read only")
            checked: root.settings.readOnly
            onToggled: root.settings.readOnly = checked
        }
    }

    FormCard.FormHeader {
        title: _tr.i18nc("@title:group", "Credentials")
    }

    FormCard.FormCard {
        autoSeparators: true

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Username:")
            description: _tr.i18n("These credentials are used unless an endpoint specifies its own credentials.")
            text: root.settings.username
            onTextEdited: root.settings.username = text
        }

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Password:")
            text: root.settings.password
            echoMode: TextInput.Password
            onTextEdited: root.settings.password = text
        }
    }

    FormCard.FormHeader {
        title: _tr.i18nc("@title:group", "DAV Endpoints")
    }

    FormCard.FormCard {
        autoSeparators: true

        Repeater {
            model: root.settings.endpoints

            delegate: FormCard.FormButtonDelegate {
                id: endpointButton

                required property DavEndpoint modelData
                required property int index

                text: modelData?.url ?? ""
                description: {
                    switch (modelData?.protocol) {
                    case DavEndpoint.CalDav:
                        return "CalDAV";
                    case DavEndpoint.CardDav:
                        return "CardDAV";
                    case DavEndpoint.GroupDav:
                        return "GroupDAV";
                    default:
                        return "";
                    }
                }
                enabled: modelData !== null
                icon.name: "folder-remote"
                onClicked: {
                    endpointDialogLoader.endpoint = endpointButton.modelData;
                    endpointDialogLoader.endpointIndex = endpointButton.index;
                    endpointDialogLoader.active = true;
                }
            }
        }

        FormCard.FormButtonDelegate {
            text: _tr.i18nc("@action:button", "Add Endpoint")
            icon.name: "list-add"
            onClicked: {
                endpointDialogLoader.endpoint = null;
                endpointDialogLoader.endpointIndex = -1;
                endpointDialogLoader.active = true;
            }
        }
    }

    Loader {
        id: endpointDialogLoader

        property DavEndpoint endpoint: null
        property int endpointIndex: -1

        active: false
        sourceComponent: EndpointDialog {
            settings: root.settings
            endpoint: endpointDialogLoader.endpoint
            endpointIndex: endpointDialogLoader.endpointIndex
            onClosed: endpointDialogLoader.active = false
            Component.onCompleted: open()
        }
    }
}
