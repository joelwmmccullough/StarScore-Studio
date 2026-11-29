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
#include "projectactionscontroller.h"

#include <QSettings>
#include "starscore/starscorezip.h"

#include "starscore/starscoreengraving.h"
#include "starscore/starscoredrivesafety.h"
#include "notation/inotationelements.h"

#include <map>

#include <QBuffer>
#include <QDate>
#include <QFile>
#include <algorithm>
#include <QDir>
#include <QStringList>
#include <QEventLoop>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QLocale>
#include <QUrl>
#include <QUrlQuery>
#include <QTimer>

#include "async/async.h"
#include "defer.h"
#include "translation.h"

#include "cloud/clouderrors.h"
#include "cloud/qml/Muse/Cloud/enums.h"
#include "engraving/infrastructure/mscio.h"
#include "engraving/engravingerrors.h"

#include "projecterrors.h"
#include "projectextensionpoints.h"

#include "log.h"

using namespace mu;
using namespace mu::project;
using namespace mu::notation;
using namespace muse;
using namespace muse::actions;

static const muse::Uri NOTATION_PAGE_URI("musescore://notation");
static const muse::Uri NOTATION_REVIEW_PAGE_URI("musescore://notation/review");
static const muse::Uri HOME_PAGE_URI("musescore://home");
static const muse::Uri NEW_SCORE_URI("musescore://project/newscore");
static const muse::Uri PROJECT_PROPERTIES_URI("musescore://project/properties");
static const muse::Uri UPLOAD_PROGRESS_URI("musescore://project/upload/progress");

static const QString MUSESCORE_URL_SCHEME("musescore");
static const QString OPEN_SCORE_URL_HOSTNAME("open-score");

static constexpr int RETRY_SAVE_BTN_ID = int(IInteractive::Button::CustomButton);
static constexpr int SAVE_AS_BTN_ID    = RETRY_SAVE_BTN_ID + 1;

void ProjectActionsController::init()
{
    dispatcher()->reg(this, "file-new", [this]() { newProject(false); });
    dispatcher()->reg(this, "file-new-musescore", [this]() { newProject(true); });
    dispatcher()->reg(this, "starscore-copy-layout", [this]() {
        interactive()->open(UriQuery("musescore://starscore/copylayout?mode=copy"));
    });
    dispatcher()->reg(this, "starscore-layout-from", [this]() {
        interactive()->open(UriQuery("musescore://starscore/copylayout?mode=copy"));
    });
    dispatcher()->reg(this, "starscore-layout-to", [this]() {
        interactive()->open(UriQuery("musescore://starscore/copylayout?mode=copy"));
    });
    dispatcher()->reg(this, "starscore-part-styles", [this]() {
        interactive()->open(Uri("musescore://starscore/styles"));
    });
    dispatcher()->reg(this, "starscore-additive-timesig", [this]() {
        interactive()->open(Uri("musescore://starscore/additivetimesig"));
    });
    dispatcher()->reg(this, "starscore-add-solo", [this]() {
        interactive()->open(Uri("musescore://starscore/addsolo"));
    });
    dispatcher()->reg(this, "starscore-export-band", [this]() { exportToBandFolder(); });
    dispatcher()->reg(this, "starscore-export-arrangements", [this]() { exportArrangementsAsMscz(); });
    dispatcher()->reg(this, "starscore-audit-library", [this]() {
        interactive()->open(Uri("musescore://starscore/auditlibrary"));
    });
    dispatcher()->reg(this, "starscore-organize", [this]() {
        interactive()->open(UriQuery("musescore://starscore/organizer?mode=organize"));
    });
    dispatcher()->reg(this, "starscore-rebuild-all", [this]() {
        interactive()->open(UriQuery("musescore://starscore/organizer?mode=rebuild"));
    });
    dispatcher()->reg(this, "starscore-band-roster", [this]() {
        interactive()->open(Uri("musescore://starscore/roster"));
    });
    dispatcher()->reg(this, "starscore-recordings", [this]() {
        interactive()->open(Uri("musescore://starscore/recordings"));
    });
    dispatcher()->reg(this, "starscore-compare-parts", [this]() {
        interactive()->open(Uri("musescore://starscore/compare"));
    });
    dispatcher()->reg(this, "starscore-convert-double-time", [this]() {
        constexpr int Convert = static_cast<int>(IInteractive::Button::CustomButton) + 1;
        const IInteractive::Result answer = interactive()->questionSync(
            muse::trc("starscore", "Convert from double time?"),
            muse::trc("starscore", "Every note, rest, and marking becomes half as long and the tempo is halved, so the song "
                                   "sounds the same. In 4/4 and other quarter-note time signatures two bars become one "
                                   "(a bar left over keeps its length); in 7/8 and other eighth-note time signatures each bar "
                                   "becomes a bar of sixteenths (7/16). Bar repeat signs are written out, and hand-placed "
                                   "system breaks in the parts are dropped. Save a copy first; Undo puts it back."),
            { IInteractive::ButtonData(int(IInteractive::Button::Cancel), muse::trc("global", "Cancel")),
              IInteractive::ButtonData(Convert, muse::trc("starscore", "Convert"), true) }, Convert);
        if (answer.button() != Convert) {
            return;
        }
        const muse::RetVal<QString> done = starScoreService()->convertFromDoubleTime();
        interactive()->info(muse::trc("starscore", "Convert from double time"),
                            (done.ret ? done.val : QString::fromStdString(done.ret.toString())).toStdString());
    });
    dispatcher()->reg(this, "starscore-standardize", [this]() {
        const QStringList plan = starScoreService()->standardizeSong(false);
        const bool anything = std::any_of(plan.begin(), plan.end(), [](const QString& l) { return !l.startsWith("??"); });
        if (!anything) {
            interactive()->info(muse::trc("starscore", "Standardize this song"),
                                (plan.isEmpty() ? muse::qtrc("starscore", "This song is already standard.")
                                 : muse::qtrc("starscore", "Nothing to change. Left as they are:") + "\n\n" + plan.join("\n"))
                                .toStdString());
            return;
        }
        constexpr int Go = static_cast<int>(IInteractive::Button::CustomButton) + 1;
        const IInteractive::Result answer = interactive()->questionSync(
            muse::trc("starscore", "Standardize this song?"),
            (muse::qtrc("starscore", "These changes will be made (lines starting with ?? are left as they are). The file as it is "
                                     "now is first copied to Version History. Undo is not reliable for this; use the copy.")
             + "\n\n" + plan.join("\n")).toStdString(),
            { IInteractive::ButtonData(int(IInteractive::Button::Cancel), muse::trc("global", "Cancel")),
              IInteractive::ButtonData(Go, muse::trc("starscore", "Standardize"), true) }, Go);
        if (answer.button() != Go) {
            return;
        }
        // the file on disk as it is now, into Version History next to it
        const QString path = starScoreService()->mainProjectPath().toQString();
        if (!path.isEmpty() && QFileInfo::exists(path)) {
            const QFileInfo fi(path);
            // (the date first, so a Version History lists its folders by date; Joel, 9 Oct 2026)
            const QString dir = fi.absolutePath() + "/Version History/" + QDate::currentDate().toString("yyyy-MM-dd")
                                + " Before standardizing";
            QDir().mkpath(dir);
            const QString copy = dir + "/" + fi.fileName();
            if (!QFileInfo::exists(copy)) {
                // (1.38.0) written under a temporary name and checked: a failed copy stops the standardizing (it went
                // ahead with no copy), and a half-written one isn't taken for a good one next time
                const QString part = copy + ".part";
                QFile::remove(part);
                if (!mu::project::starscore::zip::copyWithoutMedia(path, part)   // (1.26.0: its recordings stay in the song)
                    || !mu::project::starscore::zip::Reader(part).ok() || !QFile::rename(part, copy)) {
                    QFile::remove(part);
                    interactive()->error(muse::trc("starscore", "Standardize this song"),
                                         muse::qtrc("starscore", "The song couldn't be copied to Version History first, so "
                                                                 "nothing was changed:\n\n%1").arg(copy).toStdString());
                    return;
                }
            }
        }
        const QStringList done = starScoreService()->standardizeSong(true);
        interactive()->info(muse::trc("starscore", "Standardize this song"),
                            (muse::qtrc("starscore", "Done. Save the song to keep the changes.") + "\n\n" + done.join("\n")).toStdString());
    });
    dispatcher()->reg(this, "starscore-toggle-minmaj", [this]() {
        starScoreService()->setMinMajSymbolInCurrentScore(!starScoreService()->minMajSymbolInCurrentScore());
    });
    dispatcher()->reg(this, "starscore-toggle-panel", [this]() {
        starScoreService()->setPanelVisible(!starScoreService()->isPanelVisible());
    });
    dispatcher()->reg(this, "starscore-autosave-archive", [this]() {
        interactive()->open(Uri("musescore://starscore/autosavearchive"));
    });
    dispatcher()->reg(this, "starscore-progress-colors", [this]() {
        starScoreService()->setProgressColorsShown(!starScoreService()->progressColorsShown());
    });
    for (const auto& [code, mark] : std::vector<std::pair<const char*, char> > {
            { "starscore-progress-finished", 'g' }, { "starscore-progress-review", 'o' },
            { "starscore-progress-unfinished", 'r' }, { "starscore-progress-clear", 0 } }) {
        const char m = mark;
        dispatcher()->reg(this, code, [this, m]() {
            const QString problem = starScoreService()->markProgress(m);
            if (!problem.isEmpty()) {
                interactive()->info(muse::trc("starscore", "Progress colors"), problem.toStdString());
            }
        });
    }
    dispatcher()->reg(this, "starscore-part-mutes", [this]() {
        interactive()->open(Uri("musescore://starscore/mutes"));
    });
    dispatcher()->reg(this, "starscore-part-flugelhorn", [this]() {
        const QString message = starScoreService()->togglePartFlugelhorn();
        if (!message.isEmpty()) {
            interactive()->info(muse::trc("starscore", "Flugelhorn part"), message.toStdString());
        }
    });
    for (const bool below : { false, true }) {
        dispatcher()->reg(this, below ? "starscore-rhythm-below" : "starscore-rhythm-above", [this, below]() {
            // (the score on screen, a part score too: the selection is there, not in the full score)
            INotationPtr notation = globalContext()->currentNotation();
            if (!notation) {
                return;
            }
            mu::engraving::Score* score = notation->elements()->msScore();
            notation->undoStack()->prepareChanges(TranslatableString::untranslatable("Rhythm markings"));
            const int n = starscore::makeRhythmMarkings(score, below);
            notation->undoStack()->commitChanges();
            notation->notationChanged().notify();
            if (n == 0) {
                interactive()->info(muse::trc("starscore", "Rhythm markings"),
                                    muse::trc("starscore", "Select the notes or rests to make rhythm markings first."));
            }
        });
    }
    dispatcher()->reg(this, "starscore-rhythm-normal", [this]() {
        INotationPtr notation = globalContext()->currentNotation();
        if (!notation) {
            return;
        }
        mu::engraving::Score* score = notation->elements()->msScore();
        notation->undoStack()->prepareChanges(TranslatableString::untranslatable("Rhythm markings back to normal notes"));
        const int n = starscore::unmakeRhythmMarkings(score);
        notation->undoStack()->commitChanges();
        notation->notationChanged().notify();
        if (n == 0) {
            interactive()->info(muse::trc("starscore", "Rhythm markings"),
                                muse::trc("starscore", "Select the rhythm markings to make normal notes first."));
        }
    });
    // (1.40.0) from the StarScore panel's old "…" › Formatting, for Format › StarScore
    dispatcher()->reg(this, "starscore-toggle-deco", [this]() {
        starScoreService()->toggleDeco();
    });
    dispatcher()->reg(this, "starscore-voice-memos", [this]() {
        starScoreService()->exportToVoiceMemos();
    });
    dispatcher()->reg(this, "starscore-apply-styles", [this]() {
        starScoreService()->applyStyles();
    });
    dispatcher()->reg(this, "starscore-make-keys", [this]() {
        interactive()->info(muse::trc("starscore", "Keys part"), starScoreService()->makeKeysPart().toStdString());
    });
    dispatcher()->reg(this, "starscore-annotation-add", [this]() {
        interactive()->open(Uri("musescore://starscore/annotation?mode=add"));
    });
    dispatcher()->reg(this, "starscore-annotation-mark", [this]() {
        interactive()->open(Uri("musescore://starscore/annotation?mode=mark"));
    });
    dispatcher()->reg(this, "starscore-annotation-unmark", [this]() {
        const QString problem = starScoreService()->unmarkPlayerAnnotations();
        if (!problem.isEmpty()) {
            interactive()->info(muse::trc("starscore", "Player annotations"), problem.toStdString());
        }
    });
    dispatcher()->reg(this, "starscore-voice-order", [this]() {
        interactive()->open(Uri("musescore://starscore/voiceorder"));
    });
    dispatcher()->reg(this, "starscore-check-ranges", [this]() {
        INotationPtr notation = currentNotation();
        if (!notation) {
            return;
        }
        const QString report = starscore::checkRanges(notation->elements()->msScore());
        interactive()->infoSync(muse::trc("starscore", "Instrument ranges"), report.toStdString());
    });
    dispatcher()->reg(this, "starscore-color-notes", [this]() { colorNotes(true); });
    dispatcher()->reg(this, "starscore-uncolor-notes", [this]() { colorNotes(false); });
    dispatcher()->reg(this, "file-open", this, &ProjectActionsController::openProject);
    // StarScore audit: open a song in this window in place of the open one (asking to save it first)
    dispatcher()->reg(this, "starscore-audit-open", [this](const ActionData& args) {
        const QUrl url = !args.empty() ? args.arg<QUrl>(0) : QUrl();
        if (!url.isLocalFile()) {
            return;
        }
        const muse::io::path_t path = fileSystem()->absoluteFilePath(muse::io::path_t(url.toLocalFile()));
        if (isProjectOpened(path)) {
            return;
        }
        if (multiwindowsProvider()->isProjectAlreadyOpened(path)) {
            multiwindowsProvider()->activateWindowWithProject(path);
            return;
        }
        if (currentNotationProject() && !closeOpenedProject(false)) {
            return;   // save prompt cancelled: stay on this song
        }
        Ret ret = openProject(path);
        if (!ret) {
            LOGE() << ret.toString();
        }
    });

    // StarScore practice: open an exercise (or a song) in this window in place of the open score, then optionally play
    dispatcher()->reg(this, "starscore-practice-open", [this](const ActionData& args) {
        const QUrl url = !args.empty() ? args.arg<QUrl>(0) : QUrl();
        const bool play = args.count() > 1 ? args.arg<bool>(1) : false;
        if (!url.isLocalFile()) {
            return;
        }
        const muse::io::path_t path = fileSystem()->absoluteFilePath(muse::io::path_t(url.toLocalFile()));
        // (a newer open: a play still waiting from an earlier one is for a score that's going)
        const int serial = ++m_practiceOpenSerial;
        // the runner's clock can ask for the next exercise while a close or save is still in its prompt (the event
        // loop running there): it waits for the next time, rather than closing what's being closed
        if (m_isProjectClosing || m_isProjectSaving) {
            LOGW() << "[starscore] practice open ignored: the score is being closed or saved";
            return;
        }
        // the practice runner opens these, and stays open: closing the score closed every dialog, the runner too,
        // while it was still running (Joel, 24 Oct 2026: StarScore crashed when hands free moved on to the next item).
        // A count, not a flag: an open inside another's prompt mustn't end the outer one's keeping.
        ++m_keepDialogsOnClose;
        DEFER {
            --m_keepDialogsOnClose;
        };
        if (multiwindowsProvider()->isProjectAlreadyOpened(path) && !isProjectOpened(path)) {
            multiwindowsProvider()->activateWindowWithProject(path);
            return;
        }
        if (isProjectOpened(path)) {
            // the same exercise again (at a new tempo): read it again
            if (!closeOpenedProject(false)) {
                return;
            }
        } else if (currentNotationProject() && !closeOpenedProject(false)) {
            return;   // save prompt cancelled: stay on this score
        }
        Ret ret = openProject(path);
        if (!ret) {
            LOGE() << ret.toString();
            return;
        }
        if (play) {
            // once the playback has loaded; "play" toggles, so only when this exercise is still the score open, no
            // newer open came since, and it isn't playing already
            QTimer::singleShot(1500, &m_practiceTimerGuard, [this, serial, path]() {
                if (serial != m_practiceOpenSerial || !isProjectOpened(path) || playbackController()->isPlaying()) {
                    return;
                }
                dispatcher()->dispatch("play");
            });
        }
    });

    dispatcher()->reg(this, "file-close", [this]() {
        auto anyInstanceWithoutProject = multiwindowsProvider()->isHasWindowWithoutProject();
        bool ok = closeOpenedProject();
        if (ok && anyInstanceWithoutProject) {
            //! NOTE: we need to call `quit` in the next event loop due to controlling the lifecycle of this method
            async::Async::call(this, [this]() {
                dispatcher()->dispatch("quit", ActionData::make_arg1<bool>(false));
            });
            multiwindowsProvider()->activateWindowWithoutProject();
        }
    });

    dispatcher()->reg(this, "file-save", [this]() { saveProject(SaveMode::Save); });
    dispatcher()->reg(this, "file-save-as", [this]() { saveProject(SaveMode::SaveAs); });
    dispatcher()->reg(this, "file-save-a-copy", [this]() { saveProject(SaveMode::SaveCopy); });
    dispatcher()->reg(this, "file-save-selection", [this]() { saveProject(SaveMode::SaveSelection, SaveLocationType::Local); });
    dispatcher()->reg(this, "file-save-to-cloud", [this]() { saveProject(SaveMode::Save, SaveLocationType::Cloud); });
    dispatcher()->reg(this, "file-save-at", [this](const ActionData& args) { saveProjectAt(args); });

    dispatcher()->reg(this, "file-publish", this, &ProjectActionsController::publish);
    dispatcher()->reg(this, "file-share-audio", this, &ProjectActionsController::shareAudio);

    dispatcher()->reg(this, "file-export", this, &ProjectActionsController::exportScore);
    dispatcher()->reg(this, "file-convert-to-score", this, &ProjectActionsController::convertFileToScore);

    dispatcher()->reg(this, "print", this, &ProjectActionsController::printScore);

    dispatcher()->reg(this, "clear-recent", this, &ProjectActionsController::clearRecentScores);

    dispatcher()->reg(this, "continue-last-session", this, &ProjectActionsController::continueLastSession);

    dispatcher()->reg(this, "project-properties", this, &ProjectActionsController::openProjectProperties);
}

INotationProjectPtr ProjectActionsController::currentNotationProject() const
{
    return globalContext()->currentProject();
}

IMasterNotationPtr ProjectActionsController::currentMasterNotation() const
{
    return currentNotationProject() ? currentNotationProject()->masterNotation() : nullptr;
}

INotationPtr ProjectActionsController::currentNotation() const
{
    return currentMasterNotation() ? currentMasterNotation()->notation() : nullptr;
}

INotationInteractionPtr ProjectActionsController::currentInteraction() const
{
    return currentNotation() ? currentNotation()->interaction() : nullptr;
}

INotationSelectionPtr ProjectActionsController::currentNotationSelection() const
{
    return currentNotation() ? currentInteraction()->selection() : nullptr;
}

bool ProjectActionsController::canReceiveAction(const ActionCode& code) const
{
    if (!currentNotationProject()) {
        static const std::unordered_set<ActionCode> DONT_REQUIRE_OPEN_PROJECT {
            "file-new",
            "file-new-musescore",
            "starscore-part-styles",
            "starscore-toggle-panel",
            "starscore-autosave-archive",
            "starscore-audit-library",
            "starscore-audit-open",
            "starscore-practice-open",
            "starscore-organize",
            "starscore-rebuild-all",
            "starscore-band-roster",
            "file-open",
            "file-convert-to-score",
            "continue-last-session",
            "clear-recent",
        };

        return muse::contains(DONT_REQUIRE_OPEN_PROJECT, code);
    }

    if (m_isProjectUploading) {
        if (code == "file-save-to-cloud" || code == "file-publish") {
            return false;
        }
    }

    if (interactive()->currentUri().val == NOTATION_REVIEW_PAGE_URI) {
        static const std::unordered_set<ActionCode> ALLOWED_ON_REVIEW_PAGE {
            "file-close",
        };

        return muse::contains(ALLOWED_ON_REVIEW_PAGE, code);
    }

    return true;
}

bool ProjectActionsController::isUrlSupported(const QUrl& url) const
{
    if (url.isLocalFile()) {
        return isFileSupported(muse::io::path_t(url));
    }

    if (url.scheme() == MUSESCORE_URL_SCHEME) {
        if (url.host() == OPEN_SCORE_URL_HOSTNAME) {
            return true;
        }
    }

    return false;
}

bool ProjectActionsController::isFileSupported(const muse::io::path_t& path) const
{
    std::string suffix = io::suffix(path);
    if (engraving::isMuseScoreFile(suffix)) {
        return true;
    }

    if (readers()->reader(suffix)) {
        return true;
    }

    return false;
}

void ProjectActionsController::openProject(const ActionData& args)
{
    QUrl url = !args.empty() ? args.arg<QUrl>(0) : QUrl();
    QString displayNameOverride = args.count() >= 2 ? args.arg<QString>(1) : QString();

    Ret ret = openProject(ProjectFile(url, displayNameOverride));
    if (!ret) {
        LOGE() << ret.toString();
    }
}

Ret ProjectActionsController::openProject(const ProjectFile& file)
{
    LOGI() << "Try open project: url = " << file.url.toString() << ", displayNameOverride = " << file.displayNameOverride;

    if (file.isNull()) {
        auto promise = selectScoreOpeningFile();
        promise.onResolve(this, [this](const io::path_t& askedPath) {
            if (askedPath.empty()) {
                return;
            }

            configuration()->setLastOpenedProjectsPath(io::dirpath(askedPath));

            openProject(askedPath);
        });

        return muse::make_ok();
    }

    if (file.url.isLocalFile()) {
        return openProject(file.path(), file.displayNameOverride);
    }

    if (file.url.scheme() == MUSESCORE_URL_SCHEME) {
        return openMuseScoreUrl(file.url);
    }

    return make_ret(Err::UnsupportedUrl);
}

Ret ProjectActionsController::openProject(const muse::io::path_t& givenPath, const QString& displayNameOverride)
{
    //! NOTE This method is synchronous,
    //! but inside `multiwindowsProvider` there can be an event loop
    //! to wait for the responses from other instances, accordingly,
    //! the events (like user click) can be executed and this method can be called several times,
    //! before the end of the current call.
    //! So we ignore all subsequent calls until the current one completes.
    if (m_isProjectProcessing || m_isProjectDownloading) {
        return make_ret(Ret::Code::InternalError);
    }
    m_isProjectProcessing = true;

    DEFER {
        m_isProjectProcessing = false;
    };

    //! Step 1. Take absolute path
    muse::io::path_t actualPath = fileSystem()->absoluteFilePath(givenPath);
    if (actualPath.empty()) {
        // We assume that a valid path has been specified to this method
        return make_ret(Ret::Code::UnknownError);
    }

    //! Step 2. If the project is already open in the current window, then just switch to showing the notation
    if (isProjectOpened(actualPath)) {
        return doFinishOpenProject();
    }

    //! Step 3. Check, if the project already opened in another window, then activate the window with the project
    if (multiwindowsProvider()->isProjectAlreadyOpened(actualPath)) {
        multiwindowsProvider()->activateWindowWithProject(actualPath);
        return make_ret(Ret::Code::Ok);
    }

    //! Step 4. Check, if a any project is already open in the current window,
    //! then create a new instance
    if (globalContext()->currentProject()) {
        QStringList args;
        args << actualPath.toQString();

        if (!displayNameOverride.isEmpty()) {
            args << "--score-display-name-override" << displayNameOverride;
        }

        multiwindowsProvider()->openNewWindow(args);
        return make_ret(Ret::Code::Ok);
    }

    //! Step 5. If it's a cloud project, download the latest version
    if (configuration()->isCloudProject(actualPath) && !configuration()->isLegacyCloudProject(actualPath)) {
        bool isCloudAvailable = museScoreComService()->authorization()->checkCloudIsAvailable();
        if (isCloudAvailable) {
            downloadAndOpenCloudProject(configuration()->cloudScoreIdFromPath(actualPath));
            return make_ret(Ret::Code::Ok);
        }

        if (fileSystem()->exists(actualPath)) {
            return doOpenCloudProjectOffline(actualPath, displayNameOverride);
        }

        Ret ret = make_ret(cloud::Err::NetworkError);
        openSaveProjectScenario()->showCloudOpenError(ret);
        return ret;
    }

    //! Step 6. Open project in the current window
    return doOpenProject(actualPath);
}

RetVal<INotationProjectPtr> ProjectActionsController::loadProject(const muse::io::path_t& filePath)
{
    TRACEFUNC;

    const auto project = projectCreator()->newProject(iocContext());
    IF_ASSERT_FAILED(project) {
        return make_ret(Ret::Code::InternalError);
    }

    const bool hasUnsavedChanges = projectAutoSaver()->projectHasUnsavedChanges(filePath);

    const muse::io::path_t loadPath = hasUnsavedChanges ? projectAutoSaver()->projectAutoSavePath(filePath) : filePath;
    const std::string format = io::suffix(filePath);

    if (Ret result = loadWithFallback(project, loadPath, format); !result) {
        return result;
    }

    if (hasUnsavedChanges) {
        //! NOTE: redirect the project to the original file path
        project->setPath(filePath);

        project->markAsUnsaved();
    }

    if (projectAutoSaver()->isAutosaveOfNewlyCreatedProject(filePath)) {
        project->markAsNewlyCreated();
    }

    return RetVal<INotationProjectPtr>::make_ok(project);
}

Ret ProjectActionsController::loadWithFallback(const std::shared_ptr<INotationProject>& project,
                                               const muse::io::path_t& loadPath,
                                               const std::string& format)
{
    Ret result = project->load(loadPath, OpenParams(), format);

    if (result || result.code() == static_cast<int>(Ret::Code::Cancel)) {
        return result;
    }

    bool forceLoad = shouldRetryLoadAfterError(result, loadPath);
    if (forceLoad) {
        OpenParams params;
        params.forceMode = forceLoad;
        result = project->load(loadPath, params, format);
    }

    return result;
}

Ret ProjectActionsController::doOpenProject(const muse::io::path_t& filePath)
{
    TRACEFUNC;

    // StarScore (1.37.0): a newer copy of this song that Google Drive took out of its folder (its canceled_uploads)
    // is offered back before the song is opened
    const std::string openSuffix = io::suffix(filePath);
    if ((openSuffix == "starscore" || openSuffix == "mscz") && qEnvironmentVariable("STARSCORE_AUTOTEST").isEmpty()) {
        offerDriveCopyBack(filePath.toQString());
    }

    RetVal<INotationProjectPtr> rv = loadProject(filePath);
    if (!rv.ret) {
        return rv.ret;
    }

    INotationProjectPtr project = rv.val;

    bool isNewlyCreated = projectAutoSaver()->isAutosaveOfNewlyCreatedProject(filePath);
    // StarScore practice: an exercise is opened as it is (not imported, not saved as a .starscore, not in recent files)
    const bool isPracticeExercise = filePath.toQString().contains("/StarScore Practice/");
    if (!isNewlyCreated && !isPracticeExercise) {
        recentFilesController()->prependRecentFile(makeRecentFile(project));
    }

    globalContext()->setCurrentProject(project);

    Ret ret = doFinishOpenProject();

    // StarScore Studio: a MuseScore file is imported (sections and arrangements chosen) rather than opened as it is,
    // and saving it makes a new .starscore
    if (ret && !isNewlyCreated && !isPracticeExercise && io::suffix(filePath) != "starscore") {
        if (!qEnvironmentVariable("STARSCORE_AUTOTEST").isEmpty()) {
            // (the automatic test run imports with its "import" step)
        } else if (starScoreService()->needsImport()) {
            QTimer::singleShot(0, [this]() {
                interactive()->open(Uri("musescore://starscore/import"));
            });
        } else {
            starScoreService()->saveAsNewStarScore();
        }
    }

    return ret;
}

void ProjectActionsController::offerDriveCopyBack(const QString& songPath)
{
    const std::optional<mu::project::starscore::DriveRemovedCopy> copy = mu::project::starscore::driveRemovedCopyFor(songPath);
    if (!copy) {
        return;
    }
    const QFileInfo song(songPath);
    const QLocale locale;
    const QString saved = locale.toString(copy->time, QLocale::ShortFormat);
    QString text = song.exists()
                   ? muse::qtrc("project", "Google Drive has a newer copy of “%1” (saved %2) in its canceled_uploads folder. "
                                           "The file in the song's folder is from %3.")
                   .arg(song.fileName(), saved, locale.toString(song.lastModified(), QLocale::ShortFormat))
                   : muse::qtrc("project", "“%1” isn't in its folder, but Google Drive has a copy of it (saved %2) in its "
                                           "canceled_uploads folder.").arg(song.fileName(), saved);
    text += "\n\n" + muse::qtrc("project", "Google Drive moves a file there when it cancels the file's upload. “Put it back” "
                                            "writes that copy to the song's folder and opens it")
            + (song.exists() ? muse::qtrc("project", " (the file there now is first kept in Autosave Archive › Replaced).")
               : QString("."));

    enum { PutBack = int(IInteractive::Button::CustomButton) + 1, Show, Leave };
    const IInteractive::Result answer = interactive()->questionSync(
        muse::trc("project", "Google Drive took this song out of its folder"), text.toStdString(),
        { IInteractive::ButtonData(Leave, muse::trc("project", "Don't put it back")),
          IInteractive::ButtonData(Show, muse::trc("project", "Show it in Finder")),
          IInteractive::ButtonData(PutBack, muse::trc("project", "Put it back"), true) }, PutBack);

    if (answer.button() == PutBack) {
        QString error;
        if (!mu::project::starscore::putBackDriveCopy(*copy, songPath, &error)) {
            interactive()->error(muse::trc("project", "The song couldn't be put back"), error.toStdString());
        }
    } else if (answer.button() == Show) {
        interactive()->revealInFileBrowser(io::path_t(copy->path));
    } else if (answer.button() == Leave) {
        mu::project::starscore::markDriveCopyAnswered(*copy);
    }
}

Ret ProjectActionsController::doOpenCloudProject(const muse::io::path_t& filePath, const CloudProjectInfo& info, bool isOwner)
{
    RetVal<INotationProjectPtr> rv = loadProject(filePath);
    if (!rv.ret) {
        return rv.ret;
    }

    INotationProjectPtr project = rv.val;

    if (isOwner) {
        project->setCloudInfo(info);
    } else {
        project->markAsNewlyCreated();
        project->setCloudInfo(CloudProjectInfo());
    }

    bool isNewlyCreated = projectAutoSaver()->isAutosaveOfNewlyCreatedProject(filePath)
                          || !isOwner;
    if (!isNewlyCreated) {
        recentFilesController()->prependRecentFile(makeRecentFile(project));
    }

    globalContext()->setCurrentProject(project);

    return doFinishOpenProject();
}

muse::Ret ProjectActionsController::doOpenCloudProjectOffline(const muse::io::path_t& filePath, const QString& displayNameOverride)
{
    RetVal<INotationProjectPtr> rv = loadProject(filePath);
    if (!rv.ret) {
        return rv.ret;
    }

    INotationProjectPtr project = rv.val;
    CloudProjectInfo info = project->cloudInfo();
    info.name = displayNameOverride;
    project->setCloudInfo(info);

    recentFilesController()->prependRecentFile(makeRecentFile(project));
    globalContext()->setCurrentProject(project);

    return doFinishOpenProject();
}

Ret ProjectActionsController::doFinishOpenProject()
{
    extensionsProvider()->performPointAsync(EXEC_ONPOST_PROJECT_OPENED);

    //! Show MuseSounds / MuseSampler update if need
    auto showUpdateNotification = [=]() {
        QTimer::singleShot(1000, [this]() {
            if (museSoundsCheckUpdateScenario()->hasUpdate()) {
                museSoundsCheckUpdateScenario()->showUpdate();
            } else if (!museSamplerCheckStatusScenario()->alreadyChecked()) {
                museSamplerCheckStatusScenario()->checkAndShowStatusIfNeed();
            }
        });
    };

    Uri notationPageUri = resolveNotationPageUri();
    bool songPage = false;

    // StarScore (1.28.0, Joel 5 Nov 2026): a song opens on its Song page (what it has, and a way into each), unless
    // "Show this page when a song opens" is off there. The autotest stays on the score (unless it asks for the page).
    {
        INotationProjectPtr opened = globalContext()->currentProject();
        const bool starscoreFile = opened && opened->path().toQString().endsWith(".starscore", Qt::CaseInsensitive);
        const bool autotest = qEnvironmentVariableIsSet("STARSCORE_AUTOTEST") && !qEnvironmentVariableIsSet("STARSCORE_AUTOTEST_SONGPAGE");
        if (starscoreFile && !autotest && QSettings().value("StarScore/songPage/openHere", true).toBool()) {
            notationPageUri = Uri("musescore://song");
            songPage = true;
            // (opened a moment later: at startup the score's page is still being opened, and the Song page has to go
            // on top of it once it has; opening it now as well made it load twice)
            QTimer::singleShot(250, [ia = interactive()]() {
                if (ia && !ia->isOpened(Uri("musescore://song")).val) {
                    ia->open(Uri("musescore://song"));
                }
            });
        }
    }

    if (interactive()->isOpened(notationPageUri).val) {
        showUpdateNotification();
    } else {
        async::Channel<Uri> opened = interactive()->opened();
        opened.onReceive(this, [=](const Uri&) {
            async::Async::call(this, [=]() {
                async::Channel<Uri> mut = opened;
                mut.disconnect(this);

                showUpdateNotification();
            });
        });
    }

    if (songPage) {
        return make_ret(Ret::Code::Ok);   // (the timer above opens it)
    }
    return openPageIfNeed(notationPageUri);
}

Uri ProjectActionsController::resolveNotationPageUri() const
{
    INotationProjectPtr project = globalContext()->currentProject();
    if (!project || !project->cloudInfo().isValid()) {
        return NOTATION_PAGE_URI;
    }

    int scoreId = static_cast<int>(muse::cloud::idFromCloudUrl(project->cloudInfo().sourceUrl).toUint64());
    if (convertFileToScoreScenario()->isAwaitingReview(scoreId)) {
        return NOTATION_REVIEW_PAGE_URI;
    }

    return NOTATION_PAGE_URI;
}

void ProjectActionsController::downloadAndOpenCloudProject(int scoreId, const QString& hash, const QString& secret, bool isOwner)
{
    if (m_isProjectDownloading) {
        return;
    }
    m_isProjectDownloading = true;

    bool isDownloadingFinished = true;
    DEFER {
        if (isDownloadingFinished) {
            m_isProjectDownloading = false;
        }
    };

    if (!scoreId) {
        // Might happen when user tries to open score that saved as a cloud score but upload did not fully succeed
        LOGE() << "invalid cloud score id";
        openSaveProjectScenario()->showCloudOpenError(make_ret(Err::InvalidCloudScoreId));
        return;
    }

    std::string dialogText = muse::trc("project/save", "Log in or create a free account on MuseScore.com to open this score.");
    Ret ret = museScoreComService()->authorization()->ensureAuthorization(false, dialogText).ret;
    if (!ret) {
        return;
    }

    CloudProjectInfo info;
    muse::io::path_t localPath = configuration()->cloudProjectPath(scoreId);

    if (isOwner) {
        RetVal<muse::cloud::ScoreInfo> scoreInfo = museScoreComService()->downloadScoreInfo(scoreId);
        if (!scoreInfo.ret) {
            LOGE() << "Error while downloading score info: " << scoreInfo.ret.toString();
            openSaveProjectScenario()->showCloudOpenError(scoreInfo.ret);
            return;
        }

        info.name = scoreInfo.val.title;
        info.visibility = scoreInfo.val.visibility;
        info.sourceUrl = scoreInfo.val.url;
        info.revisionId = scoreInfo.val.revisionId;

        RetVal<CloudProjectInfo> localInfo = mscMetaReader()->readCloudProjectInfo(localPath);

        if (localInfo.ret) {
            if (localInfo.val.revisionId == scoreInfo.val.revisionId) {
                doOpenCloudProject(localPath, info, isOwner);
                return;
            }
        } else {
            LOGE() << localInfo.ret;
        }
    }

    // TODO(cloud): conflict checking (don't recklessly overwrite the existing file)
    auto projectData = std::make_shared<QFile>(localPath.toQString());
    if (!projectData->open(QIODevice::WriteOnly)) {
        openSaveProjectScenario()->showCloudOpenError(make_ret(Err::FileOpenError));
        return;
    }

    m_projectBeingDownloaded.scoreId = scoreId;
    m_projectBeingDownloaded.progress = museScoreComService()->downloadScore(scoreId, projectData, hash, secret);

    m_projectBeingDownloaded.progress->finished().onReceive(this, [this, localPath, info, isOwner](const ProgressResult& res) {
        m_projectBeingDownloaded = {};
        m_projectBeingDownloadedChanged.notify();

        m_isProjectDownloading = false;

        if (!res.ret) {
            LOGE() << res.ret.toString();
            openSaveProjectScenario()->showCloudOpenError(res.ret);
            return;
        }

        doOpenCloudProject(localPath, info, isOwner);
    });

    m_projectBeingDownloadedChanged.notify();
    isDownloadingFinished = false;
}

Ret ProjectActionsController::openMuseScoreUrl(const QUrl& url)
{
    if (url.host() == OPEN_SCORE_URL_HOSTNAME) {
        return openScoreFromMuseScoreCom(url);
    }

    return make_ret(Err::UnsupportedUrl);
}

Ret ProjectActionsController::openScoreFromMuseScoreCom(const QUrl& url)
{
    //! NOTE See explanation in `openProject(const muse::io::path_t& _path, const QString& displayNameOverride)`
    if (m_isProjectProcessing || m_isProjectDownloading) {
        // TODO: instead of ignoring the open request, queue it?
        return make_ret(Ret::Code::InternalError);
    }
    m_isProjectProcessing = true;

    DEFER {
        m_isProjectProcessing = false;
    };

    // Retrieve score id from URL
    bool ok = false;
    int scoreId = url.fileName().toInt(&ok);
    if (!ok || scoreId <= 0) {
        return make_ret(Err::MalformedOpenScoreUrl);
    }

    // Ensure logged in
    std::string dialogText = muse::trc("project/save", "Log in or create a free account on MuseScore.com to open this score.");
    Ret ret = museScoreComService()->authorization()->ensureAuthorization(false, dialogText).ret;
    if (!ret) {
        return ret;
    }

    // Check if user is owner
    RetVal<muse::cloud::ScoreInfo> scoreInfo = museScoreComService()->downloadScoreInfo(scoreId);
    if (!scoreInfo.ret) {
        LOGE() << "Error while downloading score info: " << scoreInfo.ret.toString();
        openSaveProjectScenario()->showCloudOpenError(scoreInfo.ret);

        return scoreInfo.ret;
    }

    bool isOwner = QString::number(scoreInfo.val.owner.id) == museScoreComService()->authorization()->accountInfo().id;

    // If yes, score will be opened as regular cloud score; check if not yet opened
    if (isOwner) {
        muse::io::path_t projectPath = configuration()->cloudProjectPath(scoreId);

        // either in this instance
        if (isProjectOpened(projectPath)) {
            return doFinishOpenProject();
        }

        // or in another one
        if (multiwindowsProvider()->isProjectAlreadyOpened(projectPath)) {
            multiwindowsProvider()->activateWindowWithProject(projectPath);
            return muse::make_ok();
        }
    }

    // Check if this instance already has an open project
    if (globalContext()->currentProject()) {
        QStringList args;
        args << url.toString();

        if (!scoreInfo.val.title.isEmpty()) {
            args << "--score-display-name-override" << scoreInfo.val.title;
        }

        multiwindowsProvider()->openNewWindow(args);
        return muse::make_ok();
    }

    QUrlQuery query(url);
    QString hash = query.queryItemValue("h");
    QString secret = query.queryItemValue("secret");

    downloadAndOpenCloudProject(scoreId, hash, secret, isOwner);

    return muse::make_ok();
}

const ProjectBeingDownloaded& ProjectActionsController::projectBeingDownloaded() const
{
    return m_projectBeingDownloaded;
}

muse::async::Notification ProjectActionsController::projectBeingDownloadedChanged() const
{
    return m_projectBeingDownloadedChanged;
}

Ret ProjectActionsController::openPageIfNeed(Uri pageUri)
{
    if (!interactive()->isOpened(pageUri).val) {
        interactive()->open(pageUri);
    }
    return make_ret(Ret::Code::Ok);
}

bool ProjectActionsController::isProjectOpened(const muse::io::path_t& scorePath) const
{
    auto project = globalContext()->currentProject();
    if (!project) {
        return false;
    }

    LOGD() << "project->path: " << project->path() << ", check path: " << scorePath;
    if (project->path() == scorePath) {
        return true;
    }

    // StarScore Studio: a solo view belongs to its .starscore
    if (starScoreService()->isSoloProject(project.get()) && starScoreService()->mainProjectPath() == scorePath) {
        return true;
    }

    return false;
}

bool ProjectActionsController::isAnyProjectOpened() const
{
    auto project = globalContext()->currentProject();
    if (project) {
        return true;
    }
    return false;
}

void ProjectActionsController::exportToBandFolder()
{
    // "Export and Organize" (1.25.0, Joel 4 Nov 2026): a solo transcription's twelve keys' sheets go into its own
    // folder in 8 Solo Transcriptions; a Starsign song's sheets to Sheets and Demos, then the folders are organized
    if (starScoreService()->isSoloTranscription()) {
        INotationProjectPtr project = globalContext()->currentProject();
        if (project && (project->needSave().val || !QFileInfo::exists(project->path().toQString()))) {
            if (!saveProject()) {
                return;
            }
        }
        const muse::RetVal<QString> ret = starScoreService()->exportSoloSheets();
        if (ret.ret) {
            interactive()->info(muse::trc("starscore", "Export and Organize"), ret.val.toStdString());
        } else {
            interactive()->error(muse::trc("starscore", "Export and Organize"),
                                 ret.ret.text().empty() ? ret.ret.toString() : ret.ret.text());
        }
        return;
    }
    if (starScoreService()->bandFolder().isEmpty()) {
        const muse::io::path_t dir = interactive()->selectDirectory(
            muse::trc("starscore", "Choose the band's “Sheets and Demos” folder"), muse::io::path_t(QDir::homePath()));
        if (dir.empty()) {
            return;
        }
        starScoreService()->setBandFolder(dir.toQString());
    }

    interactive()->open(muse::UriQuery("musescore://starscore/exportband"));
}

void ProjectActionsController::exportArrangementsAsMscz()
{
    if (starScoreService()->arrangements().empty()) {
        interactive()->infoSync(muse::trc("starscore", "No arrangements"),
                            muse::trc("starscore", "This score has no arrangements to export."));
        return;
    }

    QString startDir = QDir::homePath();
    if (INotationProjectPtr project = globalContext()->currentProject()) {
        const QString path = project->path().toQString();
        if (!path.isEmpty() && QFileInfo(path).isAbsolute()) {
            startDir = QFileInfo(path).absolutePath();
        }
    }
    const muse::io::path_t dir = interactive()->selectDirectory(
        muse::trc("starscore", "Choose a folder for the MuseScore files"), muse::io::path_t(startDir));
    if (dir.empty()) {
        return;
    }

    const muse::RetVal<QString> result = starScoreService()->exportArrangementsAsMscz(dir.toQString());
    if (!result.ret) {
        interactive()->errorSync(muse::trc("starscore", "Couldn't export the arrangements"), result.ret.toString());
        return;
    }
    interactive()->infoSync(muse::trc("starscore", "Arrangements exported"), result.val.toStdString());
}

void ProjectActionsController::colorNotes(bool colorize)
{
    INotationPtr notation = currentNotation();
    if (!notation) {
        return;
    }

    mu::engraving::Score* score = notation->elements()->msScore();
    notation->undoStack()->prepareChanges(TranslatableString::untranslatable(colorize ? "Color notes by pitch" : "Remove note colors"));
    starscore::colorNotes(score, colorize);
    notation->undoStack()->commitChanges();
    notation->notationChanged().notify();
}

void ProjectActionsController::newProject(bool museScoreWizard)
{
    //! NOTE This method is synchronous,
    //! but inside `multiwindowsProvider` there can be an event loop
    //! to wait for the responses from other instances, accordingly,
    //! the events (like user click) can be executed and this method can be called several times,
    //! before the end of the current call.
    //! So we ignore all subsequent calls until the current one completes.
    if (m_isProjectProcessing || m_isProjectDownloading) {
        return;
    }
    m_isProjectProcessing = true;

    DEFER {
        m_isProjectProcessing = false;
    };

    if (globalContext()->currentProject()) {
        if (multiwindowsProvider()->isHasWindowWithoutProject()) {
            multiwindowsProvider()->activateWindowWithoutProject({ museScoreWizard ? "file-new-musescore" : "file-new" });
            return;
        }
        QStringList args;
        args << "--session-type" << "start-with-new";
        multiwindowsProvider()->openNewWindow(args);
        return;
    }

    // StarScore Studio: File → New opens the New Score dialog, which first asks "Starsign Score" or "Non-Starsign
    // Score". Non-Starsign closes it with the value "musescore-wizard", and MuseScore's own wizard opens instead
    // (the same wizard "file-new-musescore" opens directly).
    static const muse::Uri NEW_STARSCORE_URI("musescore://starscore/new");
    auto finishNew = [this](const Val&) {
        extensionsProvider()->performPointAsync(EXEC_ONPOST_PROJECT_CREATED);

        Ret ret = doFinishOpenProject();

        if (!ret) {
            LOGE() << ret.toString();
        }
    };
    if (museScoreWizard) {
        interactive()->open(NEW_SCORE_URI).onResolve(this, finishNew);
        return;
    }
    interactive()->open(NEW_STARSCORE_URI).onResolve(this, [this, finishNew](const Val& val) {
        if (val.toString() == "musescore-wizard") {
            interactive()->open(NEW_SCORE_URI).onResolve(this, finishNew);
            return;
        }
        finishNew(val);
    });
}

bool ProjectActionsController::closeOpenedProject(bool goToHome)
{
    if (m_isProjectClosing) {
        return false;
    }

    if (m_isProjectSaving || m_isProjectUploading) {
        return false;
    }

    m_isProjectClosing = true;
    DEFER {
        m_isProjectClosing = false;
    };

    INotationProjectPtr project = currentNotationProject();
    if (!project) {
        return true;
    }

    if (playbackController()->isPlaying()) {
        playbackController()->reset();
    }

    // StarScore Studio: closing from a solo view closes the whole .starscore
    if (starScoreService()->isSoloProject(project.get())) {
        starScoreService()->showMainScore();
        project = currentNotationProject();
        if (!project) {
            // showMainScore() could not bring the main score back, so there is nothing left to close:
            // same answer as when no project was open to begin with (this used to dereference null)
            return true;
        }
    }

    bool result = true;

    // StarScore: a practice exercise or play-along (a temporary file the practice runner opened) closes without asking
    // (hands free opens one after another)
    const bool practiceTemp = project->path().toQString().contains("/StarScore Practice/");
    if (!practiceTemp && (project->needSave().val || starScoreService()->hasUnsavedSolos())) {
        IInteractive::Button btn = askAboutSavingScore(project);

        if (btn == IInteractive::Button::Cancel) {
            result = false;
        } else if (btn == IInteractive::Button::Save) {
            result = saveProject();
        } else if (btn == IInteractive::Button::DontSave) {
            result = true;
        }
    }

    if (result) {
        if (m_keepDialogsOnClose == 0) {
            interactive()->closeAllDialogsSync();
        }
        globalContext()->setCurrentProject(nullptr);

        if (goToHome) {
            Ret ret = openPageIfNeed(HOME_PAGE_URI);
            if (!ret) {
                LOGE() << ret.toString();
            }
        }
    }

    return result;
}

IInteractive::Button ProjectActionsController::askAboutSavingScore(INotationProjectPtr project)
{
    std::string title = muse::qtrc("project", "Do you want to save changes to the score “%1” before closing?")
                        .arg(project->displayName()).toStdString();

    std::string body = muse::trc("project", "Your changes will be lost if you don’t save them.");

    IInteractive::Result result = interactive()->warningSync(title, body, {
        IInteractive::Button::DontSave,
        IInteractive::Button::Cancel,
        IInteractive::Button::Save
    }, IInteractive::Button::Save);

    return result.standardButton();
}

Ret ProjectActionsController::canSaveProject() const
{
    auto project = currentNotationProject();
    if (!project) {
        LOGW() << "no current project";
        return make_ret(Err::NoProjectError);
    }

    return project->canSave();
}

bool ProjectActionsController::saveProject(const muse::io::path_t& path)
{
    if (!path.empty()) {
        if (m_isProjectSaving) {
            return false;
        }

        m_isProjectSaving = true;
        DEFER {
            m_isProjectSaving = false;
        };

        return saveProjectAt(SaveLocation(SaveLocationType::Local, path));
    }

    return saveProject(SaveMode::Save);
}

bool ProjectActionsController::saveProject(SaveMode saveMode, SaveLocationType saveLocationType, bool force)
{
    if (m_isProjectSaving) {
        return false;
    }

    m_isProjectSaving = true;
    DEFER {
        m_isProjectSaving = false;
    };

    INotationProjectPtr project = currentNotationProject();

    // StarScore Studio: a solo transcription is saved inside its .starscore
    if (project && starScoreService()->isSoloProject(project.get())) {
        if (saveMode == SaveMode::Save && saveLocationType != SaveLocationType::Cloud) {
            Ret ret = starScoreService()->saveAll();
            if (!ret) {
                warnScoreCouldnotBeSaved(ret);
                return false;
            }
            recentFilesController()->prependRecentFile(RecentFile(starScoreService()->mainProjectPath()));
            return true;
        }
        if (saveMode != SaveMode::SaveSelection) {
            starScoreService()->showMainScore();
            project = currentNotationProject();
        }
    }

    const bool isExistingSave = saveMode == SaveMode::Save && !project->isNewlyCreated();
    const bool wantNewCloudSave = saveLocationType == SaveLocationType::Cloud && !project->isCloudProject();
    if (isExistingSave && !wantNewCloudSave) {
        // Under these conditions, we can save without asking...
        SaveLocation location;
        if (project->isCloudProject()) {
            location = SaveLocation(SaveLocationType::Cloud, project->cloudInfo());
        } else {
            location = SaveLocation(SaveLocationType::Local);
        }
        return saveProjectAt(location, saveMode, force);
    }

    RetVal<SaveLocation> response = openSaveProjectScenario()->askSaveLocation(project, saveMode, saveLocationType);
    if (!response.ret) {
        LOGE() << response.ret.toString();
        return false;
    }

    return saveProjectAt(response.val, saveMode, force);
}

void ProjectActionsController::publish()
{
    if (m_isProjectPublishing) {
        return;
    }

    m_isProjectPublishing = true;
    DEFER {
        m_isProjectPublishing = false;
    };

    Ret ret = canSaveProject();
    if (!ret) {
        askIfUserAgreesToSaveProjectWithErrors(ret, SaveLocationType::Cloud);
        return;
    }

    auto project = currentNotationProject();

    RetVal<CloudProjectInfo> info = openSaveProjectScenario()->askPublishLocation(project);
    if (!info.ret) {
        return;
    }

    AudioFile audio = exportMp3(project->masterNotation()->notation());
    if (audio.isValid()) {
        uploadProject(info.val, audio, /*openEditUrl=*/ true, /*publishMode=*/ true);
    }
}

void ProjectActionsController::shareAudio(const AudioFile& existingAudio)
{
    if (m_isAudioSharing) {
        return;
    }

    m_isAudioSharing = true;

    bool isSharingFinished = true;
    DEFER {
        if (isSharingFinished) {
            m_isAudioSharing = false;
        }
    };

    auto project = currentNotationProject();
    RetVal<CloudAudioInfo> retVal = openSaveProjectScenario()->askShareAudioLocation(project);
    if (!retVal.ret) {
        return;
    }

    AudioFile audio;
    if (existingAudio.isValid()) {
        audio = existingAudio;
    } else {
        audio = exportMp3(project->masterNotation()->notation());
        if (!audio.isValid()) {
            return;
        }
    }

    uploadAudioToAudioCom(audio, project, retVal.val);

    isSharingFinished = false;
}

void ProjectActionsController::uploadAudioToAudioCom(const AudioFile& audio, const INotationProjectPtr& project, const CloudAudioInfo& info)
{
    m_uploadingAudioProgress = audioComService()->uploadAudio(audio.device, audio.format, info.name,
                                                              project->cloudAudioInfo().url, info.visibility,
                                                              info.replaceExisting);
    LOGD() << "Uploading audio started";
    showUploadProgressDialog();

    m_uploadingAudioProgress->progressChanged().onReceive(this, [](int64_t current, int64_t total, const std::string&) {
        if (total > 0) {
            LOGD() << "Uploading audio progress: " << current << " / " << total << " bytes";
        }
    });

    m_uploadingAudioProgress->finished().onReceive(this, [this, project, info](const ProgressResult& res) {
        LOGD() << "Uploading audio finished";

        if (!res.ret) {
            LOGE() << res.ret.toString();
            onAudioUploadFailed(res.ret);
        } else {
            ValMap resMap = res.val.toMap();
            onAudioSuccessfullyUploaded(resMap["editUrl"].toQString());
            if (!info.replaceExisting) {
                CloudAudioInfo newInfo = project->cloudAudioInfo();
                newInfo.url = QUrl(resMap["url"].toQString());
                project->setCloudAudioInfo(newInfo);
            }
        }

        m_uploadingAudioProgress->started().disconnect(this);
        m_uploadingAudioProgress->progressChanged().disconnect(this);
        m_uploadingAudioProgress->finished().disconnect(this);
    });
}

void ProjectActionsController::saveProjectAt(const muse::actions::ActionData& args)
{
    io::path_t path = !args.empty() ? args.arg<io::path_t>(0) : io::path_t();
    if (!path.empty()) {
        saveProjectAt(SaveLocation(path));
    }
}

bool ProjectActionsController::saveProjectAt(const SaveLocation& location, SaveMode saveMode, bool force)
{
    INotationInteractionPtr interaction = currentInteraction();
    if (interaction && interaction->isTextEditingStarted()) {
        interaction->endEditText();
    }

    if (!force) {
        Ret ret = canSaveProject();
        if (!ret) {
            ret = askIfUserAgreesToSaveProjectWithErrors(ret, location);
            if (!ret) {
                return ret;
            }
        }
    }

    if (location.isLocal()) {
        return saveProjectLocally(location.localPath(), saveMode);
    }

    if (location.isCloud()) {
        return saveProjectToCloud(location.cloudInfo(), saveMode);
    }

    return false;
}

bool ProjectActionsController::saveProjectLocally(const muse::io::path_t& filePath, SaveMode saveMode, bool createBackup)
{
    INotationProjectPtr project = currentNotationProject();
    if (!project) {
        return false;
    }

    Ret ret = make_ok();
    if (saveMode == SaveMode::Save) {
        ret = extensionsProvider()->performPoint(EXEC_ONPRE_PROJECT_SAVE);
    }

    if (ret) {
        ret = project->save(filePath, saveMode, createBackup);
    }

    if (!ret) {
        LOGE() << ret.toString();
        if (ret.code() != (int)Err::CorruptionUponSavingError) {
            warnScoreCouldnotBeSaved(ret);
        } else {
            switch (warnScoreHasBecomeCorruptedAfterSave(ret)) {
            case RETRY_SAVE_BTN_ID:
                async::Async::call(this, [this, filePath, saveMode]() {
                    // Retry the save. Do not create a backup this time because the target file has been corrupted
                    // already. Creating a backup file of a corrupted file now makes no sense and will corrupt
                    // the healthy backup file created on the first save attempt.
                    saveProjectLocally(filePath, saveMode, false /*createBackup*/);
                });
                break;

            case SAVE_AS_BTN_ID:
                async::Async::call(this, [this]() {
                    saveProject(SaveMode::SaveAs);
                });
                break;
            }
        }
        return false;
    }

    if (saveMode == SaveMode::Save) {
        ret = extensionsProvider()->performPoint(EXEC_ONPOST_PROJECT_SAVED);
    }

    recentFilesController()->prependRecentFile(makeRecentFile(project));
    return true;
}

bool ProjectActionsController::saveProjectToCloud(CloudProjectInfo info, SaveMode saveMode)
{
    if (m_isProjectUploading) {
        return true;
    }

    m_isProjectUploading = true;

    DEFER {
        m_isProjectUploading = false;
    };

    INotationProjectPtr project = currentNotationProject();

    bool isCloudAvailable = museScoreComService()->authorization()->checkCloudIsAvailable();
    if (!isCloudAvailable) {
        warnCloudIsNotAvailable();
    } else {
        std::string dialogText = muse::trc("project/save", "Log in to MuseScore.com to save this score to the cloud.");
        RetVal<Val> retVal = museScoreComService()->authorization()->ensureAuthorization(true, dialogText);
        if (!retVal.ret) {
            return false;
        }

        using Response = muse::cloud::SaveToCloudResponse::SaveToCloudResponse;
        bool saveLocally = static_cast<Response>(retVal.val.toInt()) == Response::SaveLocallyInstead;
        if (saveLocally && project) {
            RetVal<muse::io::path_t> rv = openSaveProjectScenario()->askLocalPath(project, saveMode);
            if (!rv.ret) {
                LOGE() << rv.ret.toString();
                return false;
            }

            saveProjectLocally(rv.val, saveMode);
            configuration()->setLastUsedSaveLocationType(SaveLocationType::Local);

            return false;
        }
    }

    if (!project) {
        return false;
    }

    bool isPublic = info.visibility == muse::cloud::Visibility::Public;
    bool generateAudio = false;

    if (saveMode == SaveMode::Save && isCloudAvailable) {
        // Get up-to-date visibility information
        RetVal<muse::cloud::ScoreInfo> scoreInfo = museScoreComService()->downloadScoreInfo(info.sourceUrl);
        if (scoreInfo.ret) {
            info.name = scoreInfo.val.title;
            info.visibility = scoreInfo.val.visibility;
            isPublic = info.visibility == muse::cloud::Visibility::Public;
        } else {
            LOGE() << "Failed to download up-to-date score info for " << info.sourceUrl
                   << "; falling back to last known name and visibility setting, namely "
                   << info.name << " and " << static_cast<int>(info.visibility);
        }

        if (isPublic) {
            if (!openSaveProjectScenario()->warnBeforeSavingToExistingPubliclyVisibleCloudProject()) {
                return false;
            }
        }
    }

    if (isCloudAvailable) {
        RetVal<bool> need = needGenerateAudio(isPublic);
        if (!need.ret) {
            return false;
        }

        generateAudio = need.val;
    }

    // TODO(cloud): is this correct for all save modes?
    project->setCloudInfo(info);

    muse::io::path_t savingPath;

    if (project->isCloudProject()) {
        if (saveMode == SaveMode::Save || saveMode == SaveMode::AutoSave) {
            savingPath = project->path();
        }
    }

    if (savingPath.empty()) {
        ID scoreId = muse::cloud::idFromCloudUrl(info.sourceUrl);

        savingPath = configuration()->cloudProjectSavingPath(scoreId.toUint64());
    }

    if (!saveProjectLocally(savingPath, saveMode)) {
        return false;
    }

    if (!isCloudAvailable) {
        return true;
    }

    AudioFile audio;

    if (generateAudio) {
        audio = exportMp3(project->masterNotation()->notation());
        if (!audio.isValid()) {
            return false;
        }
    }

    Ret ret = uploadProject(info, audio, /*openEditUrl=*/ isPublic, /*publishMode=*/ false);

    m_numberOfSavesToCloud++;

    return ret;
}

void ProjectActionsController::alsoShareAudioCom(const AudioFile& audio)
{
    if (!configuration()->showAlsoShareAudioComDialog()) {
        shareAudio(audio);
        return;
    }

    UriQuery query("musescore://project/alsoshareaudiocom");
    query.addParam("rememberChoice", Val(!configuration()->hasAskedAlsoShareAudioCom()));
    RetVal<Val> rv = interactive()->openSync(query);

    if (!rv.val.isNull()) {
        QVariantMap vals = rv.val.toQVariant().toMap();
        bool shareAudioCom = vals["share"].toBool();
        bool rememberChoice = vals["remember"].toBool();

        if (shareAudioCom) {
            shareAudio(audio);
        }

        configuration()->setShowAlsoShareAudioComDialog(!rememberChoice);
        configuration()->setAlsoShareAudioCom(shareAudioCom);
    }

    configuration()->setHasAskedAlsoShareAudioCom(true);
}

Ret ProjectActionsController::askAudioGenerationSettings() const
{
    RetVal<Val> res = interactive()->openSync("musescore://project/audiogenerationsettings");
    if (!res.ret) {
        return res.ret;
    }

    configuration()->setHasAskedAudioGenerationSettings(true);

    return muse::make_ok();
}

RetVal<bool> ProjectActionsController::needGenerateAudio(bool isPublicUpload) const
{
    if (isPublicUpload) {
        return RetVal<bool>::make_ok(true);
    }

    if (!configuration()->hasAskedAudioGenerationSettings()) {
        Ret ret = askAudioGenerationSettings();
        if (!ret) {
            return ret;
        }
    }

    switch (configuration()->generateAudioTimePeriodType()) {
    case GenerateAudioTimePeriodType::Never:
        return RetVal<bool>::make_ok(false);
    case GenerateAudioTimePeriodType::Always:
        return RetVal<bool>::make_ok(true);
    case GenerateAudioTimePeriodType::AfterCertainNumberOfSaves: {
        int requiredNumberOfSaves = configuration()->numberOfSavesToGenerateAudio();
        return RetVal<bool>::make_ok(m_numberOfSavesToCloud % requiredNumberOfSaves == 0);
    }
    }

    return RetVal<bool>::make_ok(false);
}

ProjectActionsController::AudioFile ProjectActionsController::exportMp3(const INotationPtr notation) const
{
    auto tempFile = std::make_shared<QTemporaryFile>(configuration()->temporaryMp3FilePathTemplate().toQString());
    if (!tempFile->open()) {
        LOGE() << "Could not open a temp file";
        return AudioFile();
    }

    QString mp3Path = QFileInfo(*tempFile).absoluteFilePath();
    LOGD() << "mp3 path: " << mp3Path;

    if (mp3Path.isEmpty()) {
        LOGE() << "mp3 path is empty";
        return AudioFile();
    }

    // In the uploaded audio file, the repeats need to be expanded
    bool wasExpandRepeats = notationConfiguration()->isPlayRepeatsEnabled();
    if (!wasExpandRepeats) {
        notationConfiguration()->setIsPlayRepeatsEnabled(true);
    }

    DEFER {
        if (!wasExpandRepeats) {
            notationConfiguration()->setIsPlayRepeatsEnabled(false);
        }
    };

    if (!exportProjectScenario()->exportScores({ notation }, mp3Path)) {
        LOGE() << "Could not export an mp3";
        return AudioFile();
    }

    AudioFile audio;
    audio.format = "mp3";
    audio.device = tempFile;
    audio.device->seek(0);

    return audio;
}

void ProjectActionsController::showUploadProgressDialog()
{
    if (interactive()->isOpened(UPLOAD_PROGRESS_URI).val) {
        return;
    }

    interactive()->open(UPLOAD_PROGRESS_URI);
}

void ProjectActionsController::closeUploadProgressDialog()
{
    if (interactive()->isOpened(UPLOAD_PROGRESS_URI).val) {
        interactive()->closeSync(UriQuery(UPLOAD_PROGRESS_URI));
    }
}

Ret ProjectActionsController::uploadProject(const CloudProjectInfo& info, const AudioFile& audio, bool openEditUrl, bool publishMode)
{
    INotationProjectPtr project = globalContext()->currentProject();
    if (!project) {
        return false;
    }

    auto projectData = std::make_shared<QBuffer>();
    projectData->open(QIODevice::WriteOnly);

    Ret ret = project->writeToDevice(projectData.get());
    if (!ret) {
        LOGE() << ret.toString();
        return ret;
    }

    projectData->close();
    projectData->open(QIODevice::ReadOnly);

    bool isFirstSave = info.sourceUrl.isEmpty();

    // The method must not return until the saving is complete, to prevent the app from being quit prematurely
    QEventLoop eventLoop;

    m_uploadingProjectProgress = museScoreComService()->uploadScore(projectData, info.name, info.visibility, info.sourceUrl,
                                                                    info.revisionId);
    showUploadProgressDialog();
    LOGD() << "Uploading project started";

    m_uploadingProjectProgress->progressChanged().onReceive(this, [](int64_t current, int64_t total, const std::string&) {
        if (total > 0) {
            LOGD() << "Uploading project progress: " << current << " / " << total << " bytes";
        }
    });

    m_uploadingProjectProgress->finished().onReceive(this, [this, project, info, audio, openEditUrl, publishMode,
                                                            isFirstSave, &ret, &eventLoop](const ProgressResult& res) {
        DEFER {
            m_uploadingProjectProgress->progressChanged().disconnect(this);
            m_uploadingProjectProgress->finished().disconnect(this);
            eventLoop.quit();
        };

        ret = res.ret;

        if (!res.ret) {
            LOGE() << res.ret.toString();
            ret = onProjectUploadFailed(res.ret, info, audio, openEditUrl, publishMode);
            return;
        }

        ValMap urlMap = res.val.toMap();
        QString newSourceUrl = urlMap["sourceUrl"].toQString();
        QString editUrl = openEditUrl ? urlMap["editUrl"].toQString() : QString();
        int newRevisionId = urlMap["revisionId"].toInt();

        LOGD() << "Source url received: " << newSourceUrl;

        CloudProjectInfo cpinfo = project->cloudInfo();
        if (cpinfo.sourceUrl != newSourceUrl || cpinfo.revisionId != newRevisionId) {
            // TODO(cloud): does this work correctly with different save modes?
            cpinfo.sourceUrl = newSourceUrl;
            cpinfo.revisionId = newRevisionId;
            project->setCloudInfo(cpinfo);

            if (!project->isNewlyCreated()) {
                project->save();
            }

            if (project->isCloudProject()) {
                moveProject(project, configuration()->cloudProjectPath(muse::cloud::idFromCloudUrl(cpinfo.sourceUrl).toUint64()), true);
            }
        }

        if (audio.isValid()) {
            uploadAudioToMuseScoreCom(audio, newSourceUrl, editUrl, isFirstSave, publishMode);
        } else {
            onProjectSuccessfullyUploaded(editUrl, isFirstSave);

            if (publishMode && (configuration()->alsoShareAudioCom() || configuration()->showAlsoShareAudioComDialog())) {
                alsoShareAudioCom(audio);
            }
        }
    });

    eventLoop.exec();

    return ret;
}

void ProjectActionsController::uploadAudioToMuseScoreCom(const AudioFile& audio, const QUrl& sourceUrl, const QUrl& urlToOpen,
                                                         bool isFirstSave,
                                                         bool publishMode)
{
    m_uploadingAudioProgress = museScoreComService()->uploadAudio(audio.device, audio.format, sourceUrl);

    m_uploadingAudioProgress->progressChanged().onReceive(this, [](int64_t current, int64_t total, const std::string&) {
        if (total > 0) {
            LOGD() << "Uploading audio progress: " << current << " / " << total << " bytes";
        }
    });

    m_uploadingAudioProgress->finished().onReceive(this, [this, audio, urlToOpen, isFirstSave, publishMode](const ProgressResult& res) {
        LOGD() << "Uploading audio finished";

        if (!res.ret) {
            LOGE() << res.ret.toString();
        }

        onProjectSuccessfullyUploaded(urlToOpen, isFirstSave);

        m_uploadingAudioProgress->progressChanged().disconnect(this);
        m_uploadingAudioProgress->finished().disconnect(this);

        if (publishMode && (configuration()->alsoShareAudioCom() || configuration()->showAlsoShareAudioComDialog())) {
            alsoShareAudioCom(audio);
        }
    });
}

void ProjectActionsController::onProjectSuccessfullyUploaded(const QUrl& urlToOpen, bool isFirstSave)
{
    m_isProjectUploading = false;

    closeUploadProgressDialog();

    if (!urlToOpen.isEmpty()) {
        interactive()->openUrl(urlToOpen);
        return;
    }

    QUrl scoreManagerUrl = this->scoreManagerUrl();

    if (configuration()->openDetailedProjectUploadedDialog()) {
        UriQuery query("musescore://project/upload/success");
        query.addParam("scoreManagerUrl", Val(scoreManagerUrl.toString()));
        interactive()->open(query);
        configuration()->setOpenDetailedProjectUploadedDialog(false);
        return;
    }

    if (!isFirstSave) {
        return;
    }

    IInteractive::ButtonData viewOnlineBtn(IInteractive::Button::CustomButton, muse::trc("project/save", "View online"));
    IInteractive::ButtonData okBtn = interactive()->buttonData(IInteractive::Button::Ok);

    std::string msg = muse::trc("project/save", "All saved changes will now update to the cloud. "
                                                "You can manage this file in the score manager on MuseScore.com.");

    interactive()->info(muse::trc("global", "Success!"), msg, { viewOnlineBtn, okBtn },
                        static_cast<int>(IInteractive::Button::Ok))
    .onResolve(this, [this, viewOnlineBtn, scoreManagerUrl](const IInteractive::Result& res) {
        if (res.isButton(viewOnlineBtn.btn)) {
            interactive()->openUrl(scoreManagerUrl);
        }
    });
}

Ret ProjectActionsController::onProjectUploadFailed(const Ret& ret, const CloudProjectInfo& info, const AudioFile& audio, bool openEditUrl,
                                                    bool publishMode)
{
    m_isProjectUploading = false;

    closeUploadProgressDialog();

    Ret userResponse = openSaveProjectScenario()->showCloudSaveError(ret, info, publishMode, true);
    switch (userResponse.code()) {
    case IOpenSaveProjectScenario::RET_CODE_CONFLICT_RESPONSE_SAVE_AS: {
        return saveProject(SaveMode::SaveAs);
    }
    case IOpenSaveProjectScenario::RET_CODE_CONFLICT_RESPONSE_PUBLISH_AS_NEW_SCORE: {
        CloudProjectInfo newInfo = info;
        newInfo.sourceUrl = QUrl();
        return uploadProject(newInfo, audio, openEditUrl, publishMode);
    }
    case IOpenSaveProjectScenario::RET_CODE_CONFLICT_RESPONSE_REPLACE: {
        RetVal<muse::cloud::ScoreInfo> scoreInfo = museScoreComService()->downloadScoreInfo(info.sourceUrl);
        if (!scoreInfo.ret) {
            LOGE() << scoreInfo.ret.toString();
            openSaveProjectScenario()->showCloudSaveError(scoreInfo.ret, info, publishMode, false);
            break;
        }

        int cloudRevisionId = scoreInfo.val.revisionId;
        CloudProjectInfo newInfo = info;
        newInfo.revisionId = cloudRevisionId;
        return uploadProject(newInfo, audio, openEditUrl, publishMode);
    }
    default:
        break;
    }

    return ret;
}

void ProjectActionsController::onAudioSuccessfullyUploaded(const QUrl& urlToOpen)
{
    m_isAudioSharing = false;

    closeUploadProgressDialog();

    interactive()->openUrl(urlToOpen);
}

void ProjectActionsController::onAudioUploadFailed(const Ret& ret)
{
    m_isAudioSharing = false;

    closeUploadProgressDialog();

    openSaveProjectScenario()->showAudioCloudShareError(ret);
}

void ProjectActionsController::warnCloudIsNotAvailable()
{
    closeUploadProgressDialog();

    if (!configuration()->showCloudIsNotAvailableWarning()) {
        return;
    }

    std::string title = muse::trc("project/save", "Unable to connect to the cloud");
    std::string msg = muse::trc("project/save", "Your changes will be saved to a local file until the connection resumes.");

    auto result = interactive()->warning(title, msg,
                                         { IInteractive::Button::Ok }, IInteractive::Button::Ok,
                                         IInteractive::Option::WithIcon | IInteractive::Option::WithDontShowAgainCheckBox);

    result.onResolve(this, [this](const IInteractive::Result& res) {
        configuration()->setShowCloudIsNotAvailableWarning(res.showAgain());
    });
}

bool ProjectActionsController::askIfUserAgreesToSaveProjectWithErrors(const Ret& ret, const SaveLocation& location)
{
    switch (static_cast<Err>(ret.code())) {
    case Err::NoPartsError:
        warnScoreCouldnotBeSaved(muse::trc("project/save", "Please add at least one instrument to enable saving."));
        return false;
    case Err::CorruptionUponOpenningError:
        return askIfUserAgreesToSaveCorruptedScoreUponOpenning(location, ret.text());
    case Err::CorruptionError: {
        auto project = currentNotationProject();
        return askIfUserAgreesToSaveCorruptedScore(location, ret.text(), project->isNewlyCreated());
    }
    default:
        return false;
    }
}

bool ProjectActionsController::askIfUserAgreesToSaveCorruptedScore(const SaveLocation& location, const std::string& errorText,
                                                                   bool newlyCreated)
{
    switch (location.type) {
    case SaveLocationType::Cloud: {
        if (newlyCreated) {
            showErrCorruptedScoreCannotBeSaved(location, errorText);
        } else {
            warnCorruptedScoreCannotBeSavedOnCloud(errorText, !newlyCreated);
        }

        return false;
    }
    case SaveLocationType::Local:
        return askIfUserAgreesToSaveCorruptedScoreLocally(errorText, !newlyCreated);
    case SaveLocationType::Undefined: // fallthrough
    default:
        return false;
    }
}

void ProjectActionsController::warnCorruptedScoreCannotBeSavedOnCloud(const std::string& errorText, bool canRevert)
{
    std::string title = muse::trc("project", "Your score cannot be uploaded to the cloud");

    IInteractive::Text text;
    text.text = muse::trc("project", "This score has become corrupted and contains errors. "
                                     "You can fix the errors manually, or save the score to your computer "
                                     "and get help for this issue on MuseScore.org.");
    text.detailedText = errorText;

    IInteractive::ButtonDatas buttons;
    buttons.push_back(interactive()->buttonData(IInteractive::Button::Cancel));

    IInteractive::ButtonData saveCopyBtn(IInteractive::Button::CustomButton, muse::trc("project", "Save as…"), !canRevert /*accent*/);
    buttons.push_back(saveCopyBtn);

    int defaultBtn = saveCopyBtn.btn;

    IInteractive::ButtonData revertToLastSavedBtn(saveCopyBtn.btn + 1, muse::trc("project", "Revert to last saved"),
                                                  true /*accent*/);

    if (canRevert) {
        buttons.push_back(revertToLastSavedBtn);
        defaultBtn = revertToLastSavedBtn.btn;
    }

    interactive()->error(title, text, buttons, defaultBtn)
    .onResolve(this, [this, saveCopyBtn, revertToLastSavedBtn](const IInteractive::Result& res) {
        int btn = res.button();
        if (btn == saveCopyBtn.btn) {
            m_isProjectSaving = false;
            saveProject(SaveMode::SaveAs, SaveLocationType::Local, true /*force*/);
        } else if (btn == revertToLastSavedBtn.btn) {
            revertCorruptedScoreToLastSaved();
        }
    });
}

bool ProjectActionsController::askIfUserAgreesToSaveCorruptedScoreLocally(const std::string& errorText,
                                                                          bool canRevert)
{
    std::string title = muse::trc("project", "This score has become corrupted and contains errors");

    IInteractive::Text text;
    text.text = !canRevert
                ? muse::trc("project", "You can continue saving it locally, although the file may become unusable. "
                                       "You can try to fix the errors manually, or get help for this issue on MuseScore.org.")
                : muse::trc("project", "You can continue saving it locally, although the file may become unusable. "
                                       "To preserve your score, revert to the last saved version, or fix the errors manually. "
                                       "You can also get help for this issue on MuseScore.org.");
    text.detailedText = errorText;

    IInteractive::ButtonDatas buttons;
    buttons.push_back(interactive()->buttonData(IInteractive::Button::Cancel));

    IInteractive::ButtonData saveAnywayBtn(IInteractive::Button::CustomButton, muse::trc("project", "Save anyway"), !canRevert /*accent*/);
    buttons.push_back(saveAnywayBtn);

    int defaultBtn = saveAnywayBtn.btn;

    IInteractive::ButtonData revertToLastSavedBtn(saveAnywayBtn.btn + 1, muse::trc("project", "Revert to last saved"),
                                                  true /*accent*/);
    if (canRevert) {
        buttons.push_back(revertToLastSavedBtn);
        defaultBtn = revertToLastSavedBtn.btn;
    }

    int btn = interactive()->errorSync(title, text, buttons, defaultBtn).button();

    if (btn == revertToLastSavedBtn.btn) {
        revertCorruptedScoreToLastSaved();
    }

    return btn == saveAnywayBtn.btn;
}

bool ProjectActionsController::askIfUserAgreesToSaveCorruptedScoreUponOpenning(const SaveLocation& location, const std::string& errorText)
{
    switch (location.type) {
    case SaveLocationType::Cloud:
        showErrCorruptedScoreCannotBeSaved(location, errorText);
        return false;
    case SaveLocationType::Local:
        return askIfUserAgreesToSaveCorruptedScoreLocally(errorText, false /*canRevert*/);
    case SaveLocationType::Undefined: // fallthrough
    default:
        return false;
    }
}

void ProjectActionsController::showErrCorruptedScoreCannotBeSaved(const SaveLocation& location, const std::string& errorText)
{
    std::string title = location.isLocal()
                        ? muse::trc("project", "Your score cannot be saved")
                        : muse::trc("project", "Your score cannot be uploaded to the cloud");

    IInteractive::Text text;
    text.text = muse::trc("project", "This score is corrupted. You can get help for this issue on MuseScore.org.");
    text.detailedText = errorText;

    IInteractive::ButtonData getHelpBtn(IInteractive::Button::CustomButton, muse::trc("project", "Get help"));

    interactive()->error(title, text, {
        getHelpBtn,
        interactive()->buttonData(IInteractive::Button::Ok)
    }).onResolve(this, [this, getHelpBtn](const IInteractive::Result& res) {
        if (res.isButton(getHelpBtn.btn)) {
            interactive()->openUrl(configuration()->supportForumUrl());
        }
    });
}

void ProjectActionsController::warnScoreCouldnotBeSaved(const Ret& ret)
{
    std::string message = ret.text();
    if (message.empty()) {
        message = muse::trc("project/save", "An unknown error occurred while saving this file.");
    }

    warnScoreCouldnotBeSaved(message);
}

void ProjectActionsController::warnScoreCouldnotBeSaved(const std::string& errorText)
{
    interactive()->warning(muse::trc("project/save", "Your score could not be saved"), errorText);
}

int ProjectActionsController::warnScoreHasBecomeCorruptedAfterSave(const Ret& ret)
{
    const QString errDetailsMessage = QString::fromStdString(ret.toString()).toHtmlEscaped();

    const QString supportForumLink = String("<a href=\"%1\" style=\"text-decoration: none\">MuseScore.org</a>")
                                     .arg(configuration()->supportForumUrl().toString());

    const std::string title = muse::trc("project/save", "An error occurred while saving your score");

    const std::string body = muse::qtrc("project/save",
                                        "To preserve your score, try saving it again. "
                                        "If this message still appears, please save your score as new copy. "
                                        "You can also get help for this issue on %1.<br/><br/>"
                                        "Error details (please cite when asking for support): %2")
                             .arg(supportForumLink, errDetailsMessage)
                             .toStdString();

    IInteractive::ButtonDatas buttons;

    IInteractive::ButtonData saveAsBtn(SAVE_AS_BTN_ID, muse::trc("project/save", "Save as…"));
    saveAsBtn.role = IInteractive::ButtonRole::ContinueRole;
    buttons.push_back(saveAsBtn);

    IInteractive::ButtonData retryBtn(RETRY_SAVE_BTN_ID, muse::trc("project", "Try again"), true /*accent*/);
    retryBtn.role = IInteractive::ButtonRole::ContinueRole;
    buttons.push_back(retryBtn);

    IInteractive::ButtonData cancelBtn = interactive()->buttonData(IInteractive::Button::Cancel);
    buttons.push_back(cancelBtn);

    return interactive()->errorSync(title, IInteractive::Text(body, IInteractive::TextFormat::RichText),
                                    buttons, retryBtn.btn).button();
}

void ProjectActionsController::revertCorruptedScoreToLastSaved()
{
    TRACEFUNC;

    std::string title = muse::trc("project", "Revert to last saved?");
    std::string body = muse::trc("project", "Your changes will be lost. This action cannot be undone.");

    auto promise = interactive()->warning(title, body, {
        { IInteractive::Button::No, IInteractive::Button::Yes }
    }, IInteractive::Button::Yes, IInteractive::Option::WithIcon);

    promise.onResolve(this, [this](const IInteractive::Result& res) {
        if (res.isButton(IInteractive::Button::No)) {
            return;
        }

        auto currentProject = currentNotationProject();
        muse::io::path_t filePath = currentProject->path();

        bool hasUnsavedChanges = projectAutoSaver()->projectHasUnsavedChanges(filePath);
        if (hasUnsavedChanges) {
            muse::io::path_t autoSavePath = projectAutoSaver()->projectAutoSavePath(filePath);
            fileSystem()->remove(autoSavePath);
        }

        Ret ret = doOpenProject(filePath);
        if (!ret) {
            LOGE() << ret.toString();
        }
    });
}

RecentFile ProjectActionsController::makeRecentFile(INotationProjectPtr project)
{
    RecentFile file;
    file.path = project->path();

    if (project->isCloudProject()) {
        file.displayNameOverride = project->cloudInfo().name;
    }

    return file;
}

void ProjectActionsController::moveProject(INotationProjectPtr project, const muse::io::path_t& newPath, bool replace)
{
    muse::io::path_t oldPath = project->path();
    if (oldPath == newPath) {
        return;
    }

    fileSystem()->move(oldPath, newPath, replace);
    project->setPath(newPath);

    recentFilesController()->moveRecentFile(oldPath, makeRecentFile(project));
}

bool ProjectActionsController::shouldRetryLoadAfterError(const Ret& ret, const muse::io::path_t& filepath)
{
    if (ret) {
        return true;
    }

    switch (static_cast<engraving::Err>(ret.code())) {
    case engraving::Err::FileTooOld:
    case engraving::Err::FileOld300Format:
        return askIfUserAgreesToOpenProjectWithIncompatibleVersion(ret.text());
    case engraving::Err::FileTooNew:
        warnFileTooNew(filepath);
        return configuration()->disableVersionChecking();
    case engraving::Err::FileCorrupted:
        return askIfUserAgreesToOpenCorruptedProject(io::filename(filepath).toString(), ret.text());
    case engraving::Err::FileCriticallyCorrupted:
        warnProjectCriticallyCorrupted(io::filename(filepath).toString(), ret.text());
        return false;
    default:
        warnProjectCannotBeOpened(ret, filepath);
        break;
    }

    return false;
}

bool ProjectActionsController::askIfUserAgreesToOpenProjectWithIncompatibleVersion(const std::string& errorText)
{
    IInteractive::ButtonData openAnywayBtn(IInteractive::Button::CustomButton, muse::trc("project", "Open anyway"), true /*accent*/);

    int btn = interactive()->warningSync(errorText, "", {
        interactive()->buttonData(IInteractive::Button::Cancel),
        openAnywayBtn
    }, openAnywayBtn.btn).button();

    return btn == openAnywayBtn.btn;
}

void ProjectActionsController::warnFileTooNew(const muse::io::path_t& filepath)
{
    interactive()->error(muse::qtrc("project", "Cannot read file %1").arg(io::toNativeSeparators(filepath).toQString()).toStdString(),
                         muse::mtrc("project", "This file was saved using a newer version of MuseScore Studio. "
                                               "Please visit <a href=\"%1\">MuseScore.org</a> to obtain the latest version.")
                         .arg(u"https://musescore.org").toStdString());
}

bool ProjectActionsController::askIfUserAgreesToOpenCorruptedProject(const String& projectName, const std::string& errorText)
{
    std::string title = muse::mtrc("project", "File “%1” is corrupted").arg(projectName).toStdString();
    IInteractive::Text text;
    text.text = muse::trc("project", "This file contains errors that could cause MuseScore Studio to malfunction.");
    text.detailedText = errorText;

    IInteractive::ButtonData openAnywayBtn(IInteractive::Button::CustomButton, muse::trc("project", "Open anyway"), true /*accent*/);

    int btn = interactive()->warningSync(title, text, {
        interactive()->buttonData(IInteractive::Button::Cancel),
        openAnywayBtn
    }, openAnywayBtn.btn).button();

    return btn == openAnywayBtn.btn;
}

void ProjectActionsController::warnProjectCriticallyCorrupted(const String& projectName, const std::string& errorText)
{
    std::string title = muse::mtrc("project", "File “%1” is corrupted and cannot be opened").arg(projectName).toStdString();
    IInteractive::Text text;
    text.text = muse::trc("project", "Get help for this issue on MuseScore.org.");
    text.detailedText = errorText;

    IInteractive::ButtonData getHelpBtn(IInteractive::Button::CustomButton, muse::trc("project", "Get help"), true /*accent*/);

    interactive()->error(title, text, {
        interactive()->buttonData(IInteractive::Button::Cancel),
        getHelpBtn
    }, getHelpBtn.btn).onResolve(this, [this, getHelpBtn](const IInteractive::Result& res) {
        if (res.isButton(getHelpBtn.btn)) {
            interactive()->openUrl(configuration()->supportForumUrl());
        }
    });
}

void ProjectActionsController::warnProjectCannotBeOpened(const Ret& ret, const muse::io::path_t& filepath)
{
    std::string title = muse::mtrc("project", "Cannot read file %1").arg(io::toNativeSeparators(filepath).toString()).toStdString();
    std::string body;

    switch (ret.code()) {
    case int(engraving::Err::FileNotFound):
        body = muse::trc("project", "This file does not exist or cannot be accessed at the moment.");
        break;
    case int(engraving::Err::FileOpenError):
        body = muse::trc("project",
                         "This file could not be opened. Please make sure that MuseScore Studio has permission to read this file.");
        break;
    default:
        if (!ret.text().empty()) {
            body = ret.text();
        } else {
            body = muse::trc("project", "An error occurred while reading this file.");
        }
    }

    interactive()->error(title, body);
}

void ProjectActionsController::convertFileToScore(const ActionData& args)
{
    muse::io::paths_t paths = args.empty() ? muse::io::paths_t() : args.arg<muse::io::paths_t>(0);
    convertFileToScoreScenario()->convertFiles(paths);
}

void ProjectActionsController::clearRecentScores()
{
    recentFilesController()->clearRecentFiles();
}

void ProjectActionsController::continueLastSession()
{
    const RecentFilesList& recentScorePaths = recentFilesController()->recentFilesList();

    if (recentScorePaths.empty()) {
        Ret ret = openPageIfNeed(HOME_PAGE_URI);
        if (!ret) {
            LOGE() << ret.toString();
        }
        return;
    }

    muse::io::path_t lastScorePath = recentScorePaths.front().path;
    openProject(lastScorePath);
}

void ProjectActionsController::exportScore()
{
    static const Uri EXPORT_URI("musescore://project/export");
    if (!interactive()->isOpened(EXPORT_URI).val) {
        interactive()->open(EXPORT_URI);
    }
}

void ProjectActionsController::printScore()
{
    INotationPtr notation = globalContext()->currentNotation();
    if (!notation) {
        return;
    }

    printProvider()->printNotation(notation);
}

async::Promise<io::path_t> ProjectActionsController::selectScoreOpeningFile() const
{
    std::string allExt = "*.starscore *.mscz *.mxl *.musicxml *.xml *.mid *.midi *.kar *.md *.mgu *.sgu *.cap *.capx "
                         "*.ove *.scw *.bmw *.bww *.gtp *.gp3 *.gp4 *.gp5 *.gpx *.gp *.ptb *.mei *.mnx *.json *.tef *.mscx *.mscs *.mscz~";

    std::vector<std::string> filter { muse::trc("project", "All supported files") + " (" + allExt + ")",
                                      muse::trc("project", "StarScore files") + " (*.starscore)",
                                      muse::trc("project", "MuseScore files") + " (*.mscz)",
                                      muse::trc("project", "MusicXML files") + " (*.mxl *.musicxml *.xml)",
                                      muse::trc("project", "MIDI files") + " (*.mid *.midi *.kar)",
                                      muse::trc("project", "MNX files (experimental)") + " (*.mnx *.json)",
                                      muse::trc("project", "MuseData files") + " (*.md)",
                                      muse::trc("project", "Capella files") + " (*.cap *.capx)",
                                      muse::trc("project", "BB files (experimental)") + " (*.mgu *.sgu)",
                                      muse::trc("project", "Overture / Score Writer files (experimental)") + " (*.ove *.scw)",
                                      muse::trc("project", "Bagpipe Music Writer files (experimental)") + " (*.bmw *.bww)",
                                      muse::trc("project", "Guitar Pro files") + " (*.gtp *.gp3 *.gp4 *.gp5 *.gpx *.gp)",
                                      muse::trc("project", "Power Tab Editor files (experimental)") + " (*.ptb)",
                                      muse::trc("project", "MEI files") + " (*.mei)",
                                      muse::trc("project", "TablEdit files (experimental)") + " (*.tef)",
                                      muse::trc("project", "Uncompressed MuseScore folders (experimental)") + " (*.mscx)",
                                      muse::trc("project", "MuseScore developer files") + " (*.mscs)",
                                      muse::trc("project", "MuseScore backup files") + " (*.mscz~)" };

    return interactive()->selectOpeningFile(muse::trc("project", "Open"), configuration()->defaultOpenProjectsPath(), filter);
}

bool ProjectActionsController::hasSelection() const
{
    return currentNotationSelection() ? !currentNotationSelection()->isNone() : false;
}

QUrl ProjectActionsController::scoreManagerUrl() const
{
    return museScoreComService()->scoreManagerUrl();
}

void ProjectActionsController::openProjectProperties()
{
    interactive()->open(PROJECT_PROPERTIES_URI);
}
