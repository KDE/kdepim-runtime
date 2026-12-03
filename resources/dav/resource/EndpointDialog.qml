// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardDialog {
    id: root

    required property DavGroupwareConfigQuick settings
    property DavEndpoint endpoint: null
    property int endpointIndex: -1

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_davgroupware_resource"
    }

    title: root.endpoint ? _tr.i18nc("@title:window", "Edit DAV Endpoint") : _tr.i18nc("@title:window", "Add DAV Endpoint")
    standardButtons: Controls.Dialog.Ok | Controls.Dialog.Cancel

    footer: Controls.DialogButtonBox {
        id: buttonBox

        readonly property real removalSpace: removeButton.visible ? removeButton.width + spacing : 0

        standardButtons: root.standardButtons
        alignment: Qt.AlignRight
        leftPadding: root._horizontalContentPadding + (mirrored ? 0 : removalSpace)
        rightPadding: root._horizontalContentPadding + (mirrored ? removalSpace : 0)
        topPadding: root._verticalContentPadding
        bottomPadding: root._verticalContentPadding
        spacing: Kirigami.Units.mediumSpacing

        property Controls.Button removeButton: Controls.Button {
            parent: buttonBox
            x: buttonBox.mirrored ? buttonBox.width - root._horizontalContentPadding - width : root._horizontalContentPadding
            y: buttonBox.contentItem.y
            text: _tr.i18nc("@action:button", "Remove Endpoint")
            icon.name: "user-trash-symbolic"
            visible: root.endpoint !== null
            onClicked: {
                root.settings.removeEndpoint(root.endpointIndex);
                root.close();
            }
        }
    }

    onAccepted: {
        const values = {
            url: urlField.text,
            protocol: protocolField.currentValue,
            useDefaultCredentials: defaultCredentials.checked,
            username: usernameField.text,
            password: passwordField.text
        };
        const editedEndpoint = root.endpoint ?? root.settings.addEndpoint();
        editedEndpoint.url = values.url;
        editedEndpoint.protocol = values.protocol;
        editedEndpoint.useDefaultCredentials = values.useDefaultCredentials;
        editedEndpoint.username = values.username;
        editedEndpoint.password = values.password;
    }

    Binding {
        target: (buttonBox.standardButtons & Controls.Dialog.Ok) ? buttonBox.standardButton(Controls.Dialog.Ok) : null
        property: "enabled"
        value: urlField.text.trim().length > 0
    }

    FormCard.FormComboBoxDelegate {
        id: protocolField
        text: _tr.i18nc("@label:listbox", "Protocol:")
        textRole: "name"
        valueRole: "protocol"
        model: [
            { name: "CalDAV", protocol: DavEndpoint.CalDav },
            { name: "CardDAV", protocol: DavEndpoint.CardDav },
            { name: "GroupDAV", protocol: DavEndpoint.GroupDav }
        ]
        currentIndex: protocolField.model.findIndex(option => option.protocol === (root.endpoint?.protocol ?? DavEndpoint.CalDav))
    }

    FormCard.FormDelegateSeparator {}

    FormCard.FormTextFieldDelegate {
        id: urlField
        label: _tr.i18nc("@label:textbox", "Endpoint URL:")
        description: _tr.i18n("Enter the DAV URL provided by your service, including the path to your calendars or address books.")
        text: root.endpoint ? root.endpoint.url : ""
        inputMethodHints: Qt.ImhUrlCharactersOnly
    }

    FormCard.FormDelegateSeparator {}

    FormCard.FormCheckDelegate {
        id: defaultCredentials
        text: _tr.i18nc("@option:check", "Use resource credentials")
        checked: root.endpoint ? root.endpoint.useDefaultCredentials : true
    }

    FormCard.FormDelegateSeparator {
        visible: !defaultCredentials.checked
    }

    FormCard.FormTextFieldDelegate {
        id: usernameField
        label: _tr.i18nc("@label:textbox", "Username:")
        visible: !defaultCredentials.checked
        text: root.endpoint ? root.endpoint.username : ""
    }

    FormCard.FormDelegateSeparator {
        visible: !defaultCredentials.checked
    }

    FormCard.FormTextFieldDelegate {
        id: passwordField
        label: _tr.i18nc("@label:textbox", "Password:")
        visible: !defaultCredentials.checked
        text: root.endpoint ? root.endpoint.password : ""
        echoMode: TextInput.Password
    }
}
