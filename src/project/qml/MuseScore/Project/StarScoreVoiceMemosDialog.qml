/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * StarScore Studio — (1.42.0) Add voice memo ideas: the Mac's Voice Memos, newest first. Tick the ones for this song
 * (memos already added to a song are hidden unless asked for), play one to check it, then add: each becomes
 * "Idea N · Dec 1" in the song.
 */
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents
import MuseScore.Project

StyledDialogView {
    id: root

    title: qsTrc("starscore", "Add voice memo ideas")

    contentWidth: 560
    contentHeight: 520
    margins: 16

    VoiceMemosModel {
        id: memosModel
    }

    Component.onCompleted: {
        memosModel.load()
    }

    onClosed: memosModel.stop()

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        StyledTextLabel {
            Layout.fillWidth: true
            text: qsTrc("starscore", "Tick the memos that are ideas for %1. Each one is stored in the song and named for you "
                        + "(“Idea 3 · Dec 1”).").arg(memosModel.songTitle)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignLeft
        }

        // why the list is empty, and what to do
        ColumnLayout {
            Layout.fillWidth: true
            visible: memosModel.problem !== ""
            spacing: 8
            StyledTextLabel {
                Layout.fillWidth: true
                text: memosModel.problem
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignLeft
            }
            RowLayout {
                spacing: 8
                FlatButton {
                    visible: memosModel.needsPermission
                    text: qsTrc("starscore", "Open Full Disk Access settings")
                    onClicked: memosModel.openPrivacySettings()
                }
                FlatButton {
                    text: qsTrc("starscore", "Open Voice Memos")
                    onClicked: memosModel.openVoiceMemos()
                }
                FlatButton {
                    text: qsTrc("starscore", "Look again")
                    onClicked: memosModel.load()
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: memosModel.problem === ""
            color: ui.theme.textFieldColor
            border.width: 1
            border.color: ui.theme.strokeColor
            radius: 3

            StyledListView {
                id: memoList
                anchors.fill: parent
                anchors.margins: 6
                spacing: 2
                model: memosModel.memos

                property real keptY: -1
                Connections {
                    target: memosModel
                    function onChanged() {
                        if (memoList.keptY < 0) {
                            return
                        }
                        const y = memoList.keptY
                        memoList.keptY = -1
                        Qt.callLater(function() { memoList.contentY = y })
                    }
                }

                delegate: RowLayout {
                    required property var modelData

                    readonly property bool canTick: modelData.available && !modelData.inThisSong
                    readonly property bool isPlaying: memosModel.playing === modelData.id

                    width: ListView.view.width
                    spacing: 6

                    CheckBox {
                        enabled: canTick
                        checked: modelData.selected || modelData.inThisSong
                        onClicked: {
                            memoList.keptY = memoList.contentY
                            memosModel.toggle(modelData.id)
                        }
                    }

                    FlatButton {
                        Layout.preferredWidth: 32
                        enabled: modelData.available
                        text: isPlaying ? "■" : "▶"
                        toolTipTitle: isPlaying ? qsTrc("starscore", "Stop") : qsTrc("starscore", "Play it")
                        onClicked: memosModel.play(modelData.id)
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        StyledTextLabel {
                            Layout.fillWidth: true
                            text: modelData.title
                            font: ui.theme.bodyBoldFont
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideRight
                        }
                        StyledTextLabel {
                            Layout.fillWidth: true
                            text: (isPlaying ? memosModel.playPosition : modelData.when + (modelData.length ? " · " + modelData.length : ""))
                                  + (modelData.inThisSong ? qsTrc("starscore", " · already in this song")
                                     : modelData.filedIn ? qsTrc("starscore", " · in %1").arg(modelData.filedIn) : "")
                                  + (modelData.available ? "" : qsTrc("starscore", " · still in iCloud: play it once in Voice Memos"))
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideRight
                            opacity: 0.75
                        }
                    }

                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            CheckBox {
                visible: memosModel.filedCount > 0
                text: qsTrc("starscore", "Show the %1 already added to songs").arg(memosModel.filedCount)
                checked: memosModel.showFiled
                onClicked: memosModel.showFiled = !checked
            }

            Item { Layout.fillWidth: true }

            FlatButton {
                text: qsTrc("global", "Cancel")
                onClicked: root.hide()
            }
            FlatButton {
                accentButton: true
                enabled: memosModel.selectedCount > 0
                text: memosModel.selectedCount === 0 ? qsTrc("starscore", "Add")
                      : memosModel.selectedCount === 1 ? qsTrc("starscore", "Add 1 idea")
                      : qsTrc("starscore", "Add %1 ideas").arg(memosModel.selectedCount)
                onClicked: {
                    if (memosModel.add()) {
                        root.ret = { "errcode": 0 }
                        root.hide()
                    }
                }
            }
        }
    }
}
