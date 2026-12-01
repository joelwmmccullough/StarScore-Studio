/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "projectmodule.h"

#include "modularity/ioc.h"
#include "internal/projectcreator.h"
#include "internal/projectautosaver.h"
#include "internal/projectactionscontroller.h"
#include "internal/engravingpluginapihelper.h"
#include "internal/projectuiactions.h"
#include "internal/projectconfiguration.h"
#include "internal/opensaveprojectscenario.h"
#include "internal/exportprojectscenario.h"
#include "internal/mscmetareader.h"
#include "internal/templatesrepository.h"
#include "internal/projectmigrator.h"
#include "internal/projectautosaver.h"
#include "internal/convertfiletoscorescenario.h"
#include "internal/convertfiletoscoreservice.h"
#include "internal/deletecloudscorescenario.h"

#include "internal/notationreadersregister.h"
#include "internal/notationwritersregister.h"
#include "internal/projectrwregister.h"
#include "internal/starscore/starscoreservice.h"

#ifdef Q_OS_MAC
#include "internal/platform/macos/macosrecentfilescontroller.h"
#elif defined (Q_OS_WIN)
#include "internal/platform/windows/windowsrecentfilescontroller.h"
#else
#include "internal/recentfilescontroller.h"
#endif

#include "ui/iuiactionsregister.h"
#include "ui/iinteractiveuriregister.h"
#include "extensions/iextensionsexecpointsregister.h"
#include "projectextensionpoints.h"

using namespace mu::project;
using namespace muse;
using namespace muse::modularity;

std::string ProjectModule::moduleName() const
{
    return "project";
}

void ProjectModule::registerExports()
{
    m_configuration = std::make_shared<ProjectConfiguration>(iocContext());
    m_actionsController = std::make_shared<ProjectActionsController>(iocContext());
    m_projectAutoSaver = std::make_shared<ProjectAutoSaver>(iocContext());
    m_engravingPluginAPIHelper = std::make_shared<EngravingPluginAPIHelper>(iocContext());
    m_convertFileToScoreService = std::make_shared<ConvertFileToScoreService>(iocContext());
    m_convertFileToScoreScenario = std::make_shared<ConvertFileToScoreScenario>(iocContext());
    m_starScoreService = std::make_shared<StarScoreService>(iocContext());

#ifdef Q_OS_MAC
    m_recentFilesController = std::make_shared<MacOSRecentFilesController>();
#elif defined(Q_OS_WIN)
    m_recentFilesController = std::make_shared<WindowsRecentFilesController>();
#else
    m_recentFilesController = std::make_shared<RecentFilesController>();
#endif

    ioc()->registerExport<IProjectConfiguration>(moduleName(), m_configuration);
    ioc()->registerExport<IProjectCreator>(moduleName(), new ProjectCreator());
    ioc()->registerExport<IProjectFilesController>(moduleName(), m_actionsController);
    ioc()->registerExport<mi::IProjectProvider>(moduleName(), m_actionsController);
    ioc()->registerExport<IOpenSaveProjectScenario>(moduleName(), new OpenSaveProjectScenario(iocContext()));
    ioc()->registerExport<IExportProjectScenario>(moduleName(), new ExportProjectScenario(iocContext()));
    ioc()->registerExport<IRecentFilesController>(moduleName(), m_recentFilesController);
    ioc()->registerExport<IMscMetaReader>(moduleName(), new MscMetaReader());
    ioc()->registerExport<ITemplatesRepository>(moduleName(), new TemplatesRepository());
    ioc()->registerExport<IProjectMigrator>(moduleName(), new ProjectMigrator(iocContext()));
    ioc()->registerExport<IProjectAutoSaver>(moduleName(), m_projectAutoSaver);
    ioc()->registerExport<mu::engraving::IEngravingPluginAPIHelper>(moduleName(), m_engravingPluginAPIHelper);
    ioc()->registerExport<IConvertFileToScoreService>(moduleName(), m_convertFileToScoreService);
    ioc()->registerExport<IConvertFileToScoreScenario>(moduleName(), m_convertFileToScoreScenario);
    ioc()->registerExport<IDeleteCloudScoreScenario>(moduleName(), new DeleteCloudScoreScenario(iocContext()));

    //! TODO Should be replace INotationReaders/WritersRegister with IProjectRWRegister
    ioc()->registerExport<INotationReadersRegister>(moduleName(), new NotationReadersRegister());
    ioc()->registerExport<INotationWritersRegister>(moduleName(), new NotationWritersRegister());
    ioc()->registerExport<IProjectRWRegister>(moduleName(), new ProjectRWRegister());
    ioc()->registerExport<IStarScoreService>(moduleName(), m_starScoreService);
}

void ProjectModule::resolveImports()
{
    auto ar = ioc()->resolve<muse::ui::IUiActionsRegister>(moduleName());
    if (ar) {
        ar->reg(std::make_shared<ProjectUiActions>(m_actionsController, iocContext()));
    }

    auto ir = ioc()->resolve<muse::ui::IInteractiveUriRegister>(moduleName());
    if (ir) {
        ir->registerQmlUri(Uri("musescore://project/newscore"), "MuseScore.Project", "NewScoreDialog");
        ir->registerQmlUri(Uri("musescore://project/asksavelocationtype"), "MuseScore.Project", "AskSaveLocationTypeDialog");
        ir->registerQmlUri(Uri("musescore://project/savetocloud"), "MuseScore.Project", "SaveToCloudDialog");
        ir->registerQmlUri(Uri("musescore://project/alsoshareaudiocom"), "MuseScore.Project", "AlsoShareAudioComDialog");
        ir->registerQmlUri(Uri("musescore://project/export"), "MuseScore.Project", "ExportDialog");
        ir->registerQmlUri(Uri("musescore://project/migration"), "MuseScore.Project", "MigrationDialog");
        ir->registerQmlUri(Uri("musescore://project/properties"), "MuseScore.Project", "ProjectPropertiesDialog");
        ir->registerQmlUri(Uri("musescore://project/convert/selectfiles"), "MuseScore.Project", "ConvertFileToScoreDialog");
        ir->registerQmlUri(Uri("musescore://project/convert/processing"), "MuseScore.Project", "ConvertFileProcessingDialog");
        ir->registerQmlUri(Uri("musescore://project/upload/progress"), "MuseScore.Project", "UploadProgressDialog");
        ir->registerQmlUri(Uri("musescore://project/upload/success"), "MuseScore.Project", "ProjectUploadedDialog");
        ir->registerQmlUri(Uri("musescore://project/audiogenerationsettings"), "MuseScore.Project", "AudioGenerationSettingsDialog");
        ir->registerQmlUri(Uri("musescore://starscore/new"), "MuseScore.Project", "NewStarScoreDialog");
        ir->registerQmlUri(Uri("musescore://starscore/addarrangement"), "MuseScore.Project", "AddArrangementDialog");
        ir->registerQmlUri(Uri("musescore://starscore/edit"), "MuseScore.Project", "StarScoreEditDialog");
        ir->registerQmlUri(Uri("musescore://starscore/songsettings"), "MuseScore.Project", "StarScoreSongSettingsDialog");
        ir->registerQmlUri(Uri("musescore://starscore/voicememos"), "MuseScore.Project", "StarScoreVoiceMemosDialog");   // (1.42.0)
        ir->registerQmlUri(Uri("musescore://starscore/copylayout"), "MuseScore.Project", "CopyLayoutDialog");
        ir->registerQmlUri(Uri("musescore://starscore/styles"), "MuseScore.Project", "StarScoreStylesDialog");
        ir->registerQmlUri(Uri("musescore://starscore/practicewindow"), "MuseScore.Project", "StarScorePracticeWindow");
        ir->registerQmlUri(Uri("musescore://starscore/chordcharteditor"), "MuseScore.Project", "StarScoreChordChartWindow");
        ir->registerQmlUri(Uri("musescore://starscore/addsolo"), "MuseScore.Project", "AddSoloDialog");
        ir->registerQmlUri(Uri("musescore://starscore/practiceflags"), "MuseScore.Project", "PracticeFlagDialog");
        ir->registerQmlUri(Uri("musescore://starscore/additivetimesig"), "MuseScore.Project", "AdditiveTimeSigDialog");
        ir->registerQmlUri(Uri("musescore://starscore/annotation"), "MuseScore.Project", "PlayerAnnotationDialog");
        ir->registerQmlUri(Uri("musescore://starscore/mutes"), "MuseScore.Project", "PartMutesDialog");
        ir->registerQmlUri(Uri("musescore://starscore/exportband"), "MuseScore.Project", "BandExportDialog");
        ir->registerQmlUri(Uri("musescore://starscore/updateallsheets"), "MuseScore.Project", "UpdateAllSheetsDialog");
        ir->registerQmlUri(Uri("musescore://starscore/compare"), "MuseScore.Project", "ComparePartsDialog");
        ir->registerQmlUri(Uri("musescore://starscore/voiceorder"), "MuseScore.Project", "VoiceOrderDialog");
        ir->registerQmlUri(Uri("musescore://starscore/autosavearchive"), "MuseScore.Project", "AutosaveArchiveDialog");
        ir->registerQmlUri(Uri("musescore://starscore/auditlibrary"), "MuseScore.Project", "AuditLibraryDialog");
        ir->registerQmlUri(Uri("musescore://starscore/organizer"), "MuseScore.Project", "OrganizerDialog");
        ir->registerQmlUri(Uri("musescore://starscore/roster"), "MuseScore.Project", "BandRosterDialog");
        ir->registerQmlUri(Uri("musescore://starscore/recordings"), "MuseScore.Project", "RecordingsDialog");
        ir->registerQmlUri(Uri("musescore://starscore/import"), "MuseScore.Project", "StarScoreImportDialog");
        ir->registerQmlUri(Uri("musescore://starscore/practicerunner"), "MuseScore.Project", "PracticeRunnerDialog");
        ir->registerQmlUri(Uri("musescore://project/deletecloudscore"), "MuseScore.Project", "DeleteCloudScoreDialog");
    }

    auto er = ioc()->resolve<muse::extensions::IExtensionsExecPointsRegister>(moduleName());
    if (er) {
        er->reg(moduleName(), { EXEC_ONPOST_PROJECT_CREATED,
                                TranslatableString::untranslatable("On post project created") });
        er->reg(moduleName(), { EXEC_ONPOST_PROJECT_OPENED,
                                TranslatableString::untranslatable("On post project opened") });
        er->reg(moduleName(), { EXEC_ONPRE_PROJECT_SAVE,
                                TranslatableString::untranslatable("On pre project save") });
        er->reg(moduleName(), { EXEC_ONPOST_PROJECT_SAVED,
                                TranslatableString::untranslatable("On post project saved") });
    }
}

void ProjectModule::onInit(const IApplication::RunMode& mode)
{
    if (IApplication::RunMode::GuiApp != mode) {
        return;
    }

    m_configuration->init();
    m_actionsController->init();
    m_recentFilesController->init();
    m_projectAutoSaver->init();

    m_convertFileToScoreService->init();
    m_convertFileToScoreScenario->init();
    m_starScoreService->init();
}

void ProjectModule::onDelayedInit()
{
    //! NOTE: resuming polling can show dialogs (errors, review prompts), so it must wait
    //! until the main window is up rather than running during onInit()
    m_convertFileToScoreService->resumeConvert();
}
