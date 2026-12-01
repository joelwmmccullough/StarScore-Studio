/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * StarScore Studio — the Song page (see songhubmodel.h)
 */
#include "songhubmodel.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>

#include <QCoreApplication>
#include <QDebug>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QDateTime>
#include <QPointer>
#include <QThreadPool>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>
#include <QTimer>
#include <QUrl>

#include "dockwindow/idockwindow.h"
#include "engraving/dom/excerpt.h"
#include "engraving/dom/masterscore.h"
#include "project/internal/starscore/organizer/orgfiling.h"
#include "project/internal/starscore/starscorestatus.h"
#include "project/internal/starscore/starscorepdf.h"
#include "project/internal/starscore/starscoresongfacts.h"
#include "starscoresongs.h"
#include "translation.h"

using namespace mu::project;

static const char* OPEN_HERE_SETTING = "StarScore/songPage/openHere";
static const char* PRACTICE_MODE_REQUEST = "StarScore/practice/requestMode";
static int s_autotestDemo = -1;   // (the autotest's demo:<n>, waiting for the demos to be read)

SongHubModel::SongHubModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

SongHubModel::~SongHubModel()
{
    if (m_player) {
        m_player->stop();   // (a demo stops when the page closes)
    }
}

bool SongHubModel::openSongsHere()
{
    return QSettings().value(OPEN_HERE_SETTING, true).toBool();
}

bool SongHubModel::openHere() const
{
    return openSongsHere();
}

void SongHubModel::setOpenHere(bool on)
{
    if (on != openSongsHere()) {
        QSettings().setValue(OPEN_HERE_SETTING, on);
        emit changed();
    }
}

QVariantList SongHubModel::statusColors() const
{
    return starscore::statusColours();
}

void SongHubModel::load()
{
    if (!m_loaded) {
        m_loaded = true;
        if (starScore()) {
            starScore()->changed().onNotify(this, [this]() { refresh(); });
        }
        if (globalContext()) {
            globalContext()->currentProjectChanged().onNotify(this, [this]() { refresh(); });
        }
    }
    refresh();

    // (the autotest: STARSCORE_AUTOTEST_HUBDO="arr:<name>" | "part:<name>" | "solo:<n>" | "ref:<n>" | "practice:<mode>" |
    // "todo" | "score" | "demo:<n>", done 4 s after the page loads (after the startup has settled on it), to test where each goes)
    static bool done = false;
    const QString todo = qEnvironmentVariable("STARSCORE_AUTOTEST_HUBDO");
    if (!done && !todo.isEmpty()) {
        // (done when it runs: the page may be unloaded and loaded again before then, and this model with it)
        QTimer::singleShot(4000, this, [this, todo]() {
            if (done) {
                return;
            }
            done = true;
            qInfo() << "[starscore] song page autotest:" << todo;
            const QString kind = todo.section(':', 0, 0);
            const QString arg = todo.section(':', 1);
            auto byName = [](const QVariantList& list, const QString& key, const QString& value) {
                for (const QVariant& v : list) {
                    if (v.toMap().value(key).toString() == value) {
                        return v.toMap();
                    }
                }
                return QVariantMap();
            };
            if (kind == "arr") {
                openArrangement(byName(m_arrangements, "name", arg).value("id").toString());
            } else if (kind == "part") {
                openPartScore(arg);
            } else if (kind == "solo" && arg.toInt() < m_solos.size()) {
                openSolo(m_solos.at(arg.toInt()).toMap().value("id").toString());
            } else if (kind == "ref" && arg.toInt() < m_references.size()) {
                openReference(m_references.at(arg.toInt()).toMap().value("id").toString());
            } else if (kind == "practice") {
                practice(arg);
            } else if (kind == "todo") {
                openPanel("todo");
            } else if (kind == "demo") {   // (stays on the page; played once the demos are read, by this page or the next)
                s_autotestDemo = arg.toInt();
                if (s_autotestDemo < m_demos.size()) {
                    playDemo(m_demos.at(s_autotestDemo).toMap().value("path").toString());
                    s_autotestDemo = -1;
                }
            } else {
                openScore();
            }
        });
    }
}

namespace {
QString sizeText(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

QString kindTitle(const QString& kind)
{
    if (kind == "full") {
        return muse::qtrc("starscore", "Full mix");
    } else if (kind == "piano") {
        return muse::qtrc("starscore", "Piano only");
    } else if (kind == "nopiano") {
        return muse::qtrc("starscore", "Everything but piano");
    } else if (kind == "video") {
        return muse::qtrc("starscore", "Video");
    } else if (kind == "transcribe") {
        return muse::qtrc("starscore", "Transcribe! file");
    }
    return muse::qtrc("starscore", "Recording");
}
}

//! A folder for the page: its name, how many PDFs (and other files) are in it and below it, and when the newest
//! changed
QVariantMap SongHubModel::folderEntry(const QString& name, const QString& path)
{
    int pdfs = 0;
    int files = 0;
    QDateTime newest;
    QDirIterator it(path, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext() && files < 5000) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.fileName().startsWith('.')) {
            continue;
        }
        ++files;
        if (fi.suffix().compare("pdf", Qt::CaseInsensitive) == 0) {
            ++pdfs;
        }
        if (!newest.isValid() || fi.lastModified() > newest) {
            newest = fi.lastModified();
        }
    }
    auto count = [](int n, const char* one, const char* many) {
        return n == 1 ? muse::qtrc("starscore", one) : muse::qtrc("starscore", many).arg(n);
    };
    QString detail;
    if (pdfs > 0) {
        detail = count(pdfs, "1 PDF", "%1 PDFs");
        if (files > pdfs) {
            detail += ", " + count(files - pdfs, "1 other file", "%1 other files");
        }
    } else {
        detail = files > 0 ? count(files, "1 file", "%1 files") : muse::qtrc("starscore", "empty");
    }
    if (newest.isValid()) {
        detail += " · " + QLocale().toString(newest.date(), QLocale::ShortFormat);
    }
    return QVariantMap { { "name", name }, { "path", path }, { "detail", detail }, { "pdfs", pdfs }, { "files", files } };
}

void SongHubModel::refresh()
{
    m_arrangements.clear();
    m_sections.clear();
    m_partScores.clear();
    m_solos.clear();
    m_soloKeys.clear();
    m_references.clear();
    m_media.clear();
    m_ideas.clear();
    m_todo.clear();
    m_title.clear();
    m_facts.clear();
    m_filePath.clear();
    m_songFolder.clear();

    IStarScoreService* ss = starScore().get();
    const muse::io::path_t mainPath = ss ? ss->mainProjectPath() : muse::io::path_t();
    m_hasSong = ss && ss->hasScore() && !mainPath.empty();
    m_isStarScore = m_hasSong && ss->isStarScoreFile();
    m_isSoloFile = m_hasSong && ss->isSoloTranscription();
    if (!m_hasSong) {
        emit changed();
        return;
    }

    m_filePath = mainPath.toQString();
    if (m_filePath != m_foldersFor) {   // (another song: its folders aren't these)
        m_bandFolders.clear();
        m_localFolders.clear();
        m_foldersReady = false;
        m_foldersFor = m_filePath;
    }
    const QFileInfo file(m_filePath);

    // --- the title and the facts line
    mu::notation::IMasterNotationPtr master = globalContext()->currentMasterNotation();
    mu::engraving::MasterScore* ms = master ? master->masterScore() : nullptr;
    m_title = ss->songTitle();
    if (m_title.isEmpty() || m_title == "Untitled score") {
        m_title = file.completeBaseName();
        const qsizetype dash = m_title.indexOf(" - ");
        if (dash == 4) {
            m_title = m_title.mid(7);   // "BETT - Bet" -> "Bet"
        }
    }
    QStringList facts;
    const QString code = ss->songCode();
    if (!code.isEmpty()) {
        facts << code;
    }
    if (m_isSoloFile) {
        facts << muse::qtrc("starscore", "Solo transcription");
    } else {
        const QString kind = ss->songKind();
        if (kind == "original") {
            facts << muse::qtrc("starscore", "Original");
        } else if (kind == "cover") {
            facts << muse::qtrc("starscore", "Cover");
        } else if (kind == "vocal") {
            facts << muse::qtrc("starscore", "Vocal cover");
        }
        const QString group = ss->songGroup();
        if (!group.isEmpty()) {
            facts << group.section('/', -1).section(' ', 1);   // "1 Starsign/1 Originals/2 In Progress" -> "In Progress"
        }
    }
    const QString version = ss->scoreVersion();
    if (!version.isEmpty() && version != "0.0.0") {
        facts << muse::qtrc("starscore", "Version %1").arg(version);
    }
    if (ms) {
        const QString composer = ms->metaTag(u"composer").toQString().simplified();
        if (!composer.isEmpty()) {
            facts << composer;
        }
    }
    facts << muse::qtrc("starscore", "saved %1").arg(QLocale().toString(file.lastModified(), QLocale::ShortFormat));
    m_facts = facts.join("  ·  ");

    // --- arrangements and sections
    const std::vector<StarScoreSection> sections = ss->sections();
    const QString active = ss->activeArrangementId();
    for (const StarScoreArrangement& a : ss->arrangements()) {
        const int status = int(ss->arrangementStatus(a.id));
        QStringList names;
        for (const QString& sid : a.sectionIds) {
            for (const StarScoreSection& s : sections) {
                if (s.id == sid) {
                    names << s.name;
                }
            }
        }
        m_arrangements << QVariantMap {
            { "id", a.id }, { "name", a.name }, { "status", status }, { "statusName", starscore::statusName(status) },
            { "color", QString(starscore::statusColour(status)) }, { "active", a.id == active },
            { "sections", names.join(", ") }, { "scoreName", a.scoreName },
        };
    }
    for (const StarScoreSection& s : sections) {
        const int status = int(s.status);
        m_sections << QVariantMap {
            { "id", s.id }, { "name", s.name }, { "status", status }, { "statusName", starscore::statusName(status) },
            { "color", QString(starscore::statusColour(status)) }, { "on", s.on },
        };
    }

    // --- part scores (not the arrangements' own scores: those are on the arrangements)
    std::set<QString> arrangementScores;
    for (const StarScoreArrangement& a : ss->arrangements()) {
        if (!a.scoreName.isEmpty()) {
            arrangementScores.insert(a.scoreName);
        }
    }
    if (master) {
        for (const mu::notation::IExcerptNotationPtr& e : master->excerpts()) {
            if (!e) {
                continue;
            }
            const QString name = e->name();
            int status = -1;
            if (ms) {
                // (from the engraving excerpt: a part score not opened yet has no notation of its own)
                for (const mu::engraving::Excerpt* ex : ms->excerpts()) {
                    if (ex && ex->name().toQString() == name && ex->excerptScore()) {
                        status = ss->partScoreStatus(ex->excerptScore());
                        break;
                    }
                }
            }
            m_partScores << QVariantMap {
                { "name", name }, { "status", status },
                { "statusName", status >= 0 ? starscore::statusName(status) : QString() },
                { "color", status >= 0 ? QString(starscore::statusColour(status)) : QString() },
                { "arrangementScore", arrangementScores.count(name) > 0 }, { "visible", e->hasVisibleParts() },
            };
        }
    }

    // --- solos: a song's in-file solo transcriptions; a solo transcription's keys and how they're learned
    for (const StarScoreSolo& s : ss->solos()) {
        m_solos << QVariantMap { { "id", s.id }, { "name", s.name },
                                 { "detail", muse::qtrc("starscore", "bars %1–%2").arg(s.startBar).arg(s.endBar) } };
    }
    if (m_isSoloFile) {
        const QString canon = QFileInfo(m_filePath).canonicalFilePath();
        for (const QJsonValue& v : ss->soloLearningList()) {
            const QJsonObject e = v.toObject();
            if (QFileInfo(e.value("path").toString()).canonicalFilePath() != canon) {
                continue;
            }
            for (const QJsonValue& k : e.value("keys").toArray()) {
                const QJsonObject key = k.toObject();
                m_soloKeys << QVariantMap { { "name", key.value("name").toString() }, { "short", key.value("short").toString() },
                                            { "state", key.value("state").toString() } };
            }
        }
    }

    // --- stored in the file
    for (const StarScoreReference& r : ss->references()) {
        m_references << QVariantMap { { "id", r.id }, { "name", r.name }, { "instrument", r.instrument } };
    }
    for (const StarScoreMedia& m : ss->media()) {
        if (m.kind == "idea") {   // (1.42.0) ideas have their own card: newest first, "1:12 · recorded Dec 1 at 9:41 PM · “Memo title”"
            const QDateTime when = QDateTime::fromString(m.recorded, Qt::ISODate);
            const QLocale en(QLocale::English, QLocale::UnitedStates);
            QStringList detail;
            if (m.seconds > 0) {
                const int t = int(m.seconds + 0.5);
                detail << QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0'));
            }
            if (when.isValid()) {
                detail << muse::qtrc("starscore", "recorded %1").arg(en.toString(when, "MMM d, yyyy 'at' h:mm ap"));
            }
            if (!m.memoTitle.isEmpty()) {
                detail << QString::fromUtf8("“%1”").arg(m.memoTitle);
            }
            m_ideas.prepend(QVariantMap { { "id", m.id }, { "name", m.name }, { "detail", detail.join(QString::fromUtf8(" · ")) },
                                          { "path", ss->mediaPath(m.id) } });
            continue;
        }
        m_media << QVariantMap { { "id", m.id }, { "name", m.name }, { "kind", m.kind }, { "kindTitle", kindTitle(m.kind) },
                                 { "fileName", m.fileName }, { "size", sizeText(m.bytes) } };
    }

    // --- the song's folder in Sheets and Demos: its folders, and the sheet folders inside Sheet Music
    m_songFolder = ss->bandSongFolderPath();
    m_notes = ss->songNotes();
    m_tags = ss->songTags();
    m_musicFacts = starscore::SongFacts::fromMap(ss->songFacts()).line();

    // (1.29.0) the songbooks it's in: the albums of Home › Songbooks whose tracklist has it
    m_songbooks.clear();
    {
        const QJsonObject saved = QJsonDocument::fromJson(QSettings().value("StarScore/songbook/albums").toByteArray()).object();
        std::vector<std::pair<QString, QStringList> > albums;
        for (const QJsonValue& v : saved.value("order").toArray()) {
            QStringList songs;
            for (const QJsonValue& t : saved.value("albums").toObject().value(v.toString()).toArray()) {
                songs << t.toString();
            }
            albums.push_back({ v.toString(), songs });
        }
        if (albums.empty()) {   // (Songbooks' own starting lists, before any are saved)
            albums.push_back({ "Ichiban", { "Seagrass", "Fish Oil", "Cumulonimbus", "Deimos", "Shatter", "Amplitudes", "Royal",
                                            "Deep Speech", "Last Pint", "Okane" } });
            albums.push_back({ "Feed Your Kids Bugs", { "Double Entendre", "Feed Your Kids Bugs", "Everpresent", "Branston Pickle",
                                                        "February", "Hit List", "Dream of Mushroom", "Updog" } });
        }
        const QString me = starscoresongs::normalName(m_title);
        for (const auto& [album, songs] : albums) {
            for (int i = 0; i < songs.size(); ++i) {
                if (starscoresongs::normalName(songs.at(i)) == me) {
                    m_songbooks << QVariantMap { { "album", album }, { "track", i + 1 }, { "tracks", songs.size() } };
                    break;
                }
            }
        }
    }

    // --- the folders (in Sheets and Demos, and beside the file) are read on another thread: Sheets and Demos is on
    // Google Drive, where reading every file in Version History can take a while. They fill in when ready.
    const QString songFolder = m_songFolder;
    const QString fileFolder = file.absolutePath();
    const int generation = ++m_generation;
    QPointer<SongHubModel> self(this);
    QThreadPool::globalInstance()->start([self, songFolder, fileFolder, generation]() {
        QVariantList band;
        if (!songFolder.isEmpty()) {
            for (const QFileInfo& d : QDir(songFolder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
                if (d.fileName().startsWith('.')) {
                    continue;
                }
                if (d.fileName().startsWith("Sheet Music")) {
                    // each sheet folder on its own line ("1 Lead Sheet", "3H Tpt Alt Ten", …)
                    for (const QFileInfo& sub : QDir(d.filePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
                        if (!sub.fileName().startsWith('.')) {
                            QVariantMap entry = folderEntry(sub.fileName(), sub.filePath());
                            entry["group"] = d.fileName();
                            band << entry;
                        }
                    }
                    continue;
                }
                QVariantMap entry = folderEntry(d.fileName(), d.filePath());
                entry["group"] = QString();
                band << entry;
            }
        }
        // (1.29.0) the demos: the audio files in the song's Demos folder, newest first
        QVariantList demos;
        if (!songFolder.isEmpty()) {
            static const QStringList AUDIO { "*.wav", "*.mp3", "*.aif", "*.aiff", "*.m4a", "*.flac", "*.caf" };
            QFileInfoList files = QDir(songFolder + "/Demos").entryInfoList(AUDIO, QDir::Files, QDir::Time);
            for (const QFileInfo& f : files) {
                if (f.fileName().startsWith('.')) {
                    continue;
                }
                demos << QVariantMap { { "name", f.completeBaseName() }, { "path", f.filePath() },
                                       { "detail", QLocale().toString(f.lastModified().date(), QLocale::ShortFormat) } };
            }
        }
        // beside the file in Projects and Sheets (Version History, a solo's Sheets, MuseScore Files, …)
        QVariantList local;
        for (const QFileInfo& d : QDir(fileFolder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (!d.fileName().startsWith('.')) {
                local << folderEntry(d.fileName(), d.filePath());
            }
        }
        QMetaObject::invokeMethod(qApp, [self, band, local, demos, generation]() {
            if (self && self->m_generation == generation) {
                self->m_bandFolders = band;
                self->m_localFolders = local;
                self->m_demos = demos;
                if (s_autotestDemo >= 0 && s_autotestDemo < demos.size()) {   // (the autotest's demo:<n>)
                    const int n = s_autotestDemo;
                    s_autotestDemo = -1;
                    QTimer::singleShot(0, self, [self, n]() {
                        if (self) {
                            self->playDemo(self->m_demos.at(n).toMap().value("path").toString());
                        }
                    });
                }
                self->m_foldersReady = true;
                emit self->changed();
            }
        }, Qt::QueuedConnection);
    });

    // --- what's left to do
    if (!m_isSoloFile) {
        for (const StarScoreTodoItem& t : ss->todoList()) {
            if (t.status == int(StarScoreStatus::Finished)) {
                continue;
            }
            m_todo << QVariantMap {
                { "title", t.title }, { "status", t.status },
                { "statusName", t.status >= 0 ? starscore::statusName(t.status) : muse::qtrc("starscore", "Not started") },
                { "color", t.status >= 0 ? QString(starscore::statusColour(t.status)) : QString("#8A8A8A") },
                { "details", t.details.join("; ") }, { "note", t.note },
            };
        }
    }

    emit changed();
}

void SongHubModel::toScore()
{
    if (interactive()) {
        interactive()->open(muse::Uri("musescore://notation"));
    }
}

void SongHubModel::openScore()
{
    if (starScore() && !starScore()->currentSoloId().isEmpty()) {
        starScore()->showMainScore();
    }
    mu::notation::IMasterNotationPtr master = globalContext()->currentMasterNotation();
    if (master) {
        globalContext()->setCurrentNotation(master->notation());
    }
    toScore();
}

void SongHubModel::openArrangement(const QString& arrangementId)
{
    if (starScore() && !starScore()->currentSoloId().isEmpty()) {
        starScore()->showMainScore();
    }
    mu::notation::IMasterNotationPtr master = globalContext()->currentMasterNotation();
    if (master) {
        globalContext()->setCurrentNotation(master->notation());
    }
    if (starScore()) {
        starScore()->showArrangement(arrangementId);
    }
    toScore();
}

void SongHubModel::openPartScore(const QString& name)
{
    if (starScore() && !starScore()->currentSoloId().isEmpty()) {
        starScore()->showMainScore();
    }
    mu::notation::IMasterNotationPtr master = globalContext()->currentMasterNotation();
    if (!master) {
        return;
    }
    for (const mu::notation::IExcerptNotationPtr& e : master->excerpts()) {
        if (e && e->name() == name) {
            mu::notation::INotationPtr n = e->notation();
            if (n) {
                master->setExcerptIsOpen(n, true);
                globalContext()->setCurrentNotation(n);
            }
            break;
        }
    }
    toScore();
}

void SongHubModel::openSolo(const QString& soloId)
{
    if (starScore()) {
        starScore()->showSolo(soloId);
    }
    toScore();
}

void SongHubModel::openPanel(const QString& which)
{
    static const std::map<QString, std::pair<const char*, const char*> > PANELS {
        { "todo", { "starscoreTodoPanel", "" } },
        { "reference", { "starscoreReferencePanel", "" } },
        { "practice", { "starscorePracticePanel", "" } },
        { "audit", { "starscoreAuditPanel", "" } },
    };
    const auto it = PANELS.find(which);
    toScore();
    if (it == PANELS.end()) {
        return;
    }
    const QString dock = QString::fromLatin1(it->second.first);
    // (the panel belongs to the score's page: opened, or its tab brought to the front, once that page is showing.
    // This page, and this model with it, is unloaded when the score's page shows, so the timer is on its own.)
    auto provider = dockWindowProvider();
    auto tries = std::make_shared<int>(0);
    auto timer = new QTimer();
    timer->setInterval(200);
    QObject::connect(timer, &QTimer::timeout, timer, [provider, dock, tries, timer]() {
        muse::dock::IDockWindow* window = provider ? provider->window() : nullptr;
        if (window && window->currentPageUri() == "musescore://notation") {
            window->setDockOpen(dock, true);
            timer->stop();
            timer->deleteLater();
        } else if (++*tries > 25) {
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start();
}

void SongHubModel::openReference(const QString& referenceId)
{
    if (!starScore()) {
        return;
    }
    starScore()->setCurrentReferenceId(referenceId);
    openPanel("reference");
}

void SongHubModel::openReferenceElsewhere(const QString& referenceId)
{
    if (starScore()) {
        openPath(starScore()->referencePath(referenceId).toQString());
    }
}

void SongHubModel::openMedia(const QString& mediaId)
{
    if (starScore()) {
        const muse::Ret ret = starScore()->openScoreAudio(m_filePath, mediaId);
        if (!ret && interactive()) {
            interactive()->error(muse::trc("starscore", "Couldn't open it"), ret.toString());
        }
    }
}

void SongHubModel::addMedia()
{
    if (starScore()) {
        const muse::RetVal<QString> ret = starScore()->addScoreAudio(m_filePath);
        if (!ret.ret && !ret.ret.text().empty() && interactive()) {
            interactive()->error(muse::trc("starscore", "Couldn't add it"), ret.ret.toString());
        }
        refresh();
    }
}

bool SongHubModel::canAddIdeas() const
{
    // the open song's own page (a song shown from Home isn't open: open it first)
    return starScore() && !m_filePath.isEmpty() && starScore()->mainProjectPath().toQString() == m_filePath;
}

void SongHubModel::addIdeasFromVoiceMemos()
{
    if (!interactive() || !canAddIdeas()) {
        return;
    }
    stopDemo();
    interactive()->openSync(muse::UriQuery("musescore://starscore/voicememos"));
    refresh();
}

void SongHubModel::addIdeaFiles()
{
    if (!interactive() || !canAddIdeas()) {
        return;
    }
    const muse::io::paths_t picked = interactive()->selectOpeningFilesSync(
        muse::trc("starscore", "Add ideas (recordings)"), muse::io::path_t(QDir::homePath() + "/Downloads"),
        { muse::trc("starscore", "Recordings") + " (*.m4a *.mp3 *.wav *.aif *.aiff *.caf *.aac *.flac *.ogg *.opus *.qta *.mp4 *.mov)" });
    QVariantList paths;
    for (const muse::io::path_t& p : picked) {
        paths << p.toQString();
    }
    dropIdeas(paths);
}

void SongHubModel::dropIdeas(const QVariantList& urls)
{
    if (!canAddIdeas() || urls.isEmpty()) {
        return;
    }
    QVariantList paths;
    for (const QVariant& u : urls) {
        const QString s = u.typeId() == QMetaType::QUrl ? u.toUrl().toLocalFile() : u.toString();
        const QString path = s.startsWith("file:") ? QUrl(s).toLocalFile() : s;
        if (QFileInfo(path).isFile()) {
            paths << path;
        }
    }
    if (paths.isEmpty()) {
        return;
    }
    stopDemo();
    const muse::RetVal<QStringList> added = starScore()->addIdeas(paths);
    if (!added.ret && interactive()) {
        interactive()->error(muse::trc("starscore", "Couldn't add the ideas"),
                             added.ret.text().empty() ? added.ret.toString() : added.ret.text());
    }
    refresh();
}

void SongHubModel::renameIdea(const QString& mediaId, const QString& name)
{
    if (starScore() && starScore()->renameMedia(mediaId, name)) {
        refresh();
    }
}

void SongHubModel::removeIdea(const QString& mediaId)
{
    if (!starScore()) {
        return;
    }
    stopDemo();
    const muse::Ret removed = starScore()->removeScoreAudio(mediaId);
    if (!removed && interactive()) {
        interactive()->error(muse::trc("starscore", "Couldn't remove it"), removed.text().empty() ? removed.toString() : removed.text());
    }
    refresh();
}

void SongHubModel::saveIdeaCopy(const QString& mediaId)
{
    if (starScore()) {
        const muse::Ret saved = starScore()->saveScoreAudioCopy(mediaId);
        if (!saved && interactive()) {
            interactive()->error(muse::trc("starscore", "Couldn't save the copy"), saved.text().empty() ? saved.toString() : saved.text());
        }
    }
}

void SongHubModel::addReference()
{
    // as the StarScore bar's "+ add": PDFs picked, one identical to a PDF already in asks first
    if (!starScore() || !interactive()) {
        return;
    }
    const muse::io::paths_t paths = interactive()->selectOpeningFilesSync(
        muse::trc("starscore", "Add reference PDFs"), muse::io::path_t(QFileInfo(m_filePath).absolutePath()), { "PDF (*.pdf)" });
    for (const muse::io::path_t& p : paths) {
        const QString same = starScore()->identicalReferenceName(p);
        if (!same.isEmpty()) {
            constexpr int Add = static_cast<int>(muse::IInteractive::Button::CustomButton) + 1;
            constexpr int Skip = static_cast<int>(muse::IInteractive::Button::CustomButton) + 2;
            const muse::IInteractive::Result answer = interactive()->questionSync(
                muse::trc("starscore", "This PDF is already here"),
                muse::qtrc("starscore", "“%1” is identical to the reference PDF “%2” already in this score. Import it anyway?")
                .arg(QFileInfo(p.toQString()).fileName(), same).toStdString(), {
                muse::IInteractive::ButtonData(Skip, muse::trc("starscore", "Don't import"), true),
                muse::IInteractive::ButtonData(Add, muse::trc("starscore", "Import anyway")),
            }, Skip);
            if (answer.button() != Add) {
                continue;
            }
        }
        const muse::RetVal<QString> ret = starScore()->addReference(p);
        if (!ret.ret) {
            interactive()->error(muse::trc("starscore", "Couldn't add the reference PDF"), ret.ret.toString());
        }
    }
    refresh();
}

void SongHubModel::practice(const QString& mode)
{
    // the Practice panel picks this up when it shows (StarScorePracticePanel.qml)
    QSettings().setValue(PRACTICE_MODE_REQUEST, mode);
    openPanel("practice");
}

void SongHubModel::openPath(const QString& path)
{
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void SongHubModel::showInFolder(const QString& path)
{
    if (path.isEmpty()) {
        return;
    }
    const QFileInfo fi(path);
    openPath(fi.isDir() ? fi.filePath() : fi.absolutePath());
}

QVariantList SongHubModel::filesIn(const QString& folder) const
{
    QVariantList out;
    if (folder.isEmpty()) {
        return out;
    }
    QDirIterator it(folder, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    std::vector<QFileInfo> found;
    while (it.hasNext() && found.size() < 300) {
        it.next();
        if (!it.fileInfo().fileName().startsWith('.')) {
            found.push_back(it.fileInfo());
        }
    }
    std::sort(found.begin(), found.end(), [](const QFileInfo& a, const QFileInfo& b) {
        return a.filePath().compare(b.filePath(), Qt::CaseInsensitive) < 0;
    });
    const QDir base(folder);
    for (const QFileInfo& fi : found) {
        out << QVariantMap { { "name", base.relativeFilePath(fi.filePath()) }, { "path", fi.filePath() },
                             { "detail", QLocale().toString(fi.lastModified().date(), QLocale::ShortFormat) } };
    }
    return out;
}

QVariantList SongHubModel::moreMenu() const
{
    auto item = [](const QString& id, const QString& title, bool enabled = true) {
        return QVariantMap { { "id", id }, { "title", title }, { "enabled", enabled } };
    };
    QVariantList items;
    items << item("action:starscore-recordings", muse::qtrc("starscore", "Releases and live takes…"));
    items << item("action:starscore-export-arrangements", muse::qtrc("starscore", "Export arrangements as MuseScore files…"));
    items << item("panel:audit", muse::qtrc("starscore", "Audit this song"));
    items << item("action:starscore-standardize", muse::qtrc("starscore", "Standardize this song…"));

    // where the song is kept in Projects and Sheets (as the StarScore bar's "Move to")
    const QString group = starScore() ? starScore()->songGroup() : QString();
    QVariantList moveItems;
    for (const QString& g : starscore::org::starsignSongGroups()) {
        const QStringList seg = g.split('/');
        auto plain = [](QString n) { return n.mid(n.indexOf(' ') + 1); };   // "1 Originals" -> "Originals"
        moveItems << QVariantMap { { "id", "move:" + g }, { "title", plain(seg.value(1)) + " › " + plain(seg.value(2)) },
                                   { "checkable", true }, { "checked", g == group }, { "enabled", !group.isEmpty() && g != group } };
    }
    QVariantMap move = item("move", muse::qtrc("starscore", "Move to"), !group.isEmpty());
    move["subitems"] = moveItems;
    items << move;

    items << item("action:starscore-organize", muse::qtrc("starscore", "Organize Sheets and Demos…"));
    items << item("action:starscore-band-roster", muse::qtrc("starscore", "Band roster…"));
    return items;
}

void SongHubModel::handleMore(const QString& itemId)
{
    const QString kind = itemId.section(':', 0, 0);
    const QString arg = itemId.section(':', 1);
    if (kind == "action") {
        dispatch(arg);
    } else if (kind == "panel") {
        openPanel(arg);
    } else if (kind == "move" && starScore()) {
        const muse::RetVal<QString> r = starScore()->moveSongTo(arg);
        if (!r.ret && interactive()) {
            interactive()->error(muse::trc("starscore", "The song wasn't moved"), r.ret.toString());
        }
        refresh();
    }
}

void SongHubModel::addTag(const QString& tag)
{
    const QString t = tag.simplified();
    if (!starScore() || t.isEmpty() || m_tags.contains(t, Qt::CaseInsensitive)) {
        return;
    }
    QStringList tags = m_tags;
    tags << t;
    starScore()->setSongTags(tags);
    refresh();
}

void SongHubModel::removeTag(const QString& tag)
{
    if (!starScore()) {
        return;
    }
    QStringList tags = m_tags;
    tags.removeAll(tag);
    starScore()->setSongTags(tags);
    refresh();
}

void SongHubModel::playDemo(const QString& path)
{
    if (m_player && m_demoPlaying == path) {
        stopDemo();
        return;
    }
    if (!m_player) {
        m_player = std::make_unique<starscore::ListenPlayer>(iocContext());
        connect(m_player.get(), &starscore::ListenPlayer::readyChanged, this, [this]() {
            qInfo() << "[starscore] song page: demo ready" << m_player->isReady() << m_player->errors();
            if (!m_player->isReady()) {
                // (also when a demo is swapped for another: the old one's sound let go, nothing to say)
                if (!m_player->errors().isEmpty()) {
                    if (interactive()) {
                        interactive()->error(muse::trc("starscore", "Couldn't play the demo"),
                                             m_player->errors().join("\n").toStdString());
                    }
                    m_demoPlaying.clear();
                    emit demoChanged();
                }
                return;
            }
            if (!m_player->errors().isEmpty() && interactive()) {
                interactive()->error(muse::trc("starscore", "Couldn't play the demo"), m_player->errors().join("\n").toStdString());
                m_demoPlaying.clear();
                emit demoChanged();
                return;
            }
            m_player->setHeard({ "demo" });
            m_player->play();
            emit demoChanged();
        });
        connect(m_player.get(), &starscore::ListenPlayer::positionChanged, this, [this]() { emit demoChanged(); });
        connect(m_player.get(), &starscore::ListenPlayer::playingChanged, this, [this]() {
            // (played to the end: back to the start, stopped)
            if (m_player && !m_player->isPlaying() && m_player->length() > 0 && m_player->position() >= m_player->length() - 0.05) {
                m_demoPlaying.clear();
            }
            emit demoChanged();
        });
    }
    m_player->stop();
    qInfo() << "[starscore] song page: playing the demo" << path;
    m_demoPlaying = path;
    emit demoChanged();
    m_player->load({ starscore::ListenStem { "demo", QFileInfo(path).completeBaseName(), "full", path } });
}

void SongHubModel::stopDemo()
{
    if (m_player) {
        m_player->stop();
    }
    m_demoPlaying.clear();
    emit demoChanged();
}

void SongHubModel::seekDemo(double fraction)
{
    if (m_player && m_player->length() > 0) {
        m_player->seek(std::clamp(fraction, 0.0, 1.0) * m_player->length());
        emit demoChanged();
    }
}

QString SongHubModel::demoPosition() const
{
    if (!m_player || m_demoPlaying.isEmpty()) {
        return QString();
    }
    auto mmss = [](double s) {
        const int t = int(std::max(0.0, s));
        return QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0'));
    };
    return m_player->isReady() ? mmss(m_player->position()) + " / " + mmss(m_player->length()) : muse::qtrc("starscore", "Loading…");
}

double SongHubModel::demoProgress() const
{
    return m_player && m_player->length() > 0 ? std::clamp(m_player->position() / m_player->length(), 0.0, 1.0) : 0.0;
}

QString SongHubModel::thumbnail(const QString& pdfPath)
{
    const QFileInfo fi(pdfPath);
    if (!fi.exists() || fi.suffix().compare("pdf", Qt::CaseInsensitive) != 0) {
        return QString();
    }
    // cached by the file and when it changed
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/StarScore Sheet Pictures";
    const QByteArray key = (fi.absoluteFilePath() + "|" + QString::number(fi.lastModified().toMSecsSinceEpoch())).toUtf8();
    const QString png = dir + "/" + QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Md5).toHex()) + ".png";
    if (QFileInfo::exists(png)) {
        return QUrl::fromLocalFile(png).toString();
    }
    if (m_thumbsPending.count(png)) {
        return QString();
    }
    m_thumbsPending.insert(png);
    QDir().mkpath(dir);
    QPointer<SongHubModel> self(this);
    const QString pdf = fi.absoluteFilePath();
    QThreadPool::globalInstance()->start([self, pdf, png]() {
        const bool ok = starscore::renderPdfPageToPng(pdf, 0, 360, png, false);
        QMetaObject::invokeMethod(qApp, [self, ok]() {
            if (self && ok) {
                ++self->m_thumbRevision;
                emit self->thumbsChanged();
            }
        }, Qt::QueuedConnection);
    });
    return QString();
}

void SongHubModel::openSongbooks()
{
    if (interactive()) {
        interactive()->open(muse::UriQuery("musescore://home?section=songbooks"));
    }
}

void SongHubModel::setNotes(const QString& text)
{
    if (starScore() && text != m_notes) {
        m_notes = text;
        starScore()->setSongNotes(text);
    }
}

void SongHubModel::dispatch(const QString& actionCode)
{
    dispatcher()->dispatch(actionCode.toStdString());
}
