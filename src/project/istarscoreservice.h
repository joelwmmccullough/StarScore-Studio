/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * StarScore Studio — a MuseScore Studio fork
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 */
#pragma once

#include <QImage>
#include <QList>

#include <map>
#include <optional>
#include <utility>
#include <tuple>
#include <vector>

#include <QJsonObject>
#include <QJsonArray>
#include <QString>
#include <QVariantMap>
#include <QStringList>

#include "internal/starscore/organizer/orgchangelog.h"

#include "modularity/imoduleinterface.h"
#include "global/io/path.h"
#include "global/types/ret.h"
#include "global/types/retval.h"
#include "global/async/notification.h"

namespace mu::engraving {
class Score;
}

namespace mu::project {
class INotationProject;

//! Bumped whenever a change in StarScore makes exported sheets come out differently, so "Update all sheets" knows
//! which songs to look at (each song's sheet record keeps the number its sheets were made with; none means 1).
//! 2: 1.18.18, the six Scores, their names top left, multimeasure rests, the minor-major 7 footnote.
//! 3: 1.18.19, the Scores renamed "CODE - Section Score (Concert).pdf"… (renamed in place, not made again).
//! 4: 1.18.20, the minor-major 7 footnote says "denotes" (was "indicates").
//! 5: 1.38.0, additive time signatures explained in a footnote.
inline constexpr int STARSCORE_SHEET_FORMAT = 5;

//! A song whose sheets were made before the sheet format last changed ("Update all sheets")
struct StarScoreOutdatedSong {
    QString path;           // the .starscore
    QString title;
    QString code;
    int sheetFormat = 1;    // what its sheets were made with
    QString exportedWith;   // the StarScore version of its last export, when known
    int finishedSheets = 0; // sheets exported while Finished (the ones that can be updated)
};

//! Where "Update all sheets" is
struct StarScoreUpdateAllStatus {
    bool running = false;
    bool finished = false;
    int songIndex = 0;      // the song being updated (0-based)
    int songCount = 0;
    QString song;
    QString phase;          // "Opening", "Comparing", "Exporting", "Saving"
    QStringList results;    // one line per song done
};

//! Where a running export is (Joel, 6 Oct 2026: a window shows it live instead of a beachball)
//! The part the Mutes dialog is for (see IStarScoreService::muteTarget)
struct StarScoreMuteTarget {
    QString problem;        // why there's nothing to set (no brass part open), or empty
    QString partId;
    QString partName;       // "3H: Trumpet"
    QStringList options;    // the mutes offered, most used first ("Straight Mute", "Cup Mute"…)
    QStringList chosen;     // the part's mutes now (a typed-in one too)
    bool flexible = false;  // a Flexible chair: shown only on its sheets for brass instruments
};

//! The selection a player annotation goes on (see IStarScoreService::annotationTarget)
struct StarScoreAnnotationTarget {
    QString problem;          // why nothing can be added or marked here, or nothing
    QString sheet;            // the part score's name
    bool canAdd = false;      // a note or rest is selected: a text can be added there
    int count = 0;            // selected markings that can be annotations
    int inOtherScores = 0;    // of those, how many are in the full score or other part scores too
    QStringList owners;       // whose annotations are among them
    QStringList players;      // the band's current players, then anyone else with annotations in the song
    QString defaultPlayer;    // who reads this sheet (the roster), or the last player chosen
    QStringList summary;      // the song's annotations: "Ben: 3 (7H: Tenor Sax 2)"
};

struct StarScoreExportProgress {
    bool running = false;
    QString phase;   // "Sheets", "Audio demos", "Chord charts"…
    int done = 0;    // steps finished in this phase
    int total = 0;
    QString step;    // what's being made now ("4H Tpt Alt Ten Tbn/COUR - Bb Score.pdf")
};

//! How the Flexible chairs are shown while writing (Joel, 6 Oct 2026); Reference is the default
enum class StarScoreFlexibleView {
    Reference = 0,   // B♭ Trumpet, (Alto Sax), Tenor Sax
    RangeClefs,      // treble, (soprano), alto
    StandardClefs,   // treble, (treble), bass
    TrebleClefs,     // treble, (treble), treble an octave down
    BassClefs,       // bass an octave up, (bass an octave up), bass
    Bb,              // B♭ Trumpet, (B♭ Trumpet), Tenor Sax
    Eb,              // Alto Sax or E♭ Trumpet, (the same), Bari Sax
};

//! Status shown by the coloured dot on each section (and, derived, each arrangement).
enum class StarScoreStatus {
    Empty = 0,
    Sketch,
    InProgress,
    WrittenUnformatted,   // "Written, unformatted" (Joel, 13 Oct 2026): the notes are in, the layout isn't done
    NeedsReview,
    Finished
};

//! A section is a named group of instruments inside the one score: "Lead Sheet", "3-Horn Section",
//! "Rhythm Section". A part can (rarely) belong to more than one section. Parts in no section are
//! never touched by the toggles.
//!
//! A section is "on" when any of its instruments is visible. Turning it off remembers which of its
//! instruments were visible, so turning it back on restores them (e.g. Congas stay hidden).
struct StarScoreSection
{
    QString id;
    QString name;
    QString templateKey;     // "lead-sheet", "3-horn", "rhythm", … or "custom"
    StarScoreStatus status = StarScoreStatus::InProgress;   // when autoStatus: worked out from its parts
    bool autoStatus = true;  // new sections start on "Auto": the least-finished status of the section's parts (a part with no tag counts as Empty)
    bool on = true;          // derived, not stored
    QStringList partIds;     // muse::ID of each part, as text
    QStringList shownPartIds;  // parts to show when the section is turned on
    //! Rhythm sections marked Finished: players that read from the lead sheet instead of their own sheet
    //! ("drums", "percussion", "keys"); those sheets start unticked in the band export
    QStringList skipSheets;
    //! Derived, not stored. Rhythm section on "Auto": drums, percussion and keys parts with no tag read the lead sheet.
    //! leadSheetFinish = Finished that way (the tagged parts are all finished); autoSkipSheets = which of them.
    bool leadSheetFinish = false;
    QStringList autoSkipSheets;
    //! Stand-in versions of a part, e.g. the 7-Horn section's Baritone and Bass Saxophone versions of the Bass
    //! Trombone line: alternate part id -> the part it stands in for. Shown and hidden with their section and
    //! in its arrangement's score; they get their own part scores and sheets, and aren't counted as extra
    //! lines by the audit or the listen-through.
    std::map<QString, QString> alternates;
    //! Flexible sections: sheets made into parts of their own to edit by hand ("Horn 1 - Alto Sax" -> part id). The
    //! export prints such a part as it is instead of making that sheet from the chair. Each is also in alternates
    //! (standing in for its chair) and hidden in the score.
    std::map<QString, QString> sheetParts;
};

//! One sheet a Flexible section prints (see IStarScoreService::flexibleSheets)
struct StarScoreFlexibleSheet {
    QString name;           // "Horn 1 - Alto Sax"
    QString chairPartId;    // the chair it is made from
    QString instrumentId;   // "alto-saxophone"
    int clef = 0;           // 0 treble, 1 bass, 2 alto, 3 tenor (the Trombone (Tenor Clef) sheet)
    QString partId;         // the part it was made into to edit by hand, or empty
};

//! An arrangement is a named set of sections, e.g. "3-Horn Standard" = Lead Sheet + 3-Horn Section + Rhythm Section.
//! Clicking an arrangement shows exactly its sections and hides/mutes every other section.
struct StarScoreArrangement
{
    QString id;
    QString name;
    QString templateKey;     // template it was made from, or empty
    QStringList sectionIds;
    QString scoreName;       // name of the arrangement's own score (a part book of all its instruments)
};

struct StarScoreInstrument
{
    QString instrumentId;        // MuseScore instrument id, e.g. "bb-trumpet"
    QString partName;            // name for the part, e.g. "Trumpet" (empty = MuseScore default)
    QString shortName;           // short name (empty = the instrument's own, numbered like the part name)
    bool hidden = false;         // hidden when the section is first created (e.g. Congas)
    std::vector<int> hiddenStaves;  // staves of the instrument hidden by default (e.g. 1 = bass staff of a grand staff)
    bool autoHideLowerStaff = false; // lead sheet: the bass staff shows only in systems where it has music
    // Playable ranges in concert pitch (MIDI numbers; -1 = keep the instrument's own). MuseScore colours notes
    // outside the amateur range dark yellow and outside the pro range red.
    int minPitchA = -1;
    int maxPitchA = -1;
    int minPitchP = -1;
    int maxPitchP = -1;
};

struct StarScoreSectionTemplate
{
    QString key;
    QString name;
    std::vector<StarScoreInstrument> instruments;
};

struct StarScoreArrangementTemplate
{
    QString key;
    QString name;
    QStringList sectionKeys;   // StarScoreSectionTemplate keys
};

struct StarScoreNewOptions
{
    QString title;
    QString subtitle;
    QString composer;
    int keyFifths = 0;          // -7 … 7
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    int tempoBpm = 120;
    int measures = 512;
    QString arrangementTemplateKey = "3-horn-standard";
    //! Standard sections of 3 or more horns: what the woodwind doubler plays (a doublerChoices() instrument id).
    //! It takes the alto saxophone chair in the 3/4/5-Horn sections and the soprano saxophone chair in 6/7-Horn.
    //! Empty = the template's own instrument.
    QString doublerInstrumentId;
    //! 7-Horn Standard: the main low horn (a lowHornChoices() id), the 7th chair instead of the bass trombone.
    //! Empty = bass trombone.
    QString lowHornInstrumentId;
};

//! File › New › Solo Transcription (1.24.0): a transcribed solo, in all twelve keys
struct StarScoreSoloTranscriptionOptions
{
    QString song;
    QString player;
    QString band;
    QString recording;           // album or recording
    QString link;                // a YouTube (or other) link to the recording
    QString instrumentId;        // MuseScore instrument id ("tenor-saxophone")
    QString tiedSongCode;        // the Starsign song it belongs to ("AMPL"), or ""
    QString copyright;           // the sheets' copyright line ("" = soloAutoCopyright's)
    QString mode = "major";      // "major" / "minor": how the keys are named ("D♭ major", "B♭ minor")
    int keyFifths = 0;           // concert key signature
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    int tempoBpm = 120;
    int measures = 512;
    //! With a song open in this window the new file is made and saved on its own, then opened (in a window of its
    //! own); true (the autotest) makes it this window's score instead
    bool replaceOpenScore = false;
};

//! An instrument a New StarScore dropdown offers: its MuseScore id, the part name it gets, and the band's name for it
struct StarScoreHornChoice
{
    QString instrumentId;        // "alto-saxophone"
    QString partName;            // "Alto Saxophone"
    QString bandName;            // "Alto Sax"
};

//! "Always give this part book this style": a MuseScore style file (.mss) applied to part books
//! whose instrument is in a section made from `sectionKey` (empty = any section) and whose
//! part name is `partName` (empty = any part). Rules are app-wide, not per file.
struct StarScoreStyleRule
{
    QString sectionKey;
    QString partName;
    QString stylePath;
};

//! A solo transcription stored inside the .starscore as its own score (entry "StarScoreSolos/<id>.mscz").
//! It covers bars startBar..endBar of the main score, played `passes` times (1 = written out).
struct StarScoreSolo
{
    QString id;
    QString name;
    QString file;
    int startBar = 1;
    int endBar = 1;
    int passes = 1;
    int soloBars = 0;
};

//! A reference PDF (e.g. the original chart of a cover) stored inside the .starscore
//! (entry "StarScoreReferences/<file>"). Copied to "Reference PDFs/" when exporting to Sheets and Demos.
struct StarScoreReference
{
    QString id;
    QString name;                // shown in the menu and used as the exported file name, e.g. "Bet - Original Chart"
    QString file;                // entry inside the .starscore
    bool invert = true;          // shown with inverted colours in the panel (never in exports)
    QString instrument;          // which part it is for, e.g. "Bass Guitar" (empty = the whole band / none)
};

//! (1.26.0, Joel 5 Nov 2026) A recording, stem, video or Transcribe! file stored inside the .starscore, the way
//! reference PDFs are (entry "StarScoreMedia/<id>/<fileName>"; the list is the entry "StarScoreMedia/media.json")
struct StarScoreMedia
{
    QString id;
    QString name;        // shown on the chip: "Full mix", "Piano", "No piano", "Video", or the file's own name
    QString kind;        // "full" | "piano" | "nopiano" | "video" | "transcribe" | "audio" (anything else)
    QString fileName;    // the file's name when it was added ("Tumba (Piano).wav")
    qint64 bytes = 0;
    quint32 crc = 0;     // its zip checksum (with bytes: the same file added twice is noticed)
    QString soundId;     // a Transcribe! file: the media it was made on
    // (1.42.0) an idea (kind "idea", a voice memo): when it was recorded (ISO date and time), how long it is, and the
    // memo's own title and id in Voice Memos ("" for a file added another way)
    QString recorded;
    double seconds = 0.0;
    QString memoTitle;
    QString memoId;
    QString entry() const { return "StarScoreMedia/" + id + "/" + fileName; }
};

//! What adding a solo file would do, shown before the user confirms
struct StarScoreSoloPlan
{
    int soloBars = 0;
    int startBar = 1;
    int endBar = 1;
    int passes = 1;
    bool repeated = false;
    QString summary;
    QString warning;
};

//! One instrument's part in "Compare parts": per bar, 0 = same as the reference part, 1 = different, 2 = both rest, 3 = same apart from the octave
struct StarScoreComparedPart
{
    QString partId;
    QString label;               // e.g. "Trumpet — 3-Horn Section"
    QString summary;             // e.g. "Differs from 3-Horn Section in bars 17–24, 41"
    bool isReference = false;
    std::vector<int> bars;
};
struct StarScoreComparison
{
    QString instrument;          // e.g. "Trumpet"
    int barCount = 0;
    std::vector<StarScoreComparedPart> parts;
};

//! "Check voice order": one rule between two parts of a section. Per bar: 0 = in order, 1 = crossed (the lower
//! part goes above the upper), 2 = doubling (same pitch), 3 = crossed where that is allowed but not preferred,
//! 4 = the two parts never sound together in the bar
struct StarScoreVoiceRule
{
    QString upperPartId;
    QString lowerPartId;
    QString label;               // e.g. "Trumpet 1 above Alto Saxophone"
    QString summary;             // e.g. "Crossed in bars 12, 30–31; doubled in bar 7"
    bool strict = true;
    std::vector<int> bars;
};
//! One step of the open song's to-do list, in priority order (StarScoreService::todoList)
struct StarScoreTodoItem
{
    QString key;            // "3-horn", "bass-guitar", "lead", "drums", … "marching-band"
    QString title;          // "3-Horn Section"
    int status = -1;        // StarScoreStatus of the least finished part in it; -1 = not in the score yet
    QStringList details;    // what isn't finished yet: "Trumpet: In progress", "no Trombone sheet", …
    QString note;           // e.g. "Keys read the lead sheet"
};

struct StarScoreVoiceSection
{
    QString section;
    int barCount = 0;
    std::vector<StarScoreVoiceRule> rules;
};

//! One PDF the band export will write, relative to the song's folder in "Sheets and Demos"
struct StarScoreBandFile
{
    QString relativePath;        // e.g. "3H Tpt Alt Ten/AMPL - Alto Sax.pdf"
    QStringList partIds;         // one part = its part book; several = a score of just those instruments
    bool isScore = false;
    bool defaultUnchecked = false;   // left unticked in the export dialog unless the user ticks it
    QString sourceFile;          // a file copied as it is (reference PDFs) instead of printing the score

    // "Any Horns" chair versions: the chair is re-written for a transposition and clef at export time
    bool isVersion = false;
    int transposeDiatonic = 0;   // sounding relative to written, as MuseScore stores it (Bb trumpet = -1/-2)
    int transposeChromatic = 0;
    int clef = 0;                // 0 = treble, 1 = bass, 2 = alto, 3 = tenor, 4 = treble 8vb, 5 = bass 8va
    QString header;              // part name printed on the sheet, e.g. "3-Horn Arr: Horn 2 in Bb"
    // Title frame on the printed sheet (horn sheets): the horn's name top left, the arrangement top right,
    // e.g. "Trumpet in B♭" / "2-Horn Arrangement". Applied only while printing; the score isn't changed.
    QString sheetLeft;
    QString sheetRight;
    //! A Score printed at written pitch (the transposing score); other Scores are printed at concert pitch
    bool transposingScore = false;
    //! A Flexible section's Score, in one of its four versions: "C" (concert; treble, the bottom horn in bass clef),
    //! "Bb" and "Eb" (written for B♭ or E♭ horns; treble, the bottom horn in treble clef an octave down) or "Bass"
    //! (concert; bass clef an octave up, the bottom horn in bass clef). Empty for every other file.
    QString flexibleScoreKey;
    //! A section Score in one of its four extra versions (Joel, 6 Oct 2026): "Bb" and "Eb" (each instrument written in
    //! the nearest B♭ or E♭ transposition, all in treble clef), "Treble" and "Bass" (each instrument in that clef, at
    //! the octave that suits its notes). Drums, percussion and instruments of two staves stay as they are. Empty for
    //! every other file.
    QString scoreKey;
    //! The same sheet's names before StarScore renamed it ("1 Rhythm/PINT - Accordion.pdf" for "1 Rhythm/PINT - Keys.pdf")
    //! or put it on a sheet with another instrument ("1 Rhythm/GIJO - Bass Synth.pdf", now on "GIJO - Keys.pdf"):
    //! archived once the sheet is written under its new name
    QStringList formerPaths;
    //! A "+ Voice" sheet (Joel, 19 Oct 2026): the Voice above another sheet's instruments ("CODE - Bass + Voice.pdf"),
    //! printed from its "+ Voice" part score. Not counted as one of the song's own sheets in the sheet record.
    bool withVoice = false;
};

//! Export to Sheets and Demos: which version number to raise for this export, judged from what changed in the music
//! since each sheet's last export (see IStarScoreService::suggestVersionBump)
struct StarScoreVersionSuggestion {
    int bump = 0;            // 0 keep the version, 1 major, 2 minor, 3 patch
    QStringList reasons;     // why, one line each ("the song is 4 bars longer (52, was 48)")
};

struct StarScoreBandExportPlan
{
    QString bandFolder;          // .../Sheets and Demos
    QString songFolder;          // e.g. "1 Amplitudes"
    QString code;                // e.g. "AMPL"
    std::vector<StarScoreBandFile> files;
    QStringList notes;           // things that were skipped, and why
    QStringList anyHornFolders;  // "NH Any Horns" folders: sheets there with older names are archived after exporting
    //! Horn folders under an older name -> the folder that replaces them ("3H Tpt Flu Ten" -> "3H Tpt Pic Ten", a
    //! piccolo labelled "Flute" before 1.17.1): the old folder's sheets are archived once the new ones are written
    std::map<QString, QString> renamedFolders;

    // The song isn't in Sheets and Demos yet: the dialog asks for its folder and code first (registerBandSong)
    bool newSong = false;
    QString title;               // song title (title frame when the score's title is empty or "Untitled score")
    QString suggestedCode;       // a four-letter code no other song uses
};

//! Opening a .mscz (or any file that isn't a .starscore): the instruments, with StarScore's guess for each one's section
struct StarScoreImportPart
{
    QString partId;
    QString name;
    QString instrumentId;
    QString suggestedSection;    // section template key, empty = not in a section
    int staves = 1;
};
struct StarScoreImportPlan
{
    std::vector<StarScoreImportPart> parts;
    QStringList suggestedArrangements;   // arrangement template keys
    QString summary;                     // e.g. "Looks like 3-Horn Standard: Lead Sheet, 3-Horn Section, Rhythm Section (no congas)"
};

//! Audit mode: one thing to look at in the horn parts (or a structural problem in any part)
struct StarScoreAuditIssue
{
    QString key;                 // stable id, used to mark it intentional
    QString check;               // "any-keys", "reference", "melody", "structure", "range", "crossing", "doubling", "dynamics"
    int severity = 1;            // 2 = likely error, 1 = worth a look, 0 = minor
    int bar = 0;                 // 1-based, first bar
    int endBar = 0;              // last bar (same as bar for one bar)
    QString partId;
    QString otherPartId;         // the part it was compared with, if any
    QStringList sectionIds;      // sections holding partId
    QString title;               // e.g. "Differs from the reference"
    QString partLabel;           // e.g. "Alto Saxophone — 3-Horn Section"
    QString message;             // e.g. "Beat 3: E♭ here, D in Trumpet A (6-Horn Section)"
    bool intentional = false;
};

struct StarScoreAuditArrangementState
{
    QString id;
    QString name;
    int openIssues = 0;          // severity ≥ 1, not intentional
    int likelyErrors = 0;        // severity 2, not intentional
    bool audited = false;
    bool changedSinceAudit = false;
    QString auditedDate;         // yyyy-MM-dd
};

//! Listen-through: one horn section at one rehearsal mark
struct StarScoreListenStep
{
    QString key;                 // stable id; changes when the music changes
    QString rehearsal;           // e.g. "C" ("Start" for the bars before the first rehearsal mark)
    int startBar = 1;
    int endBar = 1;
    QString sectionId;
    QString sectionName;
    bool approved = false;
};

struct StarScoreAuditReport
{
    std::vector<StarScoreAuditIssue> issues;          // bar order
    std::vector<StarScoreAuditArrangementState> arrangements;
    std::vector<StarScoreListenStep> listen;          // rehearsal order, then biggest horn section first
    QString referenceSectionId;                       // the section actually used as reference
    QStringList referenceChoiceIds;                   // horn sections that can be the reference
    QStringList referenceChoiceNames;
};

//! One arrangement of a song, as the dashboard sees it
struct StarScoreFileArrangement
{
    QString column;              // "3H", "2H", "2F" (2-Horn Flexible), "3F", "4H" … "7H"; empty = not a Starsign horn arrangement
    QString templateKey;         // "3-horn-standard", "big-band", … (empty for custom arrangements)
    QStringList sectionKeys;     // the template keys of its sections ("lead-sheet", "3-horn", "rhythm", …)
    QString name;
    int status = 0;              // StarScoreStatus: the least-finished of its sections
    QStringList unfinished;      // "Rhythm Section: In progress", … (sections not finished)
    bool audited = false;        // audited and unchanged since
    bool changedSinceAudit = false;
    QString auditedDate;
    int openIssues = 0;
};

//! One file's line in the library audit
struct StarScoreAuditFileSummary
{
    QString path;
    QString title;
    int openIssues = 0;
    int likelyErrors = 0;
    int arrangements = 0;
    int arrangementsAudited = 0;     // audited and unchanged since
    int arrangementsChanged = 0;     // audited, but changed since
    int listenSteps = 0;
    int listenApproved = 0;
    QString error;                   // couldn't be read
    std::vector<StarScoreFileArrangement> arrangementList;
    std::map<QString, int> sectionStatus;   // section template key -> status (the least finished, if several)
    QStringList tags;                // (1.29.0) the song's tags
    QVariantMap facts;               // (1.29.0) key, time signature, tempo, bars, length (starscoresongfacts.h)
};

//! One sheet of a songbook or chart: which part of a song, how it's written, and what its title frame says
struct StarScoreSongbookSheet
{
    QString kind;                // "lead" (the lead sheet), "solo" (an instrument's 1-Horn sheet; role = instrument id),
                                 // "chair" (a Flexible chair), "rhythm" (a rhythm-section player),
                                 // "part" (partId), "score" (the arrangement's score)
    QString sectionKey;          // chair: "2-horn-any" / "3-horn-any"; score: the arrangement's template key
    int chair = 0;               // chair: 1 = top line …
    QString role;                // rhythm: "keys", "guitar", "bass"
    QString partId;              // part
    bool transpose = false;      // rewrite for another instrument's key and clef
    int transposeDiatonic = 0;   // sounding relative to written (B♭ = -1/-2)
    int transposeChromatic = 0;
    int clef = 0;                // 0 treble, 1 bass, 2 alto
    QString left;                // title frame, top left (the instrument)
    QString right;               // top right (e.g. "Trio · Middle line")
    QString pdfPath;             // where to write it
    QString error;               // after rendering: why it failed
    int pages = 0;               // after rendering
};

struct StarScorePartInfo
{
    QString partId;
    QString name;
    bool visible = true;
    QStringList sectionIds;
    QString instrumentId;        // its main instrument ("alto-saxophone")
};

//! StarScore features for the current score. The data lives in the score itself
//! (meta tag "starscore"), so a .starscore file is a normal MuseScore zip:
//! rename it to .mscz and MuseScore Studio opens it.
class IStarScoreService : MODULE_CONTEXT_INTERFACE
{
    INTERFACE_ID(IStarScoreService)

public:
    virtual ~IStarScoreService() = default;

    virtual bool hasScore() const = 0;
    virtual bool isStarScoreFile() const = 0;

    virtual std::vector<StarScoreSection> sections() const = 0;
    virtual std::vector<StarScoreArrangement> arrangements() const = 0;
    virtual QString activeArrangementId() const = 0;     // empty when the sections showing match no arrangement
    virtual StarScoreStatus arrangementStatus(const QString& arrangementId) const = 0;  // least-finished section
    virtual muse::async::Notification changed() const = 0;
    //! The open song's to-do list: each part of the work in priority order, with how far along it is
    virtual std::vector<StarScoreTodoItem> todoList() const = 0;

    virtual std::vector<StarScorePartInfo> parts() const = 0;

    // --- showing / hiding (one undo step each) ---
    virtual void showArrangement(const QString& arrangementId) = 0;
    virtual void setSectionOn(const QString& sectionId, bool on) = 0;
    virtual void soloSection(const QString& sectionId) = 0;
    virtual void setAllSectionsOn(bool on) = 0;

    //! StarScore Deco: on = the main score uses the StarScore Deco music font
    virtual bool decoOn() const = 0;
    //! Switches the main score and every part book to StarScore Deco, remembering their fonts; switching back
    //! restores exactly what each had
    virtual void toggleDeco() = 0;

    // --- templates ---
    virtual std::vector<StarScoreSectionTemplate> sectionTemplates() const = 0;
    virtual std::vector<StarScoreArrangementTemplate> arrangementTemplates() const = 0;

    //! Create a brand-new score holding the template arrangement (3-Horn Standard by default) and make it current.
    virtual muse::Ret newStarScore(const StarScoreNewOptions& options) = 0;

    // --- Solo Transcriptions (1.24.0): their own .starscore files in Projects and Sheets/8 Solo Transcriptions, with
    // twelve part scores of the one solo part, each in another key; the score's notes and formatting show in all
    // twelve, fingerings stay where they're written
    //! Makes the solo's score and its twelve key part scores, and saves it in its folder
    virtual muse::Ret newSoloTranscription(const StarScoreSoloTranscriptionOptions& options) = 0;
    //! "Projects and Sheets/8 Solo Transcriptions" ("" when Projects and Sheets isn't found)
    virtual QString soloTranscriptionsFolder() const = 0;
    //! Whether the open score is a Solo Transcription
    virtual bool isSoloTranscription() const = 0;
    //! The open Solo Transcription's details: song, player, band, recording, link, instrument, tiedSongCode
    virtual QJsonObject soloTranscriptionInfo() const = 0;
    //! The songs a solo can be tied to: (code, title, path) from Projects and Sheets' 1 Starsign
    virtual std::vector<std::tuple<QString, QString, QString> > soloTiableSongs() const = 0;
    //! The Solo Transcription files tied to a song (by its code): their paths, newest first
    virtual QStringList soloTranscriptionsTiedTo(const QString& songCode) const = 0;
    //! Writes the 24 sheets (twelve keys, concert and for the soloist's instrument), notes coloured by pitch, into
    //! the solo's Sheets folder. Returns what it wrote.
    virtual muse::RetVal<QString> exportSoloSheets() = 0;
    //! The open score (one instrument: an old solo kept in a song) copied into a new Solo Transcription file
    virtual muse::Ret convertToSoloTranscription(const StarScoreSoloTranscriptionOptions& options) = 0;
    //! (1.25.0) The copyright line a solo transcription gets unless another is typed: "Transcription © <year> Joel
    //! McCullough. <Song> as played by <Player> (<Band>), from <Recording>."
    virtual QString soloAutoCopyright(const StarScoreSoloTranscriptionOptions& options) const = 0;
    //! The open solo's keys for the StarScore bar's Keys menu: "mode" and "keys" [{ index, title, fifths, otherFifths,
    //! otherTitle }] (otherFifths 99 when the key has only one spelling)
    virtual QJsonObject soloKeyMenuInfo() const = 0;
    //! Named as major or minor keys ("D♭ major" / "B♭ minor"): the part scores, sheets and Home's list follow
    virtual void setSoloMode(const QString& mode) = 0;
    //! A key shown in its other spelling (C♯ major instead of D♭ major): its key signature, notes and chord symbols
    virtual void setSoloKeySpelling(int keyIndex, int fifths) = 0;
    //! (1.25.0) The solo transcriptions whose sheets have been exported, for Home's learning list: each with "id"
    //! (its file, relative to 8 Solo Transcriptions), "path", "player", "song", "instrument", "exported" (date) and
    //! "keys" [{ "name", "short", "state": "" | "learned" | "memorized" }], the original key first
    virtual QJsonArray soloLearningList() const = 0;
    //! A key of a solo marked as learned or memorized ("" = not yet); kept in 8 Solo Transcriptions/.solo-progress.json
    virtual muse::Ret setSoloKeyState(const QString& id, int keyIndex, const QString& state) = 0;
    virtual muse::async::Notification soloLearningChanged() const = 0;
    //! A score's recordings, stems, video and Transcribe! files, any .starscore, song or solo. (1.26.0) Those stored
    //! inside the file: [{ "id", "name", "kind": "full" | "piano" | "nopiano" | "video" | "transcribe" | "audio",
    //! "inside": true, "path" (the open song's working copy; "" for a file that isn't open), "scorePath" }]; then any
    //! still in the 1.25.0 "Audio" folder beside it: [{ "name", "path", "kind": "audio" | "transcribe", "inside": false }]
    virtual QJsonArray scoreAudioFiles(const QString& scorePath) const = 0;
    //! Asks for files (and, for audio, what each one is) and stores them inside the .starscore (1.26.0; a Transcribe!
    //! file's recording too). The open song gets them now and keeps them when saved; a song that isn't open (Home) is
    //! written at once. Returns the new media's id ("" when cancelled).
    virtual muse::RetVal<QString> addScoreAudio(const QString& scorePath) = 0;
    //! Asks first, then takes the media (by id) out of the open song; a copy goes into the Version History folder
    //! beside the score ("<date> Removed audio"). A file still in the Audio folder (by path) moves there.
    virtual muse::Ret removeScoreAudio(const QString& idOrPath) = 0;
    //! (1.26.0) Opens a score's media in the Mac's own app (a Transcribe! file in Transcribe!): the open song's working
    //! copy, or, for a song that isn't open, a copy unpacked for the moment (a Transcribe! file opens the song first,
    //! so what's changed in Transcribe! is kept when the song is saved)
    virtual muse::Ret openScoreAudio(const QString& scorePath, const QString& idOrPath) = 0;
    //! (1.26.0) Asks again what a recording in the open song is (Full mix, Piano only, Everything but piano, its own name)
    virtual muse::Ret relabelScoreAudio(const QString& mediaId) = 0;
    //! (1.26.0) A copy of the open song's media saved where Joel picks
    virtual muse::Ret saveScoreAudioCopy(const QString& mediaId) = 0;
    //! (1.42.0, Joel 1 Dec 2026: "Very very often, I create voice memos that are ideas for a certain song … drop my voice
    //! memo ideas into starscore project … automatically name these voice memos when i import them") The Mac's Voice
    //! Memos recordings, newest first: [{ "id", "title", "path", "recorded" (ISO), "when", "seconds", "length",
    //! "available" (the file is on this Mac, not only in iCloud), "filedIn" (the song it was added to, or ""),
    //! "inThisSong" }]. error gets why they can't be read ("permission": macOS needs Full Disk Access for StarScore).
    virtual QJsonArray voiceMemos(QString* error) const = 0;
    //! (1.42.0) Adds ideas to the open song, each named "Idea N · Dec 1" (N counting on from the song's ideas, the date
    //! it was recorded), no questions asked: [{ "path", "title", "recorded", "seconds", "id" }] (voice memos) or plain
    //! file paths. Returns the new ideas' ids.
    virtual muse::RetVal<QStringList> addIdeas(const QVariantList& items) = 0;
    //! (1.42.0) Gives the open song's media (an idea) a new name
    virtual muse::Ret renameMedia(const QString& mediaId, const QString& name) = 0;
    //! (1.26.0) The open song's media
    virtual std::vector<StarScoreMedia> media() const = 0;
    virtual QString mediaPath(const QString& mediaId) const = 0;
    //! New StarScore dialog: the instruments the woodwind doubler can play (Soprano Sax … Flute), in menu order
    virtual std::vector<StarScoreHornChoice> doublerChoices() const = 0;
    //! New StarScore dialog: the low horns the 7-Horn section's 7th chair can be (Bass Trombone first), in menu order
    virtual std::vector<StarScoreHornChoice> lowHornChoices() const = 0;
    //! The band's woodwind doubler, from the roster in Sheets and Demos (6 Inbox/.organizer/roster.json): the current
    //! horn player whose 3-horn chair is the alto sax, else one who lists both Alto Sax and Soprano Sax. "" when the
    //! roster has none or can't be read. Names live in the roster only, never in the program.
    virtual QString rosterDoublerName() const = 0;
    //! What the woodwind doubler plays in the song's 3- to 7-Horn sections (the first one found, 3-Horn first): the
    //! instrument the section has beyond its template's. Empty when the song has none of those sections, or the
    //! doubler plays his chair's own instrument in them (alto in 3-5, soprano in 6-7): the new section's default then.
    //! forHorns: the size of the section being made. A 3- to 5-Horn one is never given the Tenor Sax a 6- or 7-Horn
    //! doubler plays as Tenor Sax 2: with two saxes, alto and tenor cover more range than two tenors (Joel, 13 Oct 2026).
    virtual QString songDoublerInstrumentId(int forHorns = 0) const = 0;

    // --- sections ---
    //! Add the template's instruments (empty, following the score's bars and structure) as a new section.
    //! doublerInstrumentId / lowHornInstrumentId as in StarScoreNewOptions (empty = the template's instruments).
    virtual muse::RetVal<QString> createSectionFromTemplate(const QString& templateKey, const QString& doublerInstrumentId = {},
                                                            const QString& lowHornInstrumentId = {}) = 0;
    virtual muse::RetVal<QString> createSection(const QString& templateKey, const QString& name,
                                                const std::vector<StarScoreInstrument>& instruments) = 0;
    virtual muse::RetVal<QString> createSectionFromParts(const QString& name, const QStringList& partIds) = 0;
    virtual void setSectionStatus(const QString& sectionId, StarScoreStatus status) = 0;
    virtual void setSectionAutoStatus(const QString& sectionId) = 0;
    //! Completion tag of each part (instrument); parts without a tag are missing from the map
    virtual std::map<QString, StarScoreStatus> partStatuses() const = 0;
    //! A brass part's mutes (Joel, 13 Oct 2026): printed under the instrument name top left of its sheets ("with
    //! Harmon Mute", "and Cup Mute"). Copied with the part to the same instrument in another arrangement.
    virtual QStringList partMutes(const QString& partId) const = 0;
    virtual void setPartMutes(const QString& partId, const QStringList& mutes) = 0;
    //! Flugelhorn part on/off (Joel, 14 Oct 2026) for the trumpet part open (or a Flexible chair): its sheets say
    //! "Flugelhorn" top left; the file names still say Trumpet. Returns what to tell Joel.
    virtual QString togglePartFlugelhorn() = 0;
    virtual void setPartStatus(const QString& partId, int status) = 0;   // -1 = no tag
    //! Offers to make the stand-in versions the section's main parts don't have yet (see versionMains).
    virtual void makeBassHornVersions(const QString& sectionId) = 0;
    //! The parts of a section that get stand-in versions, each with the band's name for it: in a 7-Horn section its
    //! main low horn (the part on one of the eight low horns — Bass Trombone, Bari Sax, Bass Sax, Bassoon, Bass
    //! Clarinet, Contrabass Clarinet, Contrabassoon, Tuba — that isn't itself a stand-in; its versions are the other
    //! seven), and in any horn section a Piccolo (its version is a Flute with the same written notes).
    virtual std::vector<std::pair<QString, QString> > versionMains(const QString& sectionId) const = 0;
    //! The main low horn of a 7-Horn section (see versionMains): its part id and the band's name for it; empty when
    //! the section has none
    virtual std::pair<QString, QString> mainLowHorn(const QString& sectionId) const = 0;
    //! A Flexible section's sheets, chair by chair, in the export's order
    virtual std::vector<StarScoreFlexibleSheet> flexibleSheets(const QString& sectionId) const = 0;
    //! Makes one of a Flexible section's sheets into a part of its own, to edit by hand: the chair's music on that
    //! instrument (hidden in the score, with its own part score, opened), printed as it is from then on. Opens the
    //! part score when the sheet already has one. Returns the part id.
    virtual muse::RetVal<QString> makeFlexibleSheetPart(const QString& sectionId, const QString& sheetName) = 0;
    //! How every Flexible section's chairs are shown while writing (one setting for all scores, the status bar's
    //! "Show Flexible horns as"): StarScoreFlexibleView. The chairs keep their Flexible ranges, and the exported sheets
    //! are the same whatever the view. Setting it shows the current score's chairs that way at once.
    //! Where a running export is; the export lets the windows repaint (not take clicks) between its steps
    virtual StarScoreExportProgress exportProgress() const = 0;
    //! "Update all sheets" (Joel, 6 Oct 2026): the songs in the library whose sheets were made before the current sheet
    //! format and have sheets exported while Finished
    virtual std::vector<StarScoreOutdatedSong> outdatedSongs() const = 0;
    //! The open song: its sheets that were exported while Finished and are still Finished, made again; the ones that
    //! come out differently are written (the old file to Version History) with their version's last number raised;
    //! the others are left as they are. Then the song's record is marked up to date. Returns a one-line summary.
    virtual muse::RetVal<QString> updateCurrentSongSheets() = 0;
    //! The open song rewritten from double time into standard time (see starscoredoubletime.cpp); one undo step
    virtual muse::RetVal<QString> convertFromDoubleTime() = 0;
    //! Makes an older song standard: standard sections, arrangements and part scores (with apply false, only lists what
    //! it would change). Lines starting with "??" are left as they are.
    virtual QStringList standardizeSong(bool apply) = 0;
    //! Opens each song in turn, updates it (updateCurrentSongSheets), saves it, goes on to the next
    virtual void startUpdateAllSheets(const QStringList& paths) = 0;
    //! The same run, but each song gets its part styles applied (Format › Part Styles › Apply to open score now) and is
    //! saved (Joel, 6 Oct 2026: every song at once); status and stopping as for updating
    virtual void startApplyStylesToAll(const QStringList& paths) = 0;
    virtual void cancelUpdateAllSheets() = 0;
    virtual StarScoreUpdateAllStatus updateAllStatus() const = 0;
    virtual void endExportProgress() = 0;
    virtual int flexibleViewMode() const = 0;
    virtual void setFlexibleViewMode(int mode) = 0;
    //! Whether the current score has a Flexible section (the status bar shows the setting only then)
    virtual bool hasFlexibleSections() const = 0;
    //! "Section scores visible": whether the arrangements' own scores ("4-Horn Arrangement") are open as tabs while
    //! all their sections show (on), or kept closed (off, the default: the exported Scores are made on their own).
    //! One setting for every score. Showing a section always opens its instruments' part scores.
    virtual bool sectionScoresShown() const = 0;
    virtual void setSectionScoresShown(bool shown) = 0;
    //! "Percussion score visible": whether the Rhythm Section's percussion part score (Congas…) is open as a tab
    //! (off by default: it's closed and not opened with its section). One setting for every score.
    virtual bool percussionScoreShown() const = 0;
    virtual void setPercussionScoreShown(bool shown) = 0;
    //! A part score's status (for its tab): the least-finished of its parts' tags, a part without a tag
    //! counting as Empty; -1 when none of its parts has a tag, or for the main score
    virtual int partScoreStatus(const mu::engraving::Score* score) const = 0;
    //! Tag every part in a part score
    virtual void setPartScoreStatus(const mu::engraving::Score* score, int status) = 0;
    //! The part score made again from the main score, as the Parts dialog's Reset does (after asking), then given
    //! StarScore's style, title and mutes again (Joel, 21 Oct 2026: the Parts dialog is hidden in StarScore)
    virtual void resetPartScore(const mu::engraving::Score* score) = 0;
    //! Whether the part score has lyrics (for the tab menu's Respace lyrics)
    virtual bool partScoreHasLyrics(const mu::engraving::Score* score) const = 0;
    //! The lyrics given room, without a reset: a word space between syllables, then their bars widened and systems
    //! split where they're still squeezed (Joel, 21 Oct 2026). Tells what changed.
    virtual void respaceLyrics(const mu::engraving::Score* score) = 0;
    //! which: "drums", "percussion" or "keys"
    virtual void setSectionSkipSheet(const QString& sectionId, const QString& which, bool skip) = 0;
    virtual void renameSection(const QString& sectionId, const QString& name) = 0;
    virtual void setSectionParts(const QString& sectionId, const QStringList& partIds) = 0;
    virtual void moveSection(const QString& sectionId, int newIndex) = 0;
    //! With deleteInstruments, also deletes the section's instruments that no other section uses.
    virtual void removeSection(const QString& sectionId, bool deleteInstruments) = 0;

    // --- arrangements ---
    //! Uses sections that already exist (matched by template key, e.g. an existing "Rhythm Section"),
    //! creates only the missing ones, then shows the new arrangement. doublerInstrumentId / lowHornInstrumentId as
    //! in StarScoreNewOptions, for the horn section when it has to be made.
    virtual muse::RetVal<QString> createArrangementFromTemplate(const QString& templateKey, const QString& doublerInstrumentId = {},
                                                                const QString& lowHornInstrumentId = {}) = 0;
    virtual muse::RetVal<QString> createArrangement(const QString& name, const QStringList& sectionIds) = 0;
    virtual void renameArrangement(const QString& arrangementId, const QString& name) = 0;
    virtual void setArrangementSections(const QString& arrangementId, const QStringList& sectionIds) = 0;
    virtual void moveArrangement(const QString& arrangementId, int newIndex) = 0;
    virtual void removeArrangement(const QString& arrangementId) = 0;

    //! Build sections from the score's existing part books ("3-Horn Arrangement", "Lead Sheet", …)
    //! and instrument types (rhythm section), plus a matching arrangement for each horn size.
    //! Returns how many sections were added.
    virtual int detectSections() = 0;

    // --- styles ---
    //! Style applied first to the main score and every part book (empty = none)
    virtual QString defaultStylePath() const = 0;
    virtual void setDefaultStylePath(const QString& path) = 0;
    virtual std::vector<StarScoreStyleRule> styleRules() const = 0;
    virtual void setStyleRules(const std::vector<StarScoreStyleRule>& rules) = 0;
    //! Apply the default style and matching rules. With partIds, only part books for those parts
    //! (and not the main score). Returns how many scores were restyled.
    virtual int applyStyles(const QStringList& partIds = {}) = 0;

    // --- solo transcriptions ---
    virtual std::vector<StarScoreSolo> solos() const = 0;
    virtual QString currentSoloId() const = 0;          // empty when the main score is showing
    virtual bool canAddSolos() const = 0;               // the main score is a saved .starscore
    virtual bool isSoloProject(const INotationProject* project) const = 0;
    virtual bool hasUnsavedSolos() const = 0;
    virtual muse::io::path_t mainProjectPath() const = 0;
    virtual muse::RetVal<StarScoreSoloPlan> planSolo(const muse::io::path_t& soloFile, int startBar, int endBar) const = 0;
    virtual muse::RetVal<QString> addSolo(const muse::io::path_t& soloFile, const QString& name, int startBar, int endBar) = 0;
    virtual muse::Ret showSolo(const QString& soloId) = 0;
    virtual muse::Ret showMainScore() = 0;
    //! Re-copy the band's music (repeats written out) into the solo view
    virtual muse::Ret refreshSoloBand(const QString& soloId) = 0;
    virtual void renameSolo(const QString& soloId, const QString& name) = 0;
    virtual void removeSolo(const QString& soloId) = 0;
    virtual muse::Ret exportSolo(const QString& soloId, const muse::io::path_t& msczPath) = 0;

    // --- reference PDFs (kept inside the .starscore; saved with it) ---
    virtual std::vector<StarScoreReference> references() const = 0;
    virtual muse::RetVal<QString> addReference(const muse::io::path_t& pdfFile) = 0;
    //! Name of a reference PDF in this score with exactly the same contents as pdfFile, or empty
    virtual QString identicalReferenceName(const muse::io::path_t& pdfFile) const = 0;
    virtual void removeReference(const QString& referenceId) = 0;
    virtual muse::io::path_t referencePath(const QString& referenceId) const = 0;   // working copy on disk
    //! The reference shown in the Reference PDF panel beside the score
    virtual QString currentReferenceId() const = 0;
    virtual void setCurrentReferenceId(const QString& referenceId) = 0;
    virtual int referencePageCount(const QString& referenceId) const = 0;          // 0 when it can't be read
    virtual void setReferenceInvert(const QString& referenceId, bool invert) = 0;
    virtual void renameReference(const QString& referenceId, const QString& name) = 0;
    virtual void setReferenceInstrument(const QString& referenceId, const QString& instrument) = 0;
    virtual void moveReference(const QString& referenceId, int newIndex) = 0;
    //! Instrument names in this score, for tagging reference PDFs
    virtual QStringList referenceInstrumentChoices() const = 0;
    //! One page (0-based) drawn at widthPx wide; the PNG's path, or empty on failure
    virtual QString referencePageImage(const QString& referenceId, int page, int widthPx) const = 0;
    //! Where that page's PNG is kept (drawn or not yet): the width rounded up to a step of 100 px
    virtual QString referencePageCachePath(const QString& referenceId, int page, int widthPx) const = 0;
    //! Save changed solos and the main score (used when Save is pressed while a solo is showing)
    virtual muse::Ret saveAll() = 0;

    // --- the organizer (keeps Sheets and Demos and Projects and Sheets in order after exports)
    //! What the last "Export to Sheets and Demos" did, for the organizer run that follows it (taken once)
    virtual std::optional<starscore::org::ExportInfo> takeLastExport() = 0;
    //! "Projects and Sheets": saved choice, or the usual Google Drive location if it exists
    virtual QString projectsFolder() const = 0;
    virtual void setProjectsFolder(const QString& path) = 0;
    //! This song's code in Sheets and Demos (codes.json, else the file name's "CODE - "), "" when unknown
    virtual QString songCode() const = 0;
    //! This song's recordings, kept in the .starscore (a copy of its part of recordings.json)
    virtual QJsonObject songRecordings() const = 0;
    virtual void setSongRecordings(const QJsonObject& recordings) = 0;
    //! For a cover in Sheets and Demos (category 2 or 3) with nothing in its Recordings window (no live takes, albums,
    //! sessions or original): the warning the export window shows. "" otherwise, or when recordings.json can't be read.
    virtual QString coverRecordingsWarning() const = 0;

    // --- the song's place in Projects and Sheets (Joel, 19 Oct 2026) ---
    //! "original", "cover" or "vocal" from the folder the song is in ("" when it isn't in a Starsign song folder)
    virtual QString songKind() const = 0;
    //! The Starsign song folder it's in ("1 Starsign/1 Originals/2 In Progress"; "" when it isn't in one)
    virtual QString songGroup() const = 0;
    //! The song's tune folder moved to another Starsign song folder (starsignSongGroups()); the open file follows.
    //! Returns what happened, for a message.
    virtual muse::RetVal<QString> moveSongTo(const QString& groupRel) = 0;
    //! The open song's file or one of its folders was moved by the organizer (full paths): the song is saved at the new place from now on
    virtual void followMovedSong(const std::vector<std::pair<QString, QString> >& moves) = 0;
    //! A new Starsign score saved at once into Projects and Sheets: a code (as the organizer gives one), its tune
    //! folder in 1 Starsign (originals in Sketches, covers and vocal covers in In Progress), "CODE - Title.starscore",
    //! the code recorded in codes_proj.json. kind: "original", "cover", "vocal". Returns the file's path.
    virtual muse::RetVal<QString> fileNewSong(const QString& kind) = 0;

    // --- vocal covers (Joel, 19 Oct 2026) ---
    //! The song has a Voice section (vocal covers only; template "voice")
    virtual bool hasVoiceSection() const = 0;
    //! Part scores that can get the Voice above them ("Bass Guitar" -> "Bass Guitar + Voice"): single-part part
    //! scores and rhythm books, not those that have it already, the Voice's own or the arrangements' scores
    virtual QStringList voicePartScoreChoices() const = 0;
    //! "Add Voice to a part…": a part score "<name> + Voice" with the Voice (small staff) above the part score's
    //! instruments, formatted like that part score (style, breaks, system locks, text positions, bar widths). It
    //! takes that part score's formatting again at every export. Returns the new part score's name.
    virtual muse::RetVal<QString> addVoiceToPartScore(const QString& partScoreName) = 0;

    // --- export to the band's "Sheets and Demos" folder ---
    virtual QString bandFolder() const = 0;          // saved choice, or the usual Google Drive location if it exists
    virtual void setBandFolder(const QString& path) = 0;
    virtual muse::RetVal<StarScoreBandExportPlan> planBandExport() const = 0;
    //! Add a new song to Sheets and Demos: make its folder ("1 Title", "2 Title", "3 Title" or
    //! "4 Works In Progress/Title") with Demos and Version History inside, record its code in
    //! 6 Inbox/.organizer/codes.json, and give the score this title if it had none. category is 1–4.
    virtual muse::Ret registerBandSong(const QString& title, int category, const QString& code) = 0;

    //! "Export as MuseScore files": each arrangement as its own .mscz in folder, named "CODE - <arrangement>.mscz"
    //! (or "<title> - <arrangement>.mscz" when the song has no code). Returns a summary.
    virtual muse::RetVal<QString> exportArrangementsAsMscz(const QString& folder) = 0;
    //! Write every PDF in the plan, moving any file it replaces to "Version History/<date> Superseded/".
    //! Returns a summary.
    //! Exports the planned sheets whose relative paths are in onlyPaths (all of them when onlyPaths is empty)
    virtual muse::RetVal<QString> exportToBandFolder(const QStringList& onlyPaths) = 0;
    //! Audio demos (Export to Sheets and Demos › "Export Audio Demos"): one 48 kHz 24-bit WAV per Standard 2- to 7-Horn,
    //! Big Band, Orchestra and Marching Band arrangement the song has, in the song's Demos folder as
    //! "CODE - <N>-Horn Arrangement Demo.wav" (an older one of the same name is deleted, not archived). Each plays the
    //! arrangement's sections except the Lead Sheet; stand-in versions (a 7th horn's Bari Sax…, a piccolo's flute)
    //! and every chord-symbol track except on keys and guitar are muted. Flexible arrangements get none.
    virtual muse::RetVal<QString> exportAudioDemos() = 0;
    //! (1.39.0, Mac) The score in view, as it plays now, as an AAC recording sent to Voice Memos
    virtual void exportToVoiceMemos() = 0;
    //! The ticked sheets again from a copy of the song at half and/or twice its note lengths, into "Half-Time" and
    //! "Double-Time" subfolders of each part folder (after the standard export)
    virtual muse::RetVal<QString> exportTimeVariants(const QStringList& onlyPaths, bool halfTime, bool doubleTime) = 0;

    // --- Version number ("Version 4.0.1" in the copyright text, printed at the bottom of every page)
    //! (1.28.0) the open song's folder in Sheets and Demos ("" when it has none yet), without planning an export
    virtual QString bandSongFolderPath() const = 0;
    //! (1.28.0) the song's title: the score's, or the title frame's when that is empty or "Untitled score"
    virtual QString songTitle() const = 0;
    //! (1.28.1) the Song page's notes about the song, kept in the file (setting them marks the song unsaved)
    virtual QString songNotes() const = 0;
    virtual void setSongNotes(const QString& notes) = 0;
    //! (1.29.0) the song's tags, kept in the file (setting them marks the song unsaved)
    virtual QStringList songTags() const = 0;
    virtual void setSongTags(const QStringList& tags) = 0;
    //! (1.29.0) the open song's key, time signature, tempo, bars and length (starscoresongfacts.h, as a map)
    virtual QVariantMap songFacts() const = 0;
    //! (1.30.0) the chart editor: the song's iReal Pro chart as the export makes it ({possible, why, title, key, style,
    //! generated: lines of 16 cells, edited: Joel's lines kept in the file (empty: none), stale: the chords changed since})
    virtual QVariantMap irealChart() const = 0;
    //! keeps Joel's edited chart in the file (the export writes it instead of making one); empty: back to the chart
    //! made from the chords. Marks the song unsaved.
    virtual void setIRealEdit(const QStringList& lines) = 0;
    //! the iReal Pro page (links to import) for these lines, as the export would write it
    virtual QString irealChartPage(const QStringList& lines) const = 0;
    virtual QString scoreVersion() const = 0;                 // from the score, or the starting version for this song
    //! Which number to raise for the next export, from the bar-by-bar signatures kept at the last export of each
    //! sheet. Major: the song's form changed (bar count, rehearsal marks, key or time signatures), the lead sheet
    //! changed in a quarter or more of its bars, or a sheet that was exported is gone. Minor: notes, chord symbols,
    //! dynamics or slurs changed in some bars, or a sheet is new. Patch: nothing in the music changed (layout, text
    //! and style fixes). Keep (0): the song has never been exported, or the plan can't be made.
    virtual StarScoreVersionSuggestion suggestVersionBump(const StarScoreBandExportPlan& plan) const = 0;
    virtual void setScoreVersion(const QString& version) = 0; // main score and every part book

    // --- Copyright year (Joel, 22 Oct 2026): the year in an original's copyright line; 0 for a cover (none printed)
    virtual int copyrightYear() const = 0;
    virtual void setCopyrightYear(int year) = 0;      // kept in the song, the line remade in every score

    // --- Each arrangement's own score
    virtual void syncArrangementScores() = 0;                 // create / update / rename them to match the arrangements
    //! The rhythm section's keyboard instruments in one part score named "Keys" (a bass synth too when the section
    //! has another bass): the first one's part score gets the others. What was done, for a message.
    virtual QString makeKeysPart() = 0;
    virtual void openArrangementScore(const QString& arrangementId) = 0;

    // --- Compare parts on the same instrument across sections
    //! referenceByInstrument: instrument name (StarScoreComparison::instrument) -> part id to compare the others with (first part when missing)
    virtual std::vector<StarScoreComparison> compareParts(const std::map<QString, QString>& referenceByInstrument) const = 0;
    virtual void selectBar(const QString& partId, int bar) = 0;   // bar is 1-based

    // --- Minor-major seventh symbol (triangle with a bar) per part: on by default for Starsign parts,
    // off for big band, orchestra and marching band parts; can be switched for the part or score being viewed
    virtual bool minMajSymbolInCurrentScore() const = 0;
    virtual void setMinMajSymbolInCurrentScore(bool on) = 0;

    // --- Check the order of the voices within each horn / wind / string section
    virtual std::vector<StarScoreVoiceSection> checkVoiceOrder() const = 0;

    //! Sheets the user un-ticked the last time this song was exported (remembered per song code)
    virtual QStringList bandExportUnticked(const QString& code) const = 0;
    virtual void setBandExportUnticked(const QString& code, const QStringList& paths) = 0;

    // --- Importing a MuseScore file: pick its sections and arrangements, optionally standardize it
    //! The current file isn't a .starscore and has no StarScore sections yet
    virtual bool needsImport() const = 0;
    virtual StarScoreImportPlan planImport() const = 0;
    //! sectionByPart: part id -> section template key ("" = none). Standardize: rename the lead to "Lead", hide its
    //! bass staff, name the other instruments as in the templates, add missing hidden instruments (e.g. Congas),
    //! add part books for every instrument, then apply the default style.
    virtual muse::Ret applyImport(const std::map<QString, QString>& sectionByPart, const QStringList& arrangementKeys,
                                  bool standardize) = 0;
    //! From now on "Save" asks for a new .starscore next to the imported file instead of overwriting it
    virtual void saveAsNewStarScore() = 0;

    // --- The StarScore panel above the score can be hidden (View › StarScore panel); remembered app-wide
    virtual bool isPanelVisible() const = 0;
    virtual void setPanelVisible(bool visible) = 0;
    virtual muse::async::Notification panelVisibleChanged() const = 0;

    // --- Progress colors (View › Progress colors): measures on a staff marked finished (green), needs review
    // (orange) or unfinished (red). Drawn only on screen, never in exports; hiding them keeps the marks.
    virtual bool progressColorsShown() const = 0;
    virtual void setProgressColorsShown(bool shown) = 0;
    virtual muse::async::Notification progressColorsShownChanged() const = 0;
    //! Marks the selected measures: 'g' finished, 'o' needs review, 'r' unfinished, 0 clears. Returns a problem to
    //! show, or nothing.
    virtual QString markProgress(char code) = 0;

    // --- Player annotations (Add › Player annotations): a band member's own notes on a sheet, kept only in that part
    // score and marked as theirs. Export to Sheets and Demos leaves them off the sheet and prints one more copy per
    // player with only their notes, into the song's "Annotated Sheets" folder.
    //! What the Player annotation dialog works on: the selection in the part score on screen
    virtual StarScoreAnnotationTarget annotationTarget() const = 0;
    //! The brass part open (its part score, or the part of the selection in the full score) for the Mutes dialog
    virtual StarScoreMuteTarget muteTarget() const = 0;
    //! (1.38.0) The next Mutes dialog is for this part (not the part open or selected)
    virtual void setNextMuteTarget(const QString& partId) = 0;
    //! A staff text with these words at the selected note or rest, as the player's annotation. Returns a problem
    //! to show, or nothing.
    virtual QString addPlayerAnnotation(const QString& player, const QString& text) = 0;
    //! The selected markings become the player's annotations (taken out of the full score and other part scores
    //! when they are there too). Returns a problem to show, or nothing.
    virtual QString markPlayerAnnotations(const QString& player) = 0;
    //! The selected annotations become ordinary markings of the sheet again. Returns a message to show, or nothing.
    virtual QString unmarkPlayerAnnotations() = 0;

    //! After a horn section was made (sectionIdsBefore: the sections before): when the song has a horn section with
    //! one horn more or fewer, asks whether to copy the parts on the same instruments into the new one (music, part
    //! score formatting and text positions; marked Sketch). Asks after the current dialog has closed.
    virtual void offerMatchingHornParts(const QStringList& sectionIdsBefore) = 0;
    //! Puts a part on another instrument (Joel, 16 Oct 2026: a 4-Horn 2-Trumpet made with the doubler on Clarinet
    //! instead of Alto Sax): the same music at the same sounding pitch, written for the new instrument; the part and
    //! its part score named after it; mutes and the flugelhorn mark only where they still fit. Undoable.
    virtual muse::Ret changePartInstrument(const QString& partId, const QString& instrumentId) = 0;
    //! (1.34.0, Joel 15 Nov 2026: "create an 'alternative instrument' for any horn sheet", e.g. the 3H Soprano Sax part
    //! on Alto Sax) A copy of a Standard horn section's part on another horn: a stand-in for that part in the section,
    //! named "3H: Alto Sax (Soprano Sax part)", with its own part score and sheet. When one on that horn exists, its part
    //! score opens instead. Returns what to tell Joel.
    virtual muse::RetVal<QString> makeAlternativeInstrument(const QString& partId, const QString& instrumentId) = 0;

    //! Save a .mscz holding only the instruments and part books of this arrangement's sections.
    virtual muse::Ret exportArrangement(const QString& arrangementId, const muse::io::path_t& msczPath) = 0;

    // --- Audit mode (the audit data is saved in the .starscore)
    virtual StarScoreAuditReport audit() const = 0;
    virtual void setAuditReferenceSection(const QString& sectionId) = 0;   // empty = automatic
    virtual void setAuditIntentional(const QString& issueKey, bool intentional) = 0;
    virtual void setArrangementAudited(const QString& arrangementId, bool audited) = 0;
    virtual void setListenApproved(const QString& stepKey, bool approved) = 0;
    //! Select the issue's bars in the main score (both parts when it compares two), showing them if hidden
    virtual void showAuditIssue(const StarScoreAuditIssue& issue) = 0;
    //! Play one horn section over a rehearsal section: every other instrument is hidden (and so silent) until
    //! stopListening(); playback stops at the end of the section
    virtual void playListenStep(const StarScoreListenStep& step, bool withRhythmSection) = 0;
    virtual void stopListening() = 0;
    virtual bool isListening() const = 0;
    virtual muse::async::Notification listeningChanged() const = 0;

    // --- Library audit: every .starscore in a folder
    virtual QString auditLibraryFolder() const = 0;
    virtual void setAuditLibraryFolder(const QString& path) = 0;
    virtual QStringList auditLibraryFiles(const QString& folder) const = 0;
    //! Cached result when the file hasn't changed since it was last checked (unless force)
    virtual StarScoreAuditFileSummary auditFile(const QString& path, bool force) = 0;
    virtual std::vector<StarScoreAuditFileSummary> cachedLibraryAudit(const QString& folder) const = 0;

    // --- Songbooks: render sheets of one song (each gets its error / page count filled in)
    virtual void songbookRenderSheets(const QString& songPath, std::vector<StarScoreSongbookSheet>& sheets) = 0;
    //! The sheets of an arrangement's chart (score + every part), written into outDir
    virtual muse::RetVal<std::vector<StarScoreSongbookSheet> > songbookChartSheets(const QString& songPath,
                                                                                 const QString& arrangementTemplateKey,
                                                                                 const QString& chartTitle,
                                                                                 const QString& outDir) = 0;

    // --- Audit all songs: go through the songs one by one, each opened with the Audit panel (remembered across restarts)
    virtual void startAuditWalk(const QStringList& paths) = 0;
    virtual bool auditWalkActive() const = 0;
    virtual int auditWalkIndex() const = 0;          // 0-based
    virtual QStringList auditWalkPaths() const = 0;
    virtual void auditWalkStep(int delta) = 0;       // open the next (+1) or previous (-1) song
    virtual void stopAuditWalk() = 0;

    // --- Practice (Joel, 22 Oct 2026): a practice item's exercise (MusicXML)
    //! Its notation as images, one per page: transparent background, light notes, gold chord symbols; backing
    //! staves (bass, drums) left out. scale > 1 draws the notation bigger (the page is narrowed, so the systems reflow
    //! and still fit the same width); printableWidthPx, when given, is the width a full system takes in the images
    virtual QList<QImage> renderPracticeExercise(const QString& musicXml, int dpi, double scale = 1.0, int* printableWidthPx = nullptr) = 0;
    //! Opens it as a score (backing included) at the given tempo, to play along with
    virtual muse::Ret openPracticeExercise(const QString& musicXml, const QString& title, int tempo, bool play) = 0;
};
}
