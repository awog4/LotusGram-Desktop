/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include "base/timer.h"
#include "data/data_audio_msg_id.h"
#include "lotusgram/lotusgram_server.h"
#include "media/player/media_player_instance.h"

#include <QtGui/QColor>
#include <QtGui/QImage>
#include <QtWidgets/QWidget>
#include <rpl/lifetime.h>

#include <memory>
#include <vector>

namespace Data {
class DocumentMedia;
} // namespace Data

namespace Window {
class SessionController;
} // namespace Window

namespace LotusGram {

class ModernPlayerWindow final : public QWidget {
public:
	static void Show(Window::SessionController *controller);
	static void CloseIfOpen();

	explicit ModernPlayerWindow(QWidget *parent);
	~ModernPlayerWindow() override;

protected:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;
	void showEvent(QShowEvent *e) override;
	void hideEvent(QHideEvent *e) override;

private:
	enum class RightTab {
		Lyrics,
		Queue,
	};

	struct Layout {
		QRectF back;
		bool narrow = false;
		QRectF headerPill;
		QRectF coverRect;
		QRectF titleRect;
		QRectF artistRect;
		QRectF copyBtnRect;
		QRectF seekBarRect;
		QRectF timeLeftRect;
		QRectF timeRightRect;
		QRectF shuffleRect;
		QRectF prevRect;
		QRectF playPauseRect;
		QRectF nextRect;
		QRectF repeatRect;
		QRectF speedRect;
		QRectF muteRect;
		QRectF volumeBarRect;
		QRectF rightCardRect;
		QRectF tabLyricsRect;
		QRectF tabQueueRect;
		QRectF rightContentRect;
	};

	[[nodiscard]] Layout computeLayout() const;

	void syncFromPlayer(bool forceTrackReload);
	void handleTrackState(const Media::Player::TrackState &state);
	void refreshQueue();
	void loadCoverForCurrentTrack();
	void applyCover(const QImage &img);
	void loadLyricsForCurrentTrack();
	void cycleSpeed();
	void cycleRepeat();
	void toggleShuffle();
	void toggleMute();
	void seekToRatio(double ratio, bool finish);
	void setVolumeRatio(double ratio);
	void tickAnimation();

	void paintBackground(QPainter &p) const;
	void paintLeftStage(QPainter &p, const Layout &l) const;
	void paintRightStage(QPainter &p, const Layout &l) const;
	void paintLyrics(QPainter &p, const QRectF &area) const;
	void paintQueue(QPainter &p, const QRectF &area) const;

	base::Timer _animTimer;
	rpl::lifetime _lifetime;

	// Current track state
	AudioMsgId _currentAudioId;
	std::shared_ptr<Data::DocumentMedia> _docMedia;
	QString _playlistTitle = QStringLiteral("LotusGram Player");
	QString _title;
	QString _artist;
	QString _trackKey;
	bool _playing = false;
	int64 _positionMs = 0;
	int64 _durationMs = 0;
	double _bufferedRatio = 1.0;

	// Cover & Dynamic MD3 Palette
	QImage _cover;
	QImage _backdrop;
	QImage _previousCover;
	double _reveal = 1.;
	bool _panelOpen = false;
	QImage _scene;
	int _transition = 0;
	double _tabPosition = 0.;
	double _focusLine = -1.;
	double _hoverPlay = 0.;
	rpl::lifetime _coverLifetime;
	QColor _accent = QColor(0xE9, 0x74, 0xB4);
	QColor _targetAccent = QColor(0xE9, 0x74, 0xB4);
	QColor _ambientPrimary = QColor(0x28, 0x24, 0x36);
	QColor _targetPrimary = QColor(0x28, 0x24, 0x36);
	QColor _ambientSecondary = QColor(0x3A, 0x25, 0x3E);
	QColor _targetSecondary = QColor(0x3A, 0x25, 0x3E);

	// Smooth animation values
	double _phase = 0.0;
	double _playMorph = 0.0;     // 0 = paused pill, 1 = playing squircle
	double _coverScale = 0.92;   // 0.91 paused -> 1.0 playing
	double _waveAmp = 0.0;       // 0 flat -> 1 wavy
	double _seekDragFactor = 0.0;

	// Interaction state
	bool _draggingSeek = false;
	double _dragSeekRatio = 0.0;
	bool _draggingVolume = false;
	QPointF _hoverPos = QPointF(-1, -1);
	bool _copiedFlash = false;
	int _copiedTicks = 0;

	// Right panel: Lyrics & Queue
	RightTab _rightTab = RightTab::Lyrics;
	bool _lyricsLoading = false;
	bool _lyricsLoaded = false;
	LyricsResult _lyrics;
	double _lyricsScrollY = 0.0;
	double _lyricsTargetScrollY = 0.0;
	int64 _lastManualLyricsScrollMs = 0;
	mutable std::vector<std::pair<QRectF, int64>> _lyricHitRects;

	std::vector<Media::Player::Instance::QueueItem> _queue;
	double _queueScrollY = 0.0;
	mutable std::vector<std::pair<QRectF, int>> _queueHitRects;
};

} // namespace LotusGram
