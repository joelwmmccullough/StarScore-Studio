/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * StarScore Studio — (1.42.0) "Add voice memo ideas": the Mac's Voice Memos, newest first, to add to the open song as
 * ideas (Joel, 1 Dec 2026: "drop my voice memo ideas into starscore project … with as little frustration as possible")
 */
#pragma once

#include <memory>

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <qqmlintegration.h>

#include "async/asyncable.h"
#include "iinteractive.h"
#include "modularity/ioc.h"
#include "project/istarscoreservice.h"

namespace mu::project::starscore {
class ListenPlayer;
}

namespace mu::project {
class VoiceMemosModel : public QObject, public muse::Contextable, public muse::async::Asyncable
{
    Q_OBJECT

    Q_PROPERTY(QVariantList memos READ memos NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(bool needsPermission READ needsPermission NOTIFY changed)
    Q_PROPERTY(bool showFiled READ showFiled WRITE setShowFiled NOTIFY changed)
    Q_PROPERTY(int filedCount READ filedCount NOTIFY changed)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY changed)
    Q_PROPERTY(QString songTitle READ songTitle NOTIFY changed)
    Q_PROPERTY(QString playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(QString playPosition READ playPosition NOTIFY playingChanged)

    QML_ELEMENT

    muse::ContextInject<IStarScoreService> starScore = { this };
    muse::ContextInject<muse::IInteractive> interactive = { this };

public:
    explicit VoiceMemosModel(QObject* parent = nullptr);
    ~VoiceMemosModel() override;

    Q_INVOKABLE void load();
    Q_INVOKABLE void toggle(const QString& id);
    Q_INVOKABLE void play(const QString& id);
    Q_INVOKABLE void stop();
    //! adds the ticked memos to the open song; false when nothing was added
    Q_INVOKABLE bool add();
    Q_INVOKABLE void openPrivacySettings();
    Q_INVOKABLE void openVoiceMemos();

    QVariantList memos() const;
    QString problem() const { return m_problem; }
    bool needsPermission() const { return m_error == "permission"; }
    bool showFiled() const { return m_showFiled; }
    void setShowFiled(bool show);
    int filedCount() const;
    int selectedCount() const { return int(m_selected.size()); }
    QString songTitle() const;
    QString playing() const { return m_playing; }
    QString playPosition() const;

signals:
    void changed();
    void playingChanged();

private:
    QVariantList m_all;
    QStringList m_selected;
    QString m_error;
    QString m_problem;
    bool m_showFiled = false;
    QString m_playing;
    std::unique_ptr<starscore::ListenPlayer> m_player;
};
}
