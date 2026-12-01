/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * StarScore Studio — (1.42.0) "Add voice memo ideas"
 */
#include "voicememosmodel.h"

#include <algorithm>

#include <QDesktopServices>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>

#include "project/internal/starscore/starscorelisten.h"
#include "translation.h"

using namespace mu::project;

VoiceMemosModel::VoiceMemosModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

VoiceMemosModel::~VoiceMemosModel() = default;

void VoiceMemosModel::load()
{
    m_all.clear();
    m_selected.clear();
    m_problem.clear();
    m_error.clear();
    if (!starScore()) {
        return;
    }
    const QJsonArray list = starScore()->voiceMemos(&m_error);
    for (const QJsonValue& v : list) {
        m_all << v.toObject().toVariantMap();
    }
    if (m_error == "permission") {
        m_problem = muse::qtrc("starscore", "macOS keeps Voice Memos' recordings private. To list them here, turn on StarScore Studio "
                                            "in System Settings › Privacy & Security › Full Disk Access, then reopen this window. "
                                            "Until then, drag a memo from Voice Memos onto Ideas on the Song page, or add its file.");
    } else if (m_error == "notfound") {
        m_problem = muse::qtrc("starscore", "Voice Memos' recordings weren't found on this Mac. Open Voice Memos once (it brings in "
                                            "the recordings from your iPhone), then reopen this window.");
    } else if (!m_error.isEmpty()) {
        m_problem = muse::qtrc("starscore", "Voice Memos' list of recordings couldn't be read.");
    } else if (m_all.isEmpty()) {
        m_problem = muse::qtrc("starscore", "There are no voice memos yet.");
    }
    emit changed();
}

QVariantList VoiceMemosModel::memos() const
{
    QVariantList out;
    for (const QVariant& v : m_all) {
        QVariantMap m = v.toMap();
        if (!m_showFiled && !m.value("filedIn").toString().isEmpty()) {
            continue;
        }
        m["selected"] = m_selected.contains(m.value("id").toString());
        out << m;
    }
    return out;
}

int VoiceMemosModel::filedCount() const
{
    int n = 0;
    for (const QVariant& v : m_all) {
        n += v.toMap().value("filedIn").toString().isEmpty() ? 0 : 1;
    }
    return n;
}

void VoiceMemosModel::setShowFiled(bool show)
{
    if (m_showFiled != show) {
        m_showFiled = show;
        emit changed();
    }
}

QString VoiceMemosModel::songTitle() const
{
    return starScore() ? starScore()->songTitle() : QString();
}

void VoiceMemosModel::toggle(const QString& id)
{
    if (m_selected.contains(id)) {
        m_selected.removeAll(id);
    } else {
        for (const QVariant& v : m_all) {
            const QVariantMap m = v.toMap();
            if (m.value("id").toString() == id && m.value("available").toBool() && !m.value("inThisSong").toBool()) {
                m_selected << id;
            }
        }
    }
    emit changed();
}

void VoiceMemosModel::play(const QString& id)
{
    if (m_player && m_playing == id) {
        stop();
        return;
    }
    QString path;
    for (const QVariant& v : m_all) {
        if (v.toMap().value("id").toString() == id) {
            path = v.toMap().value("path").toString();
        }
    }
    if (path.isEmpty() || !QFileInfo(path).isFile()) {
        return;
    }
    if (!m_player) {
        m_player = std::make_unique<starscore::ListenPlayer>(iocContext());
        connect(m_player.get(), &starscore::ListenPlayer::readyChanged, this, [this]() {
            if (m_player->isReady() && m_player->errors().isEmpty()) {
                m_player->setHeard({ "memo" });
                m_player->play();
            } else if (!m_player->errors().isEmpty()) {
                m_playing.clear();
            }
            emit playingChanged();
        });
        connect(m_player.get(), &starscore::ListenPlayer::positionChanged, this, [this]() { emit playingChanged(); });
        connect(m_player.get(), &starscore::ListenPlayer::playingChanged, this, [this]() {
            if (m_player && !m_player->isPlaying() && m_player->length() > 0 && m_player->position() >= m_player->length() - 0.05) {
                m_playing.clear();
            }
            emit playingChanged();
        });
    }
    m_player->stop();
    m_playing = id;
    emit playingChanged();
    m_player->load({ starscore::ListenStem { "memo", QFileInfo(path).completeBaseName(), "full", path } });
}

void VoiceMemosModel::stop()
{
    if (m_player) {
        m_player->stop();
    }
    m_playing.clear();
    emit playingChanged();
}

QString VoiceMemosModel::playPosition() const
{
    if (!m_player || m_playing.isEmpty()) {
        return QString();
    }
    auto mmss = [](double s) {
        const int t = int(std::max(0.0, s));
        return QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0'));
    };
    return m_player->isReady() ? mmss(m_player->position()) + " / " + mmss(m_player->length()) : muse::qtrc("starscore", "Loading…");
}

bool VoiceMemosModel::add()
{
    stop();
    QVariantList items;
    // in the list's order (newest first); addIdeas numbers them oldest first
    for (const QVariant& v : m_all) {
        const QVariantMap m = v.toMap();
        if (m_selected.contains(m.value("id").toString())) {
            items << m;
        }
    }
    if (items.isEmpty() || !starScore()) {
        return false;
    }
    const muse::RetVal<QStringList> added = starScore()->addIdeas(items);
    if (!added.ret) {
        if (interactive()) {
            interactive()->error(muse::trc("starscore", "Couldn't add the ideas"),
                                 added.ret.text().empty() ? added.ret.toString() : added.ret.text());
        }
        return false;
    }
    return !added.val.isEmpty();
}

void VoiceMemosModel::openPrivacySettings()
{
    QDesktopServices::openUrl(QUrl("x-apple.systempreferences:com.apple.preference.security?Privacy_AllFiles"));
}

void VoiceMemosModel::openVoiceMemos()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile("/System/Applications/VoiceMemos.app"));
}
