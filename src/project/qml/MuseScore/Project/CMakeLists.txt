# SPDX-License-Identifier: GPL-3.0-only
# MuseScore-Studio-CLA-applies
#
# MuseScore Studio
# Music Composition & Notation
#
# Copyright (C) 2021 MuseScore Limited and others
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License version 3 as
# published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

muse_create_qml_module(project_qml FOR project)

qt_add_qml_module(project_qml
    URI MuseScore.Project
    VERSION 1.0
    SOURCES
        audiogenerationsettingsmodel.cpp
        audiogenerationsettingsmodel.h
        enums.cpp
        enums.h
        internal/Export/exportdialogmodel.cpp
        internal/Export/exportdialogmodel.h
        internal/ConvertFileToScore/convertfiletoscoremodel.cpp
        internal/ConvertFileToScore/convertfiletoscoremodel.h
        internal/ConvertFileToScore/filelistmodel.cpp
        internal/ConvertFileToScore/filelistmodel.h
        internal/ConvertFileToScore/reviewscorequalitymodel.cpp
        internal/ConvertFileToScore/reviewscorequalitymodel.h
        internal/NewScore/additionalinfomodel.cpp
        internal/NewScore/additionalinfomodel.h
        internal/NewScore/newscoremodel.cpp
        internal/NewScore/newscoremodel.h
        internal/NewScore/templatepaintview.cpp
        internal/NewScore/templatepaintview.h
        internal/NewScore/templatesmodel.cpp
        internal/NewScore/templatesmodel.h
        internal/Properties/projectpropertiesmodel.cpp
        internal/Properties/projectpropertiesmodel.h
        internal/ScoresPage/abstractscoresmodel.cpp
        internal/ScoresPage/abstractscoresmodel.h
        internal/ScoresPage/cloudscoresmodel.cpp
        internal/ScoresPage/cloudscoresmodel.h
        internal/ScoresPage/cloudscorestatuswatcher.cpp
        internal/ScoresPage/cloudscorestatuswatcher.h
        internal/ScoresPage/pixmapscorethumbnailview.cpp
        internal/ScoresPage/pixmapscorethumbnailview.h
        internal/ScoresPage/recentscoresmodel.cpp
        internal/ScoresPage/recentscoresmodel.h
        internal/ScoresPage/scorespagemodel.cpp
        internal/ScoresPage/scorespagemodel.h
        internal/ScoresPage/scorethumbnailloader.cpp
        internal/ScoresPage/scorethumbnailloader.h
        internal/StarScore/starscorebarmodel.cpp
        internal/StarScore/starscorebarmodel.h
        internal/StarScore/starscoreeditmodel.cpp
        internal/StarScore/starscoreeditmodel.h
        internal/StarScore/songsettingsmodel.cpp
        internal/StarScore/songsettingsmodel.h
        internal/StarScore/voicememosmodel.cpp
        internal/StarScore/voicememosmodel.h
        internal/StarScore/copylayoutmodel.cpp
        internal/StarScore/copylayoutmodel.h
        internal/StarScore/newstarscoremodel.cpp
        internal/StarScore/newstarscoremodel.h
        internal/StarScore/songbooksvisibilitymodel.cpp
        internal/StarScore/flexibleviewmodel.cpp
        internal/StarScore/flexibleviewmodel.h
        internal/StarScore/notecolorsviewmodel.cpp
        internal/StarScore/songhubmodel.cpp
        internal/StarScore/songhubmodel.h
        internal/StarScore/chordcharteditormodel.cpp
        internal/StarScore/chordcharteditormodel.h
        internal/StarScore/notecolorsviewmodel.h
        internal/StarScore/songbooksvisibilitymodel.h
        internal/StarScore/starscorestylesmodel.cpp
        internal/StarScore/starscorestylesmodel.h
        internal/StarScore/addsolomodel.cpp
        internal/StarScore/addsolomodel.h
        internal/StarScore/additivetimesigmodel.cpp
        internal/StarScore/additivetimesigmodel.h
        internal/StarScore/playerannotationmodel.cpp
        internal/StarScore/playerannotationmodel.h
        internal/StarScore/partmutesmodel.cpp
        internal/StarScore/partmutesmodel.h
        internal/StarScore/bandexportmodel.cpp
        internal/StarScore/updateallsheetsmodel.cpp
        internal/StarScore/updateallsheetsmodel.h
        internal/StarScore/bandexportmodel.h
        internal/StarScore/organizermodel.cpp
        internal/StarScore/organizermodel.h
        internal/StarScore/rostermodel.cpp
        internal/StarScore/rostermodel.h
        internal/StarScore/recordingsmodel.cpp
        internal/StarScore/recordingsmodel.h
        internal/StarScore/comparepartsmodel.cpp
        internal/StarScore/comparepartsmodel.h
        internal/StarScore/voiceordermodel.cpp
        internal/StarScore/autosavearchivemodel.cpp
        internal/StarScore/autosavearchivemodel.h
        internal/StarScore/voiceordermodel.h
        internal/StarScore/importmodel.cpp
        internal/StarScore/importmodel.h
        internal/StarScore/referencepanelmodel.cpp
        internal/StarScore/referencepanelmodel.h
        internal/StarScore/auditpanelmodel.cpp
        internal/StarScore/auditpanelmodel.h
        internal/StarScore/todopanelmodel.cpp
        internal/StarScore/todopanelmodel.h
        internal/StarScore/practicepanelmodel.cpp
        internal/StarScore/practicepanelmodel.h
        internal/StarScore/fallingnotesview.cpp
        internal/StarScore/fallingnotesview.h
        internal/StarScore/auditlibrarymodel.cpp
        internal/StarScore/auditlibrarymodel.h
        internal/StarScore/dashboardmodel.cpp
        internal/StarScore/dashboardmodel.h
        internal/StarScore/sololearningmodel.cpp
        internal/StarScore/sololearningmodel.h
        internal/StarScore/starscoresongs.h
        internal/StarScore/songbookmodel.cpp
        internal/StarScore/songbookmodel.h
        internal/StarScore/songbookpages.cpp
        internal/StarScore/songbookpages.h
        internal/StarScore/practicemodel.cpp
        internal/StarScore/practicemodel.h
        internal/StarScore/practicerunnermodel.cpp
        internal/StarScore/practicerunnermodel.h
        internal/StarScore/practiceflagmodel.cpp
        internal/StarScore/practiceflagmodel.h
    QML_FILES
        AlsoShareAudioComDialog.qml
        AskSaveLocationTypeDialog.qml
        AudioGenerationSettings.qml
        AudioGenerationSettingsDialog.qml
        ExportDialog.qml
        ConvertFileProcessingDialog.qml
        ConvertFileToScoreDialog.qml
        DeleteCloudScoreDialog.qml
        ReviewScoreQualityPanel.qml
        internal/ConvertFileToScore/SelectFilePage.qml
        internal/ConvertFileToScore/LinkPastePanel.qml
        internal/ConvertFileToScore/ConvertFromLinkPanel.qml
        internal/ConvertFileToScore/LinkEntryPage.qml
        internal/ConvertFileToScore/SelectedFilesPage.qml
        internal/ConvertFileToScore/MultipleFilesPanel.qml
        internal/ConvertFileToScore/SingleFilePanel.qml
        internal/ConvertFileToScore/FileItem.qml
        internal/ConvertFileToScore/FileRequirements.qml
        internal/ConvertFileToScore/FileRequirementsPopup.qml
        internal/ConvertFileToScore/ConvertButtonBox.qml
        internal/ConvertFileToScore/SaveAsField.qml
        internal/ConvertFileToScore/TermsOfUseCheckBox.qml
        internal/ConvertFileToScore/ScoreQualityRatingPanel.qml
        internal/ConvertFileToScore/ScoreQualityFeedbackPanel.qml
        internal/Export/AudioSettings.qml
        internal/Export/ExportOptionItem.qml
        internal/Export/ExportOptionsView.qml
        internal/Export/ExportScoresListView.qml
        internal/Export/ExportSettingsPage.qml
        internal/Export/LrcSettingsPage.qml
        internal/Export/MeiSettingsPage.qml
        internal/Export/MidiSettingsPage.qml
        internal/Export/MnxSettingsPage.qml
        internal/Export/Mp3SettingsPage.qml
        internal/Export/Mp4SettingsPage.qml
        internal/Export/MusicXmlSettingsPage.qml
        internal/Export/OggSettingsPage.qml
        internal/Export/FlacSettingsPage.qml
        internal/Export/WavSettingsPage.qml
        internal/Export/AacSettingsPage.qml
        internal/Export/PdfSettingsPage.qml
        internal/Export/PngSettingsPage.qml
        internal/Export/SvgSettingsPage.qml
        internal/Migration/MigrationContentFor362.qml
        internal/Migration/MigrationContentForPre362.qml
        internal/NewScore/AdditionalInfoView.qml
        internal/NewScore/ChooseInstrumentsAndTemplatesPage.qml
        internal/NewScore/CreateFromTemplatePage.qml
        internal/NewScore/GeneralInfoItem.qml
        internal/NewScore/GeneralInfoView.qml
        internal/NewScore/KeySignature.qml
        internal/NewScore/KeySignatureListView.qml
        internal/NewScore/KeySignatureSettings.qml
        internal/NewScore/MeasuresSettings.qml
        internal/NewScore/ScoreInfoPage.qml
        internal/NewScore/TemplatePreview.qml
        internal/NewScore/TempoSettings.qml
        internal/NewScore/TimeSignatureFraction.qml
        internal/NewScore/TimeSignatureSettings.qml
        internal/NewScore/TimeSignatureView.qml
        internal/NewScore/TitleListView.qml
        internal/Properties/ProjectPropertiesFileInfoPanel.qml
        internal/Properties/ProjectPropertiesView.qml
        internal/Properties/PropertyItem.qml
        internal/SaveToCloud/SaveLocationOption.qml
        internal/ScoresPage/CloudScoreIndicatorButton.qml
        internal/ScoresPage/RecentScoresView.qml
        internal/ScoresPage/ScoreGridItem.qml
        internal/ScoresPage/ScoreItemMenuButton.qml
        internal/ScoresPage/ScoreListItem.qml
        internal/ScoresPage/ScoreProcessingPlaceholder.qml
        internal/ScoresPage/ScoreThumbnail.qml
        Message.qml
        MigrationDialog.qml
        NewScoreDialog.qml
        ProjectPropertiesDialog.qml
        ProjectUploadedDialog.qml
        SaveToCloudDialog.qml
        ScoresGridView.qml
        ScoresListView.qml
        ScoresPage.qml
        ScoresView.qml
        UploadProgressDialog.qml
        StarScoreBar.qml
        StarScoreReferencePanel.qml
        StarScoreAuditPanel.qml
        StarScoreTodoPanel.qml
        StarScorePracticePanel.qml
        StarScorePracticeWindow.qml
        StarScoreChordChartWindow.qml
        AuditLibraryDialog.qml
        StarScoreDashboard.qml
        StarScoreSongHub.qml
        StarScoreSongbooks.qml
        StarScorePractice.qml
        PracticeRunnerDialog.qml
        PracticeFlagDialog.qml
        StarScoreEditDialog.qml
        StarScoreSongSettingsDialog.qml
        StarScoreVoiceMemosDialog.qml
        CopyLayoutDialog.qml
        NewStarScoreDialog.qml
        AddArrangementDialog.qml
        StarScoreStylesDialog.qml
        AddSoloDialog.qml
        AdditiveTimeSigDialog.qml
        PlayerAnnotationDialog.qml
        PartMutesDialog.qml
        BandExportDialog.qml
        UpdateAllSheetsDialog.qml
        OrganizerDialog.qml
        BandRosterDialog.qml
        RecordingsDialog.qml
        ComparePartsDialog.qml
        VoiceOrderDialog.qml
        AutosaveArchiveDialog.qml
        StarScoreImportDialog.qml
    RESOURCES
        internal/Migration/migration.png
        internal/SaveToCloud/images/Cloud.png
        internal/SaveToCloud/images/Laptop.png
        internal/ScoresPage/images/Placeholder_GP.png
        internal/ScoresPage/images/Placeholder_MEI.png
        internal/ScoresPage/images/Placeholder_MIDI.png
        internal/ScoresPage/images/Placeholder_MXML.png
        internal/ScoresPage/images/Placeholder_Other.png
        resources/AudioCom_Waveform.png
        resources/PublishScores.png
        resources/ScoreProcessing.png
    IMPORTS
        TARGET muse_ui_qml
        TARGET muse_uicomponents_qml
        TARGET notationscene_qml
)

fixup_qml_module_dependencies(project_qml)

target_link_libraries(project_qml PRIVATE
    muse::uicomponents_qml
    notationscene_qml
)

# Necessary for the auto-generated sources
target_include_directories(project_qml PRIVATE
    internal
    internal/Export
    internal/NewScore
    internal/Properties
    internal/ScoresPage
    internal/ConvertFileToScore
    internal/StarScore
)

if (MUE_BUILD_PROJECT_TESTS)
    add_subdirectory(tests)
endif()
