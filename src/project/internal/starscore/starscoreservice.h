/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * StarScore Studio — a MuseScore Studio fork
 */
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <set>

#include <QJsonObject>
#include <QObject>

#include "../../istarscoreservice.h"
#include "global/types/string.h"

#include "modularity/ioc.h"
#include "async/asyncable.h"
#include "context/iglobalcontext.h"
#include "notation/iinstrumentsrepository.h"
#include "iprojectcreator.h"
#include "inotationproject.h"
#include "inotationwritersregister.h"
#include "playback/iplaybackcontroller.h"
#include "importexport/audioexport/iaudioexportconfiguration.h"
#include "global/iglobalconfiguration.h"
#include "dockwindow/idockwindowprovider.h"
#include "dockwindow/idockwindow.h"
#include "actions/iactionsdispatcher.h"
#include "iinteractive.h"
#include "../../iprojectfilescontroller.h"
#include "../../irecentfilescontroller.h"

namespace mu::project::starscore::zip {
class Reader;
}

namespace mu::project::starscore {
struct ChordChartData;
}

namespace mu::engraving {
class MasterScore;
class Part;
class Excerpt;
class Measure;
class Score;
struct Interval;
}

namespace mu::project {
//! The song's playback events (what the synthesizer plays) aren't rebuilt after each edit while this lives, but once
//! when it ends. For a run of edits whose every step rebuilds them for the whole song (a style change does: restyling
//! Last Pint's 45 scores spent half its 100 s there). Nothing plays meanwhile.
struct StarScorePlaybackDeferred {
    notation::IMasterNotationPtr master;
    explicit StarScorePlaybackDeferred(const notation::IMasterNotationPtr& m)
        : master(m)
    {
        if (master && master->playback()) {
            // (1.24.0) nested ones (a restyle inside the tidying on opening) leave it to the outermost to end it
            if (depths()[master.get()]++ == 0) {
                master->playback()->setScoreChangesDeferred(true);
            }
        } else {
            master.reset();
        }
    }

    ~StarScorePlaybackDeferred()
    {
        if (master && release() && master->playback()) {
            master->playback()->setScoreChangesDeferred(false);
        }
    }

    //! (1.24.0) The song was closed meanwhile (a question's dialog let another one open): its score is gone, so the
    //! events aren't rebuilt from it at the end
    void abandon()
    {
        if (master) {
            release();
            master.reset();
        }
    }

    StarScorePlaybackDeferred(const StarScorePlaybackDeferred&) = delete;
    StarScorePlaybackDeferred& operator=(const StarScorePlaybackDeferred&) = delete;

private:
    static std::map<const void*, int>& depths()
    {
        static std::map<const void*, int> d;
        return d;
    }

    //! true when this was the outermost
    bool release()
    {
        auto it = depths().find(master.get());
        if (it == depths().end()) {
            return true;
        }
        if (--it->second > 0) {
            return false;
        }
        depths().erase(it);
        return true;
    }
};

//! (1.26.0) A file about to be stored inside a .starscore: what it is and the name it gets
struct StarScoreMediaSource {
    QString path;
    QString kind;
    QString name;
    // (1.42.0) an idea's facts, kept with it (StarScoreMedia)
    QString recorded;
    double seconds = 0.0;
    QString memoTitle;
    QString memoId;
};

class StarScoreService : public IStarScoreService, public muse::Contextable, public muse::async::Asyncable
{
    muse::GlobalInject<IProjectCreator> projectCreator;
    muse::GlobalInject<muse::IGlobalConfiguration> globalConfiguration;
    muse::GlobalInject<iex::audioexport::IAudioExportConfiguration> audioExportConfiguration;
    muse::ContextInject<context::IGlobalContext> globalContext = { this };
    muse::ContextInject<notation::IInstrumentsRepository> instrumentsRepository = { this };
    muse::ContextInject<playback::IPlaybackController> playbackController = { this };
    muse::ContextInject<INotationWritersRegister> writers = { this };
    muse::ContextInject<muse::dock::IDockWindowProvider> dockWindowProvider = { this };
    muse::ContextInject<muse::actions::IActionsDispatcher> dispatcher = { this };
    muse::ContextInject<muse::IInteractive> interactive = { this };
    muse::ContextInject<IProjectFilesController> projectFilesController = { this };
    muse::ContextInject<IRecentFilesController> recentFilesController = { this };

public:
    explicit StarScoreService(const muse::modularity::ContextPtr& iocCtx);

    void init();

    bool hasScore() const override;
    bool isStarScoreFile() const override;

    std::vector<StarScoreSection> sections() const override;
    std::vector<StarScoreArrangement> arrangements() const override;
    QString activeArrangementId() const override;
    StarScoreStatus arrangementStatus(const QString& arrangementId) const override;
    muse::async::Notification changed() const override;
    std::vector<StarScoreTodoItem> todoList() const override;   // starscoretodo.cpp

    std::vector<StarScorePartInfo> parts() const override;

    void showArrangement(const QString& arrangementId) override;
    void setSectionOn(const QString& sectionId, bool on) override;
    void soloSection(const QString& sectionId) override;
    void setAllSectionsOn(bool on) override;
    bool decoOn() const override;
    void toggleDeco() override;

    std::vector<StarScoreSectionTemplate> sectionTemplates() const override;
    std::vector<StarScoreArrangementTemplate> arrangementTemplates() const override;
    muse::Ret newStarScore(const StarScoreNewOptions& options) override;
    muse::Ret newSoloTranscription(const StarScoreSoloTranscriptionOptions& options) override;
    QString soloTranscriptionsFolder() const override;
    bool isSoloTranscription() const override;
    QJsonObject soloTranscriptionInfo() const override;
    std::vector<std::tuple<QString, QString, QString> > soloTiableSongs() const override;
    QStringList soloTranscriptionsTiedTo(const QString& songCode) const override;
    muse::RetVal<QString> exportSoloSheets() override;
    muse::Ret convertToSoloTranscription(const StarScoreSoloTranscriptionOptions& options) override;
    QString soloAutoCopyright(const StarScoreSoloTranscriptionOptions& options) const override;
    QJsonObject soloKeyMenuInfo() const override;
    void setSoloMode(const QString& mode) override;
    void setSoloKeySpelling(int keyIndex, int fifths) override;
    //! Home's list: the open solo's key names brought up to date (when it's on the list)
    void updateSoloRegistryNames();
    //! The default Starsign style settings on the open solo transcription (its main score kept in concert pitch)
    void applySoloStyles();
    //! The playback in the key of the part score showing (a solo's key part score), else as written
    void updateSoloPlaybackTranspose();
    QJsonArray soloLearningList() const override;
    muse::Ret setSoloKeyState(const QString& id, int keyIndex, const QString& state) override;
    muse::async::Notification soloLearningChanged() const override;
    QJsonArray scoreAudioFiles(const QString& scorePath) const override;
    muse::RetVal<QString> addScoreAudio(const QString& scorePath) override;
    muse::Ret removeScoreAudio(const QString& idOrPath) override;
    muse::Ret openScoreAudio(const QString& scorePath, const QString& idOrPath) override;
    muse::Ret relabelScoreAudio(const QString& mediaId) override;
    muse::Ret saveScoreAudioCopy(const QString& mediaId) override;
    std::vector<StarScoreMedia> media() const override;
    QString mediaPath(const QString& mediaId) const override;
    std::vector<StarScoreHornChoice> doublerChoices() const override;
    std::vector<StarScoreHornChoice> lowHornChoices() const override;
    QString rosterDoublerName() const override;
    QString songDoublerInstrumentId(int forHorns = 0) const override;

    muse::RetVal<QString> createSectionFromTemplate(const QString& templateKey, const QString& doublerInstrumentId = {},
                                                    const QString& lowHornInstrumentId = {}) override;
    muse::RetVal<QString> createSection(const QString& templateKey, const QString& name,
                                        const std::vector<StarScoreInstrument>& instruments) override;
    muse::RetVal<QString> createSectionFromParts(const QString& name, const QStringList& partIds) override;
    void setSectionStatus(const QString& sectionId, StarScoreStatus status) override;
    void setSectionAutoStatus(const QString& sectionId) override;
    std::map<QString, StarScoreStatus> partStatuses() const override;
    QStringList partMutes(const QString& partId) const override;
    void setPartMutes(const QString& partId, const QStringList& mutes) override;
    QString togglePartFlugelhorn() override;
    void setPartStatus(const QString& partId, int status) override;
    int partScoreStatus(const mu::engraving::Score* score) const override;
    void setPartScoreStatus(const mu::engraving::Score* score, int status) override;
    void resetPartScore(const mu::engraving::Score* score) override;
    bool partScoreHasLyrics(const mu::engraving::Score* score) const override;
    void respaceLyrics(const mu::engraving::Score* score) override;
    int respaceLyricsIn(mu::engraving::Score* score);
    void resetPartScoreNow(const notation::IExcerptNotationPtr& excerpt);
    void setSectionSkipSheet(const QString& sectionId, const QString& which, bool skip) override;
    void renameSection(const QString& sectionId, const QString& name) override;
    void setSectionParts(const QString& sectionId, const QStringList& partIds) override;
    void moveSection(const QString& sectionId, int newIndex) override;
    void removeSection(const QString& sectionId, bool deleteInstruments) override;

    muse::RetVal<QString> createArrangementFromTemplate(const QString& templateKey, const QString& doublerInstrumentId = {},
                                                        const QString& lowHornInstrumentId = {}) override;
    muse::RetVal<QString> createArrangement(const QString& name, const QStringList& sectionIds) override;
    void renameArrangement(const QString& arrangementId, const QString& name) override;
    void setArrangementSections(const QString& arrangementId, const QStringList& sectionIds) override;
    void moveArrangement(const QString& arrangementId, int newIndex) override;
    void removeArrangement(const QString& arrangementId) override;

    int detectSections() override;

    QString defaultStylePath() const override;
    void setDefaultStylePath(const QString& path) override;
    std::vector<StarScoreStyleRule> styleRules() const override;
    void setStyleRules(const std::vector<StarScoreStyleRule>& rules) override;
    int applyStyles(const QStringList& partIds = {}) override;

    std::vector<StarScoreSolo> solos() const override;
    QString currentSoloId() const override;
    bool canAddSolos() const override;
    bool isSoloProject(const INotationProject* project) const override;
    bool hasUnsavedSolos() const override;
    muse::io::path_t mainProjectPath() const override;
    muse::RetVal<StarScoreSoloPlan> planSolo(const muse::io::path_t& soloFile, int startBar, int endBar) const override;
    muse::RetVal<QString> addSolo(const muse::io::path_t& soloFile, const QString& name, int startBar, int endBar) override;
    muse::Ret showSolo(const QString& soloId) override;
    muse::Ret showMainScore() override;
    muse::Ret refreshSoloBand(const QString& soloId) override;
    void renameSolo(const QString& soloId, const QString& name) override;
    void removeSolo(const QString& soloId) override;
    muse::Ret exportSolo(const QString& soloId, const muse::io::path_t& msczPath) override;
    std::vector<StarScoreReference> references() const override;
    muse::RetVal<QString> addReference(const muse::io::path_t& pdfFile) override;
    QString identicalReferenceName(const muse::io::path_t& pdfFile) const override;
    void removeReference(const QString& referenceId) override;
    muse::io::path_t referencePath(const QString& referenceId) const override;
    QString currentReferenceId() const override;
    void setCurrentReferenceId(const QString& referenceId) override;
    int referencePageCount(const QString& referenceId) const override;
    void setReferenceInvert(const QString& referenceId, bool invert) override;
    void renameReference(const QString& referenceId, const QString& name) override;
    void setReferenceInstrument(const QString& referenceId, const QString& instrument) override;
    void moveReference(const QString& referenceId, int newIndex) override;
    QStringList referenceInstrumentChoices() const override;
    QString referencePageImage(const QString& referenceId, int page, int widthPx) const override;
    QString referencePageCachePath(const QString& referenceId, int page, int widthPx) const override;
    muse::Ret saveAll() override;

    QString bandFolder() const override;
    void setBandFolder(const QString& path) override;
    std::optional<starscore::org::ExportInfo> takeLastExport() override;
    QString projectsFolder() const override;
    QString synthesiaMidiFolder() const;
    void setProjectsFolder(const QString& path) override;
    QString songKind() const override;
    QString songGroup() const override;
    muse::RetVal<QString> moveSongTo(const QString& groupRel) override;
    void followMovedSong(const std::vector<std::pair<QString, QString> >& moves) override;
    muse::RetVal<QString> fileNewSong(const QString& kind) override;
    bool hasVoiceSection() const override;
    QStringList voicePartScoreChoices() const override;
    muse::RetVal<QString> addVoiceToPartScore(const QString& partScoreName) override;
    QString songCode() const override;
    QJsonObject songRecordings() const override;
    QString coverRecordingsWarning() const override;
    void setSongRecordings(const QJsonObject& recordings) override;
    muse::RetVal<StarScoreBandExportPlan> planBandExport() const override;
    muse::RetVal<StarScoreBandExportPlan> planBandExportFor(bool titlesOnly) const;
    void makeBassHornVersions(const QString& sectionId) override;
    std::vector<std::pair<QString, QString> > versionMains(const QString& sectionId) const override;
    std::pair<QString, QString> mainLowHorn(const QString& sectionId) const override;
    std::vector<StarScoreFlexibleSheet> flexibleSheets(const QString& sectionId) const override;
    muse::RetVal<QString> makeFlexibleSheetPart(const QString& sectionId, const QString& sheetName) override;
    StarScoreExportProgress exportProgress() const override;
    std::vector<StarScoreOutdatedSong> outdatedSongs() const override;
    muse::RetVal<QString> updateCurrentSongSheets() override;
    muse::RetVal<QString> convertFromDoubleTime() override;
    //! The song (shown or not) rewritten at half (toDouble false) or twice (true) its note lengths (starscoredoubletime.cpp);
    //! keepBarNumbers: its bars numbered like the original's
    muse::RetVal<QString> convertTimeOf(const INotationProjectPtr& project, bool toDouble, bool keepBarNumbers,
                                        bool throwawayCopy = false);
    //! Makes an older song standard (starscorestandardize.cpp): with apply false, only lists what it would change
    QStringList standardizeSong(bool apply) override;
    void startUpdateAllSheets(const QStringList& paths) override;
    void startApplyStylesToAll(const QStringList& paths) override;
    void cancelUpdateAllSheets() override;
    StarScoreUpdateAllStatus updateAllStatus() const override;
    //! Records where the export is, logs it, and lets the windows repaint
    void reportExportProgress(const QString& phase, int done, int total, const QString& step);
    void endExportProgress() override;
    //! The export progress ended when a run of reportExportProgress calls is over, whichever way the function ends.
    //! (exportToBandFolder itself never ended it: after a plain export the progress read as still running until the
    //! next "Update all sheets" or half-time export, which showed its last sheet in the update window's status.)
    struct ExportProgressScope {
        StarScoreService* service;
        explicit ExportProgressScope(StarScoreService* s)
            : service(s) {}
        ~ExportProgressScope() { service->endExportProgress(); }
        ExportProgressScope(const ExportProgressScope&) = delete;
        ExportProgressScope& operator=(const ExportProgressScope&) = delete;
    };
    int flexibleViewMode() const override;
    void setFlexibleViewMode(int mode) override;
    bool hasFlexibleSections() const override;
    bool sectionScoresShown() const override;
    void setSectionScoresShown(bool shown) override;
    bool percussionScoreShown() const override;
    void setPercussionScoreShown(bool shown) override;
    //! The band's name for a low horn ("Bass Trombone", "Bari Sax", …, "Tuba"), or "" when the instrument isn't one
    //! of the eight. The low horn a 7-Horn section is built on and its stand-in versions are all told apart this way.
    static QString lowHornName(const QString& instrumentId);
    muse::Ret registerBandSong(const QString& title, int category, const QString& code) override;
    muse::RetVal<QString> exportArrangementsAsMscz(const QString& folder) override;
    muse::RetVal<QString> exportToBandFolder(const QStringList& onlyPaths) override;
    muse::RetVal<QString> exportAudioDemos() override;
    void exportToVoiceMemos() override;
    muse::RetVal<QString> exportTimeVariants(const QStringList& onlyPaths, bool halfTime, bool doubleTime) override;
    QStringList bandExportUnticked(const QString& code) const override;
    void setBandExportUnticked(const QString& code, const QStringList& paths) override;

    QString bandSongFolderPath() const override;
    QString songTitle() const override;
    QJsonArray voiceMemos(QString* error) const override;
    muse::RetVal<QStringList> addIdeas(const QVariantList& items) override;
    muse::Ret renameMedia(const QString& mediaId, const QString& name) override;
    QString songNotes() const override;
    void setSongNotes(const QString& notes) override;
    QStringList songTags() const override;
    void setSongTags(const QStringList& tags) override;
    QVariantMap songFacts() const override;
    QVariantMap irealChart() const override;
    void setIRealEdit(const QStringList& lines) override;
    QString irealChartPage(const QStringList& lines) const override;
    QString scoreVersion() const override;
    StarScoreVersionSuggestion suggestVersionBump(const StarScoreBandExportPlan& plan) const override;
    void setScoreVersion(const QString& version) override;

    void syncArrangementScores() override;
    void openArrangementScore(const QString& arrangementId) override;

    std::vector<StarScoreComparison> compareParts(const std::map<QString, QString>& referenceByInstrument) const override;
    void selectBar(const QString& partId, int bar) override;
    bool needsImport() const override;
    StarScoreImportPlan planImport() const override;
    muse::Ret applyImport(const std::map<QString, QString>& sectionByPart, const QStringList& arrangementKeys,
                          bool standardize) override;
    void saveAsNewStarScore() override;

    bool isPanelVisible() const override;
    void setPanelVisible(bool visible) override;
    muse::async::Notification panelVisibleChanged() const override;
    bool progressColorsShown() const override;
    void setProgressColorsShown(bool shown) override;
    muse::async::Notification progressColorsShownChanged() const override;
    QString markProgress(char code) override;
    StarScoreAnnotationTarget annotationTarget() const override;
    StarScoreMuteTarget muteTarget() const override;
    void setNextMuteTarget(const QString& partId) override { m_nextMuteTarget = partId; }
    //! (1.38.0, Joel 25 Nov 2026) Before trumpet or trombone parts are marked Finished: a part with mute instructions
    //! but no mute assigned is offered the Mutes dialog. False: don't mark them Finished.
    bool checkMutesBeforeFinished(const QStringList& partIds);
    mutable QString m_nextMuteTarget;
    QString addPlayerAnnotation(const QString& player, const QString& text) override;
    QString markPlayerAnnotations(const QString& player) override;
    QString unmarkPlayerAnnotations() override;
    void offerMatchingHornParts(const QStringList& sectionIdsBefore) override;
    muse::Ret changePartInstrument(const QString& partId, const QString& instrumentId) override;
    muse::RetVal<QString> makeAlternativeInstrument(const QString& partId, const QString& instrumentId) override;
    //! (source part id, new part id) pairs, instrument by instrument in score order
    std::vector<std::pair<QString, QString> > matchingHornParts(const QString& fromSectionId, const QString& toSectionId) const;
    int copyHornParts(const std::vector<std::pair<QString, QString> >& pairs);
    std::vector<std::pair<QString, QString> > twoTrumpetSources(const StarScoreSection& made) const;
    std::vector<std::pair<QString, QString> > oneHornSources(const StarScoreSection& made) const;
    QString partScoreName(const QString& partId) const;
    bool sectionHasMusic(const StarScoreSection& section) const;
    std::vector<StarScoreVoiceSection> checkVoiceOrder() const override;
    bool minMajSymbolInCurrentScore() const override;
    void setMinMajSymbolInCurrentScore(bool on) override;
    void syncMinMajDefaults();

    muse::Ret exportArrangement(const QString& arrangementId, const muse::io::path_t& msczPath) override;

    StarScoreAuditReport audit() const override;
    void setAuditReferenceSection(const QString& sectionId) override;
    void setAuditIntentional(const QString& issueKey, bool intentional) override;
    void setArrangementAudited(const QString& arrangementId, bool audited) override;
    void setListenApproved(const QString& stepKey, bool approved) override;
    void showAuditIssue(const StarScoreAuditIssue& issue) override;
    void playListenStep(const StarScoreListenStep& step, bool withRhythmSection) override;
    void stopListening() override;
    bool isListening() const override;
    muse::async::Notification listeningChanged() const override;
    QString auditLibraryFolder() const override;
    void setAuditLibraryFolder(const QString& path) override;
    QStringList auditLibraryFiles(const QString& folder) const override;
    StarScoreAuditFileSummary auditFile(const QString& path, bool force) override;
    std::vector<StarScoreAuditFileSummary> cachedLibraryAudit(const QString& folder) const override;
    void songbookRenderSheets(const QString& songPath, std::vector<StarScoreSongbookSheet>& sheets) override;
    muse::RetVal<std::vector<StarScoreSongbookSheet> > songbookChartSheets(const QString& songPath, const QString& arrangementTemplateKey,
                                                                         const QString& chartTitle, const QString& outDir) override;
    void startAuditWalk(const QStringList& paths) override;
    bool auditWalkActive() const override;
    int auditWalkIndex() const override;
    QStringList auditWalkPaths() const override;
    void auditWalkStep(int delta) override;
    void stopAuditWalk() override;

    QList<QImage> renderPracticeExercise(const QString& musicXml, int dpi, double scale = 1.0, int* printableWidthPx = nullptr) override;
    muse::Ret openPracticeExercise(const QString& musicXml, const QString& title, int tempo, bool play) override;
    void openAuditWalkSong();

    struct Data {
        std::vector<StarScoreSection> sections;
        std::vector<StarScoreArrangement> arrangements;
        std::vector<StarScoreSolo> solos;
        std::vector<StarScoreReference> references;
        QString version;   // "4.0.1"; printed in the footer
        std::map<QString, QString> partStatus;   // part id -> status key
        std::map<QString, QStringList> partMutes;   // part id -> its mutes as the sheet names them ("Harmon Mute")
        std::set<QString> flugelhornParts;   // trumpet parts (and Flexible chairs) played on flugelhorn
        //! (1.34.0) alternative-instrument parts (makeAlternativeInstrument); each is also in its section's alternates
        std::set<QString> alternativeParts;
        // Big Band, Orchestra and Marching Band: their full score has a status of its own (arrangement id ->
        // status key); the arrangement is finished only when its full score is marked Finished too
        std::map<QString, QString> scoreStatus;
        // Stand-in versions (alternates) live in their section like its other instruments: shown with it and in its
        // arrangement scores. False in files from before 1.15.1, where they were made hidden; fixed on opening.
        bool alternatesInSection = false;
        // Stand-in versions made before 1.15.3 got their barlines matched to the line they stand in for once; after
        // that their formatting is left to Joel
        bool alternateBarlinesMatched = false;
        // The Flexible chairs' working clefs (treble / soprano / alto, 1.18.7) set once in a file from before that;
        // after that a clef Joel picks for a chair is kept
        bool flexibleClefsSet = false;
        QString fileId;    // permanent id of this .starscore (kept when the file is moved or renamed)
        // The year in an original's copyright line (Joel, 21 Oct 2026): its first performance or release, else the
        // year it was first exported; kept once a sheet has been exported with it (0 = not yet)
        int copyrightYear = 0;
        // The default style file (md5) the whole song was last restyled with; a newer default style is offered once
        // per file when the song is opened (Joel, 22 Oct 2026)
        QString styleFingerprint;
        // StarScore Deco switched on: score ("" = main score, else the part book's name) -> its fonts before
        // (music symbols, music text, dynamics)
        std::map<QString, QStringList> decoRestore;
        // Organizer: each exported sheet's bar signatures at its last export ("sheet path" -> {version, bars, marks}),
        // for bar-by-bar changelog entries; and this song's recordings (a copy of its part of recordings.json)
        QJsonObject exportSignatures;
        // Each Score's system breaks once systems that fit together were joined (export path -> {key, breaks: end
        // ticks}); worked out again when the reference part's systems or the song's bars change
        QJsonObject scoreSystems;
        QJsonObject recordings;
        // (1.28.1) the Song page's notes about the song, as typed
        QString songNotes;
        // (1.29.0) the song's tags, as typed ("ballad", "Ichiban", "needs a vocalist")
        QStringList songTags;
        // (1.30.0) Joel's edited iReal Pro chart: its lines, and the signature of the chart made from the chords it
        // was edited from (to tell when the chords changed since)
        QStringList irealEdit;
        QString irealEditBase;
        // a Solo Transcription (1.24.0): its song, player, band, recording, link, instrument, the song it's tied to,
        // and its twelve key part scores ("keys": [{ "shift", "name" }]); empty for a band song
        QJsonObject solo;

        // Audit mode
        QString auditReferenceSectionId;          // section the others are compared with (empty = automatic)
        QStringList auditIntentional;             // issue keys marked "intentional"
        std::map<QString, std::pair<QString, QString> > auditAudited;   // arrangement id -> (date, fingerprint)
        // part id -> (date, fingerprint): a sheet marked Finished (or in a section marked Finished) no longer needs
        // auditing; an arrangement whose sheets are all like that counts as audited
        std::map<QString, std::pair<QString, QString> > auditPartAudited;
        QStringList auditListened;                // approved listen steps

        //! The "starscore" meta tag held something that isn't JSON (fromJson): the data read as empty, and storeTo
        //! never writes such data back over the tag, so whatever is in the file stays there for Joel to recover
        bool unreadable = false;
    };
    //! A sheet's status as the sheet record keeps it: the least finished of its parts (and a full score's own)
    static StarScoreStatus exportedSheetStatus(const Data& data, const StarScoreBandFile& f);
    //! (1.24.0) MuseScore gives a new part the id after the highest one, so a deleted part's id comes back with the
    //! next instrument added. Everything kept for these part ids (status, mutes, flugelhorn, audited, their place in
    //! sections, stand-in and sheet parts) forgotten; true when anything was there.
    static bool forgetPartIds(Data& data, const QStringList& partIds);

    // (de)serialisation of the "starscore" meta tag; public for tests
    static Data fromJson(const QString& json);
    static QString toJson(const Data& data);
    static QString statusKey(StarScoreStatus status);
    static StarScoreStatus statusFromKey(const QString& key);
    static QString idTextOf(const mu::engraving::Part* part);   // the same as idText (defined in starscoreaudit.cpp)
    //! Big Band, Orchestra and Marching Band are the arrangements whose full score has its own status
    static bool hasOwnScoreStatus(const QString& arrangementTemplateKey);
    //! The full score's own status of such an arrangement (Empty when it has none yet)
    static StarScoreStatus ownScoreStatus(const Data& data, const StarScoreArrangement& arrangement);
    //! A rhythm-section instrument's role: "drums", "percussion", "bass", "guitar" or "keys". The one classifier
    //! behind a section's automatic status (who reads the lead sheet) and the to-do list's rhythm steps.
    static QString rhythmRole(const QString& instrumentId);
    //! Main-score parts of the parts in a part score (each part score staff is linked to a main-score staff);
    //! empty for the main score itself
    static std::vector<mu::engraving::Part*> masterPartsOf(const mu::engraving::Score* score, const mu::engraving::MasterScore* ms);

    //! A part score of two or more rhythm-section instruments named for a player's sheet: "Keys", "Drums",
    //! "Percussion", "Guitar" or "Bass" (Joel, 13 Oct 2026: G.I. Jorge's "Keys" holds the Clavinet and the Bass Synth).
    //! Its instruments are one player's: exported as one sheet under that name, and counted as that role.
    struct RhythmBook {
        QString name;           // "Keys"
        QString role;           // "keys", "drums", "percussion", "guitar", "bass"
        QStringList partIds;    // in score order
    };
    //! The rhythm books of a section's parts (`sectionPartIds`): only part scores whose instruments are all in it
    static std::vector<RhythmBook> rhythmBooks(const mu::engraving::MasterScore* ms, const QStringList& sectionPartIds);
    //! Part id -> its rhythm book's role, for the parts in a rhythm book
    static std::map<QString, QString> rhythmBookRoles(const mu::engraving::MasterScore* ms, const QStringList& sectionPartIds);
    //! The lead sheet section's parts
    std::vector<const mu::engraving::Part*> leadSheetPartsOf(const mu::engraving::MasterScore* ms) const;

private:
    //! Sheets already exported under an older path or name (see starscoreFormerPathsOf) moved to where the export
    //! puts them now, with their sheet record entries; how many moved
    int moveSheetsToCurrentPaths(const StarScoreBandExportPlan& plan);

    //! Organizer: per-bar signatures of a sheet ({bars: [...], marks: {bar: "A"}}), and the 1-3 horn parts analysed
    //! for the Horn Part Guides (starscoreaudit.cpp)
    QJsonObject organizerSignature(const mu::engraving::MasterScore* ms, const QStringList& partIds) const;
    QJsonObject organizerHornAnalysis(const mu::engraving::MasterScore* ms, const StarScoreBandExportPlan& plan) const;
    std::optional<starscore::org::ExportInfo> m_lastExport;
    //! Organizer: each exported sheet's status (with size and md5) and the sheets each folder colour needs, in
    //! 6 Inbox/.organizer/sheets/CODE.json (starscoresheetrecord.cpp). onDisk: the sheets this export wrote or left
    //! as they were because they came out the same
    //! Returns a problem to report ("" when the record was written); the record is left alone when it can't be read
    QString writeSheetRecord(const mu::engraving::MasterScore* ms, const Data& data, const StarScoreBandExportPlan& full,
                             const QStringList& onDisk) const;

    mu::engraving::MasterScore* masterScore() const;
    //! (1.24.0) For a step done a moment later (a timer): true while the song current now is still the current one
    std::function<bool()> currentSongCheck() const;
    void listenCurrentProject();
    Data load() const;
    void store(const Data& data);
    //! The score's StarScore data. Parsing the "starscore" meta tag on every query made each panel refresh parse
    //! it dozens of times, so the result is cached per score and reused while the tag and the instruments are
    //! the same (store() rewrites the tag, which is what invalidates it).
    Data loadFrom(const mu::engraving::MasterScore* score) const;
    struct LoadCacheEntry {
        muse::String tag;
        QString parts;   // the parts' ids and instruments, which loadFrom's result also depends on
        Data data;
    };
    mutable std::map<const mu::engraving::MasterScore*, LoadCacheEntry> m_loadCache;
    //! The sections with their derived "on" flag worked out from the instruments showing
    std::vector<StarScoreSection> sectionsWithOn(const Data& data) const;
    //! The open project whose main score this is (the main project, a solo project or the current one)
    std::shared_ptr<INotationProject> projectOf(const mu::engraving::MasterScore* score) const;
    //! changed() is fired once from the event loop however many stores and undo-stack changes asked for it:
    //! every listener re-reads everything when it fires
    void scheduleChanged();
    bool m_changedScheduled = false;
    //! A score that has gone bad (a bar with the wrong number of beats, as The Courier's bar 60 got an extra half rest on
    //! top of a whole note): checked a moment after each edit, so the warning comes while Undo can still fix it
    void scheduleIntegrityCheck();
    void checkIntegrity();
    //! The part scores' composer and lyricist made the main score's, after an edit that changed the main score's
    //! (in the same undo step), when a song opens and before an export (Joel, 19 Oct 2026)
    void syncCreditsAfterEdit();
    void syncCreditsNow(const char* why);
    QString m_lastCredits;
    bool m_creditsUndoRedo = false;
    int m_integrityGeneration = 0;
    bool m_integrityBroken = false;
    //! Rests that start inside a note or rest of the same voice (nothing valid does): removed when `remove`,
    //! otherwise only counted. `where` gets "Lead Sheet, bar 60" for each. Inside a command when removing.
    int overlappingRests(mu::engraving::MasterScore* ms, bool remove, QStringList* where) const;
    //! Not a QObject itself: the context for its timers, so a pending timer is dropped with the service
    QObject m_timerGuard;
    std::vector<StarScoreFileArrangement> summarizeArrangements(const Data& data, const StarScoreAuditReport& report) const;
    void storeTo(mu::engraving::MasterScore* score, const Data& data, const std::shared_ptr<INotationProject>& project);

    // Solo Transcriptions (starscoresolotranscription.cpp)
    struct SoloKeyScore {
        int index = 0;   // semitones above the original key (0 = the original)
        QString name;
        notation::INotationPtr notation;
        mu::engraving::Score* score = nullptr;
        notation::IExcerptNotationPtr excerpt;
    };
    std::vector<SoloKeyScore> soloKeyScores(const notation::IMasterNotationPtr& master) const;
    QString soloTranscriptionPath(const StarScoreSoloTranscriptionOptions& options) const;
    static QString soloSubtitle(const StarScoreSoloTranscriptionOptions& options);
    static QString soloComposer(const StarScoreSoloTranscriptionOptions& options);
    //! The solo's tag, its twelve key part scores and its data on the (main score of the) project
    muse::Ret setUpSoloTranscription(const INotationProjectPtr& project, const StarScoreSoloTranscriptionOptions& options);
    //! One key's part score: its instrument transposed by `iv`, its notes, key signatures and chord symbols spelled for
    //! it, its clefs the concert ones (or the instrument's own, `writtenClefs`). Nothing undoable.
    void respellSoloKey(mu::engraving::Score* score, const mu::engraving::Interval& iv, bool writtenClefs);
    void scheduleSoloRefresh();
    void refreshSoloTranscription(const notation::IMasterNotationPtr& master, bool syncLayout);
    void onSoloTranscriptionOpened();
    bool soloKeysLayoutStale(const notation::IMasterNotationPtr& master);
    //! (1.30.0) the song's iReal Pro chart's data and title, made as the export makes it; false (why) when it has none
    bool irealChartSource(starscore::ChordChartData& out, QString& title, QString* why) const;
    mu::engraving::Interval soloInstrumentInterval() const;
    //! A key's part score made ready to print: in concert pitch, or written for the instrument. Returns its label.
    QString prepareSoloKeyForSheet(const SoloKeyScore& key, bool written);
    //! dark: the colours lightened for a dark page (the dark-mode sheets)
    int colorSoloSheet(mu::engraving::Score* score, bool dark = false);
    //! The open solo's entry in 8 Solo Transcriptions/.solo-progress.json made or brought up to date after an export
    //! (its key names, the date; what's been learned kept)
    void recordSoloExport(const QStringList& irealSongs);
    int exportSoloChordCharts(QStringList& irealSongs, QStringList& problems, QStringList* notes = nullptr);
    void writeSoloIRealPlaylist(const QString& folder, const QJsonObject& solos);
    void watchSoloChordMutes();
    void hideSoloKeyStaves(const notation::IMasterNotationPtr& master);
    void reconcileSoloChordMute(const notation::INotationPtr& from);
    void syncSoloChordMute(const mu::engraving::InstrumentTrackId& trackId, bool mute);
    muse::async::Notification m_soloLearningChanged;
    // --- media inside the .starscore (1.26.0, starscoremedia.cpp) ---
    using MediaSource = StarScoreMediaSource;
    //! Stores files in the open song (sound files of Transcribe! files linked); the new media's ids
    muse::RetVal<QStringList> addMediaToOpenSong(const std::vector<MediaSource>& sources);
    //! Writes files into a .starscore that isn't open
    muse::RetVal<QStringList> addMediaToClosedFile(const QString& scorePath, const std::vector<MediaSource>& sources);
    //! Asks what a recording is: kind and name ("" kind: cancelled)
    MediaSource askMediaKind(const QString& path, const std::vector<StarScoreMedia>& existing) const;
    std::vector<MediaSource> mediaSourcesFor(const QStringList& paths, const std::vector<StarScoreMedia>& existing,
                                             bool ask) const;
    void loadMedia();
    void extractMedia();
    void watchMedia();
    void offerAudioFolderMoveIn();
    void finishAudioFolderMoveIn();
    QString mediaWorkPath(const StarScoreMedia& m) const;
    std::vector<StarScoreMedia> m_media;
    QStringList m_mediaFolderMoves;   // Audio-folder files moved in, waiting for a save to go to Version History
    std::unique_ptr<QObject> m_mediaWatcher;
    bool m_mediaOpenedOutside = false;   // a Transcribe! file of the song was opened in Transcribe! this session
    QObject* m_autotestJamPlayer = nullptr;   // (1.27.0) the autotest's last jam, for jamwav:
    //! The autotest's media… steps (false: not one of them)
    bool autotestMediaStep(const QString& step);
    QString soloFileKeyName(int keyIndex, bool written) const;
    QString soloVersionForExport();
    int m_soloRefreshGeneration = 0;   // (1.38.0) the solo refresh waits for a pause in editing
    bool m_soloUndoRedo = false;
    bool m_soloRefreshing = false;
    bool m_soloMuteSyncing = false;
    std::vector<std::weak_ptr<mu::notation::INotation> > m_soloMuteWatched;
    std::weak_ptr<notation::INotation> m_soloLastNotation;   // (1.25.2) the score showing, for reconcileSoloChordMute
    QString m_soloLayoutSig;   // the main score's formatting last copied into the twelve keys
    //! The autotest's solo… steps (false: not one of them)
    bool autotestSoloStep(const QString& step);

    // solos
    void onCurrentProjectChanged();
    void clearSolos();
    void extractSolos();
    void restoreMissingWorkingCopies();   // (1.38.0)
    bool unpackWorkingCopy(const starscore::zip::Reader& zip, const QString& entry, const QString& work);
    muse::io::path_t soloWorkPath(const QString& soloId) const;
    muse::RetVal<std::shared_ptr<INotationProject> > loadSoloProject(const QString& soloId);
    muse::Ret buildSoloBand(const std::shared_ptr<INotationProject>& soloProject, const StarScoreSolo& solo);
    muse::Ret injectSolos(const muse::io::path_t& starscorePath);
    //! (1.24.0) The last save of the song couldn't put its solos and reference PDFs into the file: the working folder
    //! is kept when the song closes
    bool m_soloInjectFailed = false;
    mu::engraving::Measure* mainMeasureByNumber(int barNumber) const;
    std::shared_ptr<INotationProject> exportSourceProject() const;
    muse::Ret writePdf(const notation::INotationPtr& notation, const QString& path) const;
    void applyOnSections(const QStringList& onSectionIds, const QString& actionName);
    QStringList onSectionIds(const Data& data) const;
    std::vector<mu::engraving::Part*> masterPartsOf(const mu::engraving::Excerpt* excerpt) const;
    void addPartBooksFor(const QStringList& partIds);
public:
    QString makeKeysPart() override;
    int tidyKeysBrackets();
    //! The copyright line of every score of the song ("copyright" meta tag, printed at the foot of each sheet's first
    //! page), made from its composer text; the year kept in the song once fixYear (exporting)
    void syncCopyrightNow(bool fixYear);
    int copyrightYear() const override;
    QString defaultStyleFingerprint() const;
    //! The settings in the default style file that the main score has otherwise (StarScore's own per-score settings,
    //! staff size, footers, title offsets, multimeasure rests, left out)
    QStringList styleDifferences() const;
    //! On opening: a song restyled with an older default style, or never, whose main score differs from the
    //! default style is asked about once per style file ("Apply it?"); No is remembered for this file and this style
    void offerNewerStyle();
    void setCopyrightYear(int year) override;
    bool songIsCover() const;
    int firstPublicYear() const;
private:
    int applyStylesOnly(const QStringList& partIds, const Data& data);
    void syncMinMajDefaults(const Data& data);
    //! Sound, volume, pan, reverb and mute for each instrument, from the defaults in mixer_defaults.json
    void applyMixerDefaults(const QStringList& partIds);
    //! The chord-symbol playback of these parts muted, in the main score and every part score's mixer (also before
    //! the parts have chord symbols: the track then starts muted)
    void muteChordSymbolTracks(const QStringList& partIds);
    void standardizeImported();
    //! A new "N-Horn Any" section starts with the music of the "N-Horn" section, chair by chair
    void fillAnyHornsFromStandard(const StarScoreSection& anySection);
    //! A Flexible section's chairs written in the clefs that keep their range on the staff: Horn 1 treble, the
    //! 3-Horn's Horn 2 soprano clef, the bottom chair alto clef. Only a chair still in its old clef (treble, the
    //! bottom chair bass) changes. Returns how many chairs changed. The exported sheets have their own clefs.
    //! ownCommand false: inside a command the caller opened (and closes), so several sections cost one layout
    int applyFlexibleView(const StarScoreSection& section, bool ownCommand = true);
    void applyFlexibleViews();
    void syncSectionTabs(const QStringList& turnedOnSectionIds);
    void removeEmptyVersions(const QStringList& partIds);
    //! A part with stand-in versions (a 7-Horn section's main low horn, a Piccolo) marked Finished: offer the versions
    //! it lacks (versionsFor)
    void offerLowAlternates(const QStringList& partIds, bool asked = false);
    //! Legacy audit: marks (or unmarks) these sheets as no longer needing auditing, with a fingerprint of their music
    void markPartsAudited(Data& data, const mu::engraving::MasterScore* ms, const QStringList& partIds, bool audited) const;
    //! instrumentIds: which of the main part's versions (versionsFor ids) to make
    //! anyInstrument (1.34.0): instrumentIds are any horns (an alternative instrument), not versionsFor's; the copy may
    //! move by an octave to fit the horn's range (m_alternativeOctaves says by how many)
    muse::RetVal<QStringList> createLowAlternates(const QString& sectionId, const QString& mainPartId, const QStringList& instrumentIds,
                                                  bool anyInstrument = false);
    int m_alternativeOctaves = 0;
    //! The low horns a 7-Horn main part's stand-in versions can be made on: everything in lowHornChoices() except
    //! the main part's own instrument (the versions are made in this order)
    std::vector<StarScoreHornChoice> lowVersionsFor(const QString& mainInstrumentId) const;
    //! The stand-in versions a part gets, by its instrument and its section's template: the other low horns for a
    //! 7-Horn section's low horn; a Flute for a Piccolo in any horn section (Standard, 1-Horn or custom; not a Flexible
    //! section, whose chairs are concert-pitch "Horn N" staves, nor a big band / orchestra / marching band). Empty for
    //! everything else.
    std::vector<StarScoreHornChoice> versionsFor(const QString& mainInstrumentId, const QString& sectionTemplateKey) const;
    //! The band's name for a part's instrument, for the versions' texts ("Bass Trombone", "Piccolo")
    static QString versionMainName(const QString& instrumentId);
    //! A template's instruments with the New StarScore choices applied: the doubler takes the alto sax chair of a
    //! 3/4/5-Horn section or the soprano sax chair of a 6/7-Horn one; the low horn takes the 7-Horn bass trombone
    std::vector<StarScoreInstrument> templateInstrumentsFor(const StarScoreSectionTemplate& t, const QString& doublerInstrumentId,
                                                            const QString& lowHornInstrumentId) const;
    //! Name the new parts, hide default-hidden parts/staves, make part books; returns the new section
    StarScoreSection finishNewParts(const std::vector<mu::engraving::Part*>& newParts,
                                    const std::vector<StarScoreInstrument>& instruments);
    std::optional<StarScoreSectionTemplate> sectionTemplate(const QString& key) const;
    static void autoHideLeadBassStaff(const notation::IMasterNotationPtr& master, mu::engraving::Part* part);
    void removePartsKeepingSystemObjects(const QStringList& partIdsToRemove);
    //! (1.24.0) forgetPartIds for those of these parts that are gone from the current score, stored
    void forgetRemovedParts(const QStringList& partIds);
    static void removePartsKeepingSystemObjects(const notation::IMasterNotationPtr& master, const QStringList& partIdsToRemove);

    struct StyleSettings {
        QString bandFolder;
        QString defaultStyle;
        int builtinStyleVersion = 0;
        QJsonObject exportUnticked;   // song code -> [relative paths]
        std::vector<StarScoreStyleRule> rules;
    };
    void installBuiltinDefaultStyle();
    //! starscore_styles.json, read once and kept until saveStyleSettings() writes it (it was re-read on every
    //! defaultStylePath() / styleRules() / bandFolder() call, several times per refresh)
    StyleSettings loadStyleSettings() const;
    void saveStyleSettings(const StyleSettings& settings);
    mutable std::optional<StyleSettings> m_styleSettings;

    static QString uniqueId(const QStringList& taken, const QString& base);
    static QString idText(const mu::engraving::Part* part);

    muse::async::Notification m_changed;
    muse::async::Notification m_panelVisibleChanged;
    muse::async::Notification m_progressColorsShownChanged;

    std::shared_ptr<INotationProject> m_mainProject;
    std::map<QString, std::shared_ptr<INotationProject> > m_soloProjects;
    QString m_workDir;
    QString m_currentReferenceId;
    QString currentScoreKey() const;
    void pickReferenceForCurrentScore();
    QStringList referenceViewSettingsKeys() const;
    void ensureFileId();
    void showOldAlternates();
    //! The horn part scores show their exported title (instrument name, arrangement label); see starscorebandexport.cpp
    int labelPartBooks();
    //! The 4-Horn 2-Trumpet section's four horns in one bracket, in the main score and its arrangement's score (Joel,
    //! 17 Oct 2026: its parts are made by StarScore, so they had none). Returns in how many scores one was added.
    int bracketTwoTrumpetSections();
    std::vector<StarScoreTodoItem> todoList(const Data& data) const;   // starscoretodo.cpp
    //! The to-do list as a printable page (HTML for the organizer's PDF printer)
    QString todoPdfHtml(const QString& title, const QString& code, const QString& version) const;
    //! Horn parts are named "7H: Bari Sax", "3H Flexible: Horn 1"…; returns how many were renamed
    int standardizeHornNames();
    //! Tidying on opening a file: older stand-in versions shown, horn names, part score titles
    void tidyOpenedScore();
    //! (1.24.0) tidyOpenedScore is running (it may be waiting on a question): "Update all sheets" waits for it
    bool m_tidying = false;
    //! A song's 4-string and 5-string bass guitar parts made one "Bass Guitar" part with the 4-string part's notes
    //! (Joel, 14 Oct 2026: "one single bass guitar part"). apply false: only says what it would do. Returns a line
    //! saying what was (or would be) done, empty when the song doesn't have the pair.
    QString mergeBassParts(bool apply);
    void clearComposerInCurrentScore();
    //! (1.24.0) The part scores clearComposerInCurrentScore saw to, with the undo stack's state then (its index and
    //! last step): looked at again only after an edit. Cleared when another song opens.
    std::map<const mu::engraving::Score*, std::pair<size_t, const void*> > m_composerClearedAt;
    void lockFinishedScore(engraving::Score* score);
    void lockFinishedParts(const QStringList& partIds);
    void openPartBooks(const QStringList& partIds);
    // --- vocal covers (starscorevoice.cpp) ---
    //! A "+ Voice" part score: the Voice above another part score's instruments
    struct VoiceScore {
        notation::IExcerptNotationPtr score;   // "Bass Guitar + Voice"
        notation::INotationPtr source;         // "Bass Guitar" (null when that part score is gone)
        QString sourceName;
        QStringList sourcePartIds;          // the instruments under the Voice
        QString voicePartId;
    };
    static QString voicePartIdOf(const Data& data);
    std::vector<VoiceScore> voiceScores(const notation::IMasterNotationPtr& master) const;
    //! The + Voice part score made (no undo step of its own: call inside one)
    notation::INotationPtr makeVoiceScore(const notation::IMasterNotationPtr& master, const QString& sourceName, const QString& name);
    //! Its style, breaks, locks, text positions and bar widths from the source part score; the Voice staff full
    //! size, bracketed with the instrument, and the rehearsal marks and system texts above it. Inside an undo step.
    //! Returns whether anything was copied.
    bool formatVoiceScore(const VoiceScore& v);
    int remakeStrayVoiceScores(const notation::IMasterNotationPtr& master);
    //! Every + Voice part score formatted from its source again (the export does this first). Returns how many.
    int refreshVoiceScores();
    //! The "Lead Sheet + Voice" part score made once the Voice and the lead sheet are both Finished (a vocal cover);
    //! nothing when it exists already. Returns whether it was made.
    bool makeLeadSheetVoiceWhenReady();
    // Automatic test run (starscoreautotest.cpp): STARSCORE_AUTOTEST=<output folder>
    static bool autotestRequested();
    void startAutotest();
    void runAutotestSteps(QStringList steps, int reportNumber);
    void autotestReport(const QString& base);
    bool m_autotestStarted = false;
    bool m_autotestAuditWithLayout = false;   // the "auditfile:…:layout" step: the library audit's copy laid out on loading, as before
    QJsonObject loadReferenceView() const;
    void recordReferenceView();
    void listenReferencePanel();
    void applyReferencePanelState();

    // audit
    StarScoreAuditReport auditScore(const mu::engraving::MasterScore* ms, const Data& data) const;
    std::vector<StarScoreVoiceSection> checkVoiceOrderIn(const mu::engraving::MasterScore* ms, const Data& data) const;
    void onPlaybackPosition(int tick);
    muse::async::Notification m_listeningChanged;
    StarScoreExportProgress m_exportProgress;
    // "Update all sheets"
    INotationProjectPtr m_exportSource;   // a converted copy being exported (exportTimeVariants), else none
    QString m_exportVariant;              // "Half-Time" / "Double-Time" while that copy is exported
    bool m_exportDryRun = false;          // the export writes nothing; m_dryRunChanged gets the sheets that would change
    QStringList m_dryRunChanged;
    QStringList m_dryRunAnnotated;        // sheets whose copies with players' annotations would change
    QStringList m_updateQueue;
    bool m_bulkStyles = false;   // the run applies part styles instead of updating sheets
    //! When StarScore starts: songs' files named "Title.starscore" renamed "CODE - Title.starscore"; how many
    int renameLibraryFilesToCodes();
    //! (1.37.0) Songs Google Drive took out of their folders (its canceled_uploads, lost_and_found): offered back once
    void checkDriveRemovedCopies();
    //! Part scores named after a player ("Harley", "Percussionist", "Guest Player: Bassoon") renamed after their
    //! instrument ("Bass (5-String)", "Percussion Lead", "Bassoon"); how many
    int renamePersonNamedPartScores();
    int renameOffSchemePartScores();
    int addMissingPartScores();
    StarScoreUpdateAllStatus m_updateStatus;
    int m_updateWaits = 0;
    void updateAllNext();
    void updateAllWhenOpen(const QString& path);
    std::map<QString, bool> m_listenVisibility;   // every part's visibility before listening
    // instruments shown only to show an audit issue: they don't count toward a section being on, aren't
    // remembered as part of a section, and are hidden again when another issue is shown
    std::set<QString> m_auditRevealed;
    bool m_listening = false;
    int m_listenStartTick = -1;
    int m_listenEndTick = -1;
    bool m_restoringReferenceView = false;
    bool m_referencePanelTouched = false;   // you opened or closed the reference panel since the file opened
    qint64 m_projectOpenedMs = 0;   // when the current project was opened (ms since epoch): the notation page
                                    // restores its panels a moment later, which can reopen the reference panel
    bool m_switching = false;
};
}
