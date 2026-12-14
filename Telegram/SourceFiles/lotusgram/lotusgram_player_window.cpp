/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_player_window.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_session.h"
#include "lotusgram/lotusgram_server.h"
#include "lotusgram/lotusgram_settings.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/media_common.h"
#include "ui/image/image.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/effects/animation_value.h"
#include <QtGui/QPaintEvent>
#include "ui/text/format_song_document_name.h"
#include "mainwindow.h"
#include "window/window_session_controller.h"

#include <QtCore/QPointer>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>
#include <QtGui/QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>

namespace LotusGram {
namespace {

constexpr auto kPi = 3.14159265358979323846;
constexpr auto kSpeedPresets = std::array<double, 7>{
	0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0
};

QPointer<ModernPlayerWindow> GlobalPlayerWindow;

[[nodiscard]] QColor LerpColor(const QColor &a, const QColor &b, double t) {
	return QColor::fromRgbF(
		a.redF() + (b.redF() - a.redF()) * t,
		a.greenF() + (b.greenF() - a.greenF()) * t,
		a.blueF() + (b.blueF() - a.blueF()) * t,
		a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

[[nodiscard]] QString FormatTimeMs(int64 ms) {
	const auto sec = std::max<int64>(0, ms / 1000);
	return QStringLiteral("%1:%2")
		.arg(sec / 60)
		.arg(sec % 60, 2, 10, QLatin1Char('0'));
}

[[nodiscard]] QString FormatSpeedLabel(double speed) {
	if (std::abs(speed - std::round(speed)) < 0.01) {
		return QString::number(int(std::round(speed))) + QLatin1Char('x');
	}
	auto s = QString::number(speed, 'f', 2);
	while (s.endsWith('0')) {
		s.chop(1);
	}
	if (s.endsWith('.')) {
		s.chop(1);
	}
	return s + QLatin1Char('x');
}

void ComputeAmbientPair(const QColor &accent, QColor &primary, QColor &secondary) {
	float h = 0.f, s = 0.f, l = 0.f;
	accent.getHslF(&h, &s, &l);
	if (h < 0.f) {
		h = 0.85f;
	}
	const auto s1 = std::clamp(s, 0.24f, 0.68f);
	const auto l1 = std::clamp(l * 0.42f, 0.14f, 0.30f);
	primary = QColor::fromHslF(h, s1, l1);

	const auto h2 = std::fmod(h + (34.f / 360.f), 1.0f);
	const auto s2 = std::min(0.72f, s1 + 0.08f);
	const auto l2 = std::min(0.28f, l1 * 0.90f);
	secondary = QColor::fromHslF(h2, s2, l2);
}

void DrawSkipIcon(QPainter &p, const QRectF &rect, bool isNext, const QColor &color) {
	const auto c = rect.center();
	const auto dir = isNext ? 1.0 : -1.0;
	p.save();
	p.setPen(Qt::NoPen);
	p.setBrush(color);

	// Triangle
	QPainterPath tri;
	tri.moveTo(c.x() - dir * 6.5, c.y() - 7.0);
	tri.lineTo(c.x() + dir * 4.5, c.y());
	tri.lineTo(c.x() - dir * 6.5, c.y() + 7.0);
	tri.closeSubpath();
	p.drawPath(tri);

	// Vertical bar
	const auto barX = isNext ? (c.x() + 5.2) : (c.x() - 7.6);
	p.drawRoundedRect(QRectF(barX, c.y() - 7.0, 2.4, 14.0), 1.2, 1.2);
	p.restore();
}

void DrawShuffleIcon(QPainter &p, const QRectF &rect, const QColor &color) {
	const auto c = rect.center();
	p.save();
	p.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);

	QPainterPath p1;
	p1.moveTo(c.x() - 8.5, c.y() - 4.5);
	p1.lineTo(c.x() - 3.5, c.y() - 4.5);
	p1.lineTo(c.x() + 3.5, c.y() + 4.5);
	p1.lineTo(c.x() + 8.5, c.y() + 4.5);
	p.drawPath(p1);

	QPainterPath p2;
	p2.moveTo(c.x() - 8.5, c.y() + 4.5);
	p2.lineTo(c.x() - 3.5, c.y() + 4.5);
	p2.lineTo(c.x() + 3.5, c.y() - 4.5);
	p2.lineTo(c.x() + 8.5, c.y() - 4.5);
	p.drawPath(p2);

	// Arrow heads
	p.drawLine(QPointF(c.x() + 6.0, c.y() - 7.0), QPointF(c.x() + 8.8, c.y() - 4.5));
	p.drawLine(QPointF(c.x() + 6.0, c.y() - 2.0), QPointF(c.x() + 8.8, c.y() - 4.5));
	p.drawLine(QPointF(c.x() + 6.0, c.y() + 2.0), QPointF(c.x() + 8.8, c.y() + 4.5));
	p.drawLine(QPointF(c.x() + 6.0, c.y() + 7.0), QPointF(c.x() + 8.8, c.y() + 4.5));
	p.restore();
}

void DrawRepeatIcon(QPainter &p, const QRectF &rect, Media::RepeatMode mode, const QColor &color) {
	const auto c = rect.center();
	p.save();
	p.setPen(QPen(color, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);

	QPainterPath top;
	top.moveTo(c.x() - 8.0, c.y() - 1.5);
	top.lineTo(c.x() - 8.0, c.y() - 3.5);
	top.quadTo(c.x() - 8.0, c.y() - 5.5, c.x() - 5.5, c.y() - 5.5);
	top.lineTo(c.x() + 7.5, c.y() - 5.5);
	p.drawPath(top);
	p.drawLine(QPointF(c.x() + 5.0, c.y() - 8.0), QPointF(c.x() + 7.8, c.y() - 5.5));
	p.drawLine(QPointF(c.x() + 5.0, c.y() - 3.0), QPointF(c.x() + 7.8, c.y() - 5.5));

	QPainterPath bot;
	bot.moveTo(c.x() + 8.0, c.y() + 1.5);
	bot.lineTo(c.x() + 8.0, c.y() + 3.5);
	bot.quadTo(c.x() + 8.0, c.y() + 5.5, c.x() + 5.5, c.y() + 5.5);
	bot.lineTo(c.x() - 7.5, c.y() + 5.5);
	p.drawPath(bot);
	p.drawLine(QPointF(c.x() - 5.0, c.y() + 3.0), QPointF(c.x() - 7.8, c.y() + 5.5));
	p.drawLine(QPointF(c.x() - 5.0, c.y() + 8.0), QPointF(c.x() - 7.8, c.y() + 5.5));

	if (mode == Media::RepeatMode::One) {
		auto f = p.font();
		f.setPixelSize(9);
		f.setBold(true);
		p.setFont(f);
		p.setPen(color);
		p.drawText(rect, Qt::AlignCenter, QStringLiteral("1"));
	}
	p.restore();
}

void DrawVolumeIcon(QPainter &p, const QRectF &rect, double vol, const QColor &color) {
	const auto c = rect.center();
	p.save();
	p.setPen(Qt::NoPen);
	p.setBrush(color);
	QPainterPath spk;
	spk.moveTo(c.x() - 7.5, c.y() - 2.6);
	spk.lineTo(c.x() - 4.0, c.y() - 2.6);
	spk.lineTo(c.x() + 0.5, c.y() - 6.5);
	spk.lineTo(c.x() + 0.5, c.y() + 6.5);
	spk.lineTo(c.x() - 4.0, c.y() + 2.6);
	spk.lineTo(c.x() - 7.5, c.y() + 2.6);
	spk.closeSubpath();
	p.drawPath(spk);

	p.setPen(QPen(color, 1.7, Qt::SolidLine, Qt::RoundCap));
	p.setBrush(Qt::NoBrush);
	if (vol <= 0.001) {
		p.drawLine(QPointF(c.x() + 3.0, c.y() - 3.2), QPointF(c.x() + 8.0, c.y() + 3.2));
		p.drawLine(QPointF(c.x() + 8.0, c.y() - 3.2), QPointF(c.x() + 3.0, c.y() + 3.2));
	} else {
		p.drawArc(QRectF(c.x() - 1.5, c.y() - 4.2, 7.0, 8.4), -50 * 16, 100 * 16);
		if (vol > 0.45) {
			p.drawArc(QRectF(c.x() - 2.5, c.y() - 7.0, 12.0, 14.0), -50 * 16, 100 * 16);
		}
	}
	p.restore();
}

} // namespace

void ModernPlayerWindow::Show(Window::SessionController *controller) {
	if (!controller || !Settings::instance().playerEnabled()) return;
	const auto host = controller->widget()->bodyWidget();
	if (!host) return;
	if (GlobalPlayerWindow && GlobalPlayerWindow->parentWidget() != host) CloseIfOpen();
	if (!GlobalPlayerWindow) {
		const auto view = new ModernPlayerWindow(host);
		GlobalPlayerWindow = view;
		view->setAttribute(Qt::WA_DeleteOnClose);
		host->sizeValue() | rpl::on_next([=](QSize size) {
			view->resize(size);
		}, view->_lifetime);
		controller->lifetime().add([weak = QPointer<ModernPlayerWindow>(view)] {
			if (weak) weak->close();
		});
	}
	controller->hideLayer(anim::type::instant);
	if (const auto view = GlobalPlayerWindow.data()) {
		view->show();
		view->raise();
		view->setFocus();
	}
}

void ModernPlayerWindow::CloseIfOpen() {
	if (auto view = GlobalPlayerWindow.data()) {
		GlobalPlayerWindow.clear();
		view->close();
	}
}

ModernPlayerWindow::ModernPlayerWindow(QWidget *parent)
: QWidget(parent)
, _animTimer([=] { tickAnimation(); }) {
	setWindowTitle(QStringLiteral("LotusGram Player"));
	setAttribute(Qt::WA_NoMousePropagation);
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	setAttribute(Qt::WA_OpaquePaintEvent, true);

	ComputeAmbientPair(_accent, _ambientPrimary, _ambientSecondary);
	_targetPrimary = _ambientPrimary;
	_targetSecondary = _ambientSecondary;

	if (const auto player = Media::Player::instance()) {
		player->updatedNotifier(
		) | rpl::on_next([=](const Media::Player::TrackState &state) {
			handleTrackState(state);
		}, _lifetime);

		player->trackChanged(
		) | rpl::filter([](AudioMsgId::Type t) {
			return t == AudioMsgId::Type::Song;
		}) | rpl::on_next([=] {
			syncFromPlayer(true);
		}, _lifetime);

		player->playlistChanges(
			AudioMsgId::Type::Song
		) | rpl::on_next([=] {
			refreshQueue();
			update();
		}, _lifetime);

		player->closePlayerRequests(
		) | rpl::on_next([=] {
			close();
		}, _lifetime);
	}

	Core::App().settings().playerRepeatModeValue(
	) | rpl::on_next([=](Media::RepeatMode) {
		update();
	}, _lifetime);

	Core::App().settings().playerOrderModeValue(
	) | rpl::on_next([=](Media::OrderMode) {
		update();
	}, _lifetime);

	Core::App().settings().songVolumeChanges(
	) | rpl::on_next([=](float64) {
		update();
	}, _lifetime);

	syncFromPlayer(true);
}

ModernPlayerWindow::~ModernPlayerWindow() {
	_animTimer.cancel();
}

void ModernPlayerWindow::showEvent(QShowEvent *e) {
	QWidget::showEvent(e);
	_animTimer.callEach(33);
}

void ModernPlayerWindow::hideEvent(QHideEvent *e) {
	QWidget::hideEvent(e);
	_animTimer.cancel();
}

ModernPlayerWindow::Layout ModernPlayerWindow::computeLayout() const {
	Layout l;
	const auto w = double(width());
	const auto h = double(height());
	l.narrow = w < 748.;
	const auto pad = l.narrow ? 12. : 28.;
	const auto leftW = l.narrow ? w - pad : std::clamp(w * .42, 360., 660.);
	const auto leftX = pad;
	const auto contentW = leftW - pad;

	// Header pill
	l.back = QRectF(leftX, 12., 36., 36.);
	l.headerPill = QRectF(leftX + 42., 16., contentW - 84., 30.);

	// Hero Cover (centered in left column)
	const auto availCoverH = std::max(0., h - 357.);
	const auto coverSz = std::min({ contentW - 44., availCoverH, 452. });
	const auto coverX = leftX + (contentW - coverSz) / 2.0;
	const auto coverY = 54.0 + std::max(0.0, (availCoverH - coverSz) / 2.0);
	l.coverRect = QRectF(coverX, coverY, coverSz, coverSz);

	// Metadata row
	auto y = coverY + coverSz + 20.0;
	l.copyBtnRect = QRectF(leftX + contentW - 36.0, y + 6.0, 36.0, 36.0);
	l.titleRect = QRectF(leftX, y, contentW - 46.0, 28.0);
	l.artistRect = QRectF(leftX, y + 27.0, contentW - 46.0, 22.0);
	y += 58.0;

	// MD3 Wavy Seekbar + Time
	l.seekBarRect = QRectF(leftX, y, contentW, 28.0);
	l.timeLeftRect = QRectF(leftX, y + 26.0, 80.0, 16.0);
	l.timeRightRect = QRectF(leftX + contentW - 80.0, y + 26.0, 80.0, 16.0);
	y += 50.0;

	// Transport Controls Row (centered)
	const auto cx = leftX + contentW / 2.0;
	const auto trCenterY = y + 32.0;
	l.playPauseRect = QRectF(cx - 38.0, trCenterY - 29.0, 76.0, 58.0);
	l.prevRect = QRectF(l.playPauseRect.left() - 16.0 - 48.0, trCenterY - 24.0, 48.0, 48.0);
	l.nextRect = QRectF(l.playPauseRect.right() + 16.0, trCenterY - 24.0, 48.0, 48.0);
	l.shuffleRect = QRectF(l.prevRect.left() - 14.0 - 42.0, trCenterY - 21.0, 42.0, 42.0);
	l.repeatRect = QRectF(l.nextRect.right() + 14.0, trCenterY - 21.0, 42.0, 42.0);
	y += 76.0;

	// Bottom Utility Bar (Speed Pill + MD3 Volume Slider)
	const auto utilY = y;
	l.speedRect = QRectF(leftX, utilY, 58.0, 34.0);
	l.muteRect = QRectF(leftX + 76.0, utilY + 2.0, 30.0, 30.0);
	l.volumeBarRect = QRectF(leftX + 112.0, utilY + 4.0, std::max(90.0, contentW - 116.0), 26.0);

	// Right Stage Glass Card
	const auto rightX = l.narrow ? pad : leftX + contentW + 24.;
	const auto rightW = w - rightX - pad;
	const auto top = l.narrow ? 54. : 16.;
	const auto segW = std::min(134., (contentW - 10.) / 2.);
	const auto segY = l.narrow && _panelOpen ? h - 52. : utilY + 48.;
	l.tabLyricsRect = QRectF(cx - segW - 3., segY, segW, 36.);
	l.tabQueueRect = QRectF(cx + 3., segY, segW, 36.);
	l.rightCardRect = QRectF(rightX, top, rightW, (l.narrow ? h - 64. : h - 16.) - top);
	l.rightContentRect = l.rightCardRect.adjusted(10., 12., -10., -12.);

	return l;
}

void ModernPlayerWindow::syncFromPlayer(bool forceTrackReload) {
	const auto player = Media::Player::instance();
	if (!player) {
		return;
	}
	const auto state = player->getState(AudioMsgId::Type::Song);
	if (forceTrackReload) {
		_currentAudioId = AudioMsgId();
	}
	handleTrackState(state);
	refreshQueue();
}

void ModernPlayerWindow::handleTrackState(const Media::Player::TrackState &state) {
	if (state.id.type() != AudioMsgId::Type::Song) {
		return;
	}
	const auto doc = state.id.audio();
	if (!doc) {
		return;
	}
	const auto playing = (state.state == Media::Player::State::Playing
		|| state.state == Media::Player::State::Starting
		|| state.state == Media::Player::State::Resuming);
	if (_playing != playing) _transition = 32;
	_playing = playing;

	const auto freq = (state.frequency > 0) ? state.frequency : 48000;
	_durationMs = (state.length > 0)
		? int64((state.length * 1000LL) / freq)
		: int64(doc->duration());
	if (!_draggingSeek) {
		_positionMs = (state.position > 0)
			? int64((state.position * 1000LL) / freq)
			: int64(0);
	}
	if (state.length > 0 && state.receivedTill > 0) {
		_bufferedRatio = std::clamp(double(state.receivedTill) / double(state.length), 0.0, 1.0);
	} else {
		_bufferedRatio = 1.0;
	}

	const auto trackChanged = (_currentAudioId != state.id);
	if (trackChanged) {
		_currentAudioId = state.id;
		QString title;
		QString artist;
		if (const auto song = doc->song()) {
			title = song->title.trimmed();
			artist = song->performer.trimmed();
		}
		if (title.isEmpty()) {
			const auto formatted = Ui::Text::FormatSongNameFor(doc).string();
			const auto dash = formatted.indexOf(QStringLiteral(" — "));
			if (dash > 0) {
				artist = formatted.left(dash).trimmed();
				title = formatted.mid(dash + 3).trimmed();
			} else {
				title = formatted.trimmed();
			}
		}
		_title = title.isEmpty() ? QStringLiteral("Без названия") : title;
		_artist = artist;
		_trackKey = _artist.toLower() + QStringLiteral("::") + _title.toLower();
		setWindowTitle(_artist.isEmpty()
			? (_title + QStringLiteral(" — LotusGram"))
			: (_artist + QStringLiteral(" — ") + _title + QStringLiteral(" · LotusGram")));

		_playlistTitle = Media::Player::instance()->playlistTitle(AudioMsgId::Type::Song);
		_previousCover = _cover;
		_coverLifetime.destroy();
		_cover = QImage();
		_backdrop = QImage();
		_focusLine = -1.;
		_lastManualLyricsScrollMs = 0;
		_targetAccent = QColor(0xE9, 0x74, 0xB4);
		ComputeAmbientPair(_targetAccent, _targetPrimary, _targetSecondary);
		_lyricsLoaded = false;
		_lyricsLoading = false;
		_lyrics = {};
		_lyricsScrollY = 0.0;
		_lyricsTargetScrollY = 0.0;

		loadCoverForCurrentTrack();
		loadLyricsForCurrentTrack();
		refreshQueue();
		_scene = {};
		_transition = 32;
		update();
	} else {
		const auto l = computeLayout();
		if (!l.narrow || !_panelOpen) update(l.seekBarRect.united(l.timeLeftRect).toAlignedRect());
	}
}

void ModernPlayerWindow::refreshQueue() {
	if (const auto player = Media::Player::instance()) {
		_queue = player->playlistSnapshot(AudioMsgId::Type::Song, 80);
		_playlistTitle = player->playlistTitle(AudioMsgId::Type::Song);
	}
}

void ModernPlayerWindow::loadCoverForCurrentTrack() {
	const auto doc = _currentAudioId.audio();
	_docMedia = nullptr;
	if (doc && doc->hasThumbnail()) {
		_docMedia = doc->createMediaView();
		_docMedia->thumbnailWanted(_currentAudioId.contextId());
		if (const auto thumb = _docMedia->thumbnail()) {
			const auto img = thumb->original();
			if (!img.isNull()) {
				applyCover(img);
				return;
			}
		}
		// Watch downloader finish for embedded cover
		doc->session().downloaderTaskFinished(
		) | rpl::on_next([=, key = _trackKey] {
			if (_trackKey != key || !_cover.isNull() || !_docMedia) {
				return;
			}
			if (const auto thumb = _docMedia->thumbnail()) {
				const auto img = thumb->original();
				if (!img.isNull()) {
					applyCover(img);
				}
			}
		}, _coverLifetime);
	}

	// Fallback to LotusGram server high-res cover lookup (iTunes + Deezer)
	const auto guard = QPointer<ModernPlayerWindow>(this);
	const auto expectedKey = _trackKey;
	ServerClient::instance().fetchTrackCover(
		_artist,
		_title,
		[guard, expectedKey](QImage img, QString) {
			if (guard && guard->_trackKey == expectedKey && !img.isNull()) {
				guard->applyCover(img);
			}
		});
}

void ModernPlayerWindow::applyCover(const QImage &img) {
	_scene = {};
	_transition = 32;
	if (img.isNull()) {
		return;
	}
	if (!_cover.isNull()) _previousCover = _cover;
	_cover = img;
	_reveal = 0.;
	_backdrop = img.scaled(16, 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
		.scaled(240, 240, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	_targetAccent = ExtractAccentColor(img, QColor(0xE9, 0x74, 0xB4));
	ComputeAmbientPair(_targetAccent, _targetPrimary, _targetSecondary);
	update();
}

void ModernPlayerWindow::loadLyricsForCurrentTrack() {
	if (_title.isEmpty()) {
		return;
	}
	_lyricsLoading = true;
	_lyricsLoaded = false;
	const auto guard = QPointer<ModernPlayerWindow>(this);
	const auto expectedKey = _trackKey;
	ServerClient::instance().fetchLyrics(
		_artist,
		_title,
		int(_durationMs / 1000),
		[guard, expectedKey](LyricsResult result) {
			if (!guard || guard->_trackKey != expectedKey) {
				return;
			}
			guard->_lyricsLoading = false;
			guard->_lyricsLoaded = true;
			guard->_lyrics = std::move(result);
			guard->_lyricsScrollY = 0.0;
			guard->_lyricsTargetScrollY = 0.0;
			guard->update();
		});
}

void ModernPlayerWindow::tickAnimation() {
	if (window()->isMinimized()) return;
	const auto layout = computeLayout();
	const auto motion = !anim::Disabled();
	const auto oldScroll = _lyricsScrollY;
	const auto oldFocus = _focusLine;
	const auto oldTab = _tabPosition;
	const auto oldHover = _hoverPlay;
	const auto copied = _copiedFlash;
	if (_playing && motion) _phase += 0.033;
	_reveal = std::min(1., _reveal + 0.085);
	if (_reveal == 1.) _previousCover = QImage();
	_tabPosition += ((_rightTab == RightTab::Queue ? 1. : 0.) - _tabPosition) * .28;
	_hoverPlay += ((computeLayout().playPauseRect.contains(_hoverPos) ? 1. : 0.) - _hoverPlay) * .25;

	const auto targetMorph = _playing ? 1.0 : 0.0;
	_playMorph += (targetMorph - _playMorph) * 0.18;

	const auto targetScale = _playing ? 1.0 : 0.91;
	_coverScale += (targetScale - _coverScale) * 0.14;

	const auto targetWave = (_playing && !_draggingSeek) ? 1.0 : 0.0;
	_waveAmp += (targetWave - _waveAmp) * 0.16;

	const auto targetDrag = _draggingSeek ? 1.0 : 0.0;
	_seekDragFactor += (targetDrag - _seekDragFactor) * 0.25;

	_accent = LerpColor(_accent, _targetAccent, 0.08);
	_ambientPrimary = LerpColor(_ambientPrimary, _targetPrimary, 0.06);
	_ambientSecondary = LerpColor(_ambientSecondary, _targetSecondary, 0.06);

	if (_copiedTicks > 0 && --_copiedTicks == 0) {
		_copiedFlash = false;
	}

	// Smooth auto-scroll lyrics to active line
	if (_rightTab == RightTab::Lyrics && _lyrics.hasSynced()) {
		const auto nowMs = ServerClient::nowMonotonicMs();
		if ((nowMs - _lastManualLyricsScrollMs) > 3000) {
			const auto livePos = _positionMs + 220;
			auto activeIdx = 0;
			for (int i = 0; i < int(_lyrics.syncedLines.size()); ++i) {
				if (_lyrics.syncedLines[i].timeMs <= livePos) {
					activeIdx = i;
				} else {
					break;
				}
			}
			_focusLine = motion ? _focusLine + (activeIdx - _focusLine) * .24 : activeIdx;
			const auto lineH = 54.0;
			_lyricsTargetScrollY = std::max(
				0.0,
				activeIdx * lineH - layout.rightContentRect.height() * 0.44);
		}
		_lyricsScrollY += (_lyricsTargetScrollY - _lyricsScrollY) * 0.14;
	}

	if (!motion) {
		_reveal = 1.;
		_previousCover = {};
		_playMorph = targetMorph;
		_waveAmp = targetWave;
		_coverScale = targetScale;
		_tabPosition = (_rightTab == RightTab::Queue) ? 1. : 0.;
		_lyricsScrollY = _lyricsTargetScrollY;
	}
	if (_transition > 0) {
		_transition = motion ? _transition - 1 : 0;
		update();
		return;
	}
	if (!layout.narrow || !_panelOpen) {
		if ((_playing && motion) || _draggingSeek) update(layout.seekBarRect.toAlignedRect());
		if (std::abs(oldHover - _hoverPlay) > .001) update(layout.playPauseRect.adjusted(-8,-8,8,8).toAlignedRect());
		if (copied != _copiedFlash) update(layout.copyBtnRect.toAlignedRect());
	}
	if (std::abs(oldTab - _tabPosition) > .0001) {
		update(layout.tabLyricsRect.united(layout.tabQueueRect).toAlignedRect());
	}
	if (layout.narrow && !_panelOpen) return;
	if (_rightTab == RightTab::Queue) {
		if (_playing && motion) {
			for (const auto &[row, index] : _queueHitRects) {
				if (index >= 0 && index < int(_queue.size()) && _queue[index].isCurrent) {
					update(QRectF(row.left(), row.top(), 40., row.height()).toAlignedRect());
					break;
				}
			}
		}
	} else if (std::abs(oldScroll - _lyricsScrollY) > .02 || std::abs(oldFocus - _focusLine) > .0001) {
		update(layout.rightCardRect.toAlignedRect());
	} else if (_playing && motion && _lyrics.hasSynced()) {
		const auto y = layout.rightContentRect.top() + 18. + std::round(_focusLine) * 54. - _lyricsScrollY;
		update(QRectF(layout.rightContentRect.left(), y, layout.rightContentRect.width(), 54.).toAlignedRect());
	}
}

void ModernPlayerWindow::paintEvent(QPaintEvent *e) {
	QPainter p(this);
	PainterHighQualityEnabler hq(p);
	const auto l = computeLayout();
	// Freeze the expensive atmospheric layers until the artwork or size changes.
	const auto pixels = size() * devicePixelRatioF();
	if (_scene.size() != pixels) {
		_scene = QImage(pixels, QImage::Format_RGB32);
		_scene.setDevicePixelRatio(devicePixelRatioF());
		QPainter cache(&_scene);
		paintBackground(cache);
	}
	p.drawImage(QPoint(), _scene);
	p.setClipRegion(e->region());
	if ((!l.narrow || !_panelOpen) && (l.narrow || e->rect().left() < l.rightCardRect.left())) {
		p.save();
		paintLeftStage(p, l);
		p.restore();
	}
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(255,255,255, l.back.contains(_hoverPos) ? 58 : 26));
	p.drawEllipse(l.back);
	const auto c = l.back.center();
	p.setPen(QPen(Qt::white, 2., Qt::SolidLine, Qt::RoundCap));
	p.drawLine(c + QPointF(-6,-3), c + QPointF(0,3));
	p.drawLine(c + QPointF(0,3), c + QPointF(6,-3));
	if (e->rect().intersects(l.rightCardRect.toAlignedRect())
		|| e->rect().intersects(l.tabLyricsRect.united(l.tabQueueRect).toAlignedRect())) {
		paintRightStage(p, l);
	}
}

void ModernPlayerWindow::paintBackground(QPainter &p) const {
	const auto w = double(width());
	const auto h = double(height());
	const QRectF full(0, 0, w, h);

	// Base vertical gradient
	QLinearGradient baseGrad(0, 0, 0, h);
	baseGrad.setColorAt(0.0, LerpColor(QColor(0x0C, 0x0D, 0x10), _targetPrimary, 0.72));
	baseGrad.setColorAt(1.0, QColor(0x0A, 0x0B, 0x0F));
	p.fillRect(full, baseGrad);

	if (Settings::instance().liquidGlassEnabled() && !_backdrop.isNull()) {
		p.save();
		p.setOpacity(.48);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawImage(full, _backdrop);
		p.restore();
		p.fillRect(full, QColor(7, 9, 18, 88));
	}

	// Top Ambient Glow
	{
		const auto gx = w * 0.26;
		const auto gy = h * 0.28;
		const auto r = std::max(w, h) * 0.56;
		QRadialGradient g(gx, gy, r);
		auto c1 = _targetPrimary.lighter(135);
		c1.setAlpha(125);
		auto c2 = _targetPrimary;
		c2.setAlpha(0);
		g.setColorAt(0.0, c1);
		g.setColorAt(1.0, c2);
		p.fillRect(full, g);
	}

	// Bottom-Right Ambient Glow
	{
		const auto gx = w * 0.74;
		const auto gy = h * 0.76;
		const auto r = std::max(w, h) * 0.52;
		QRadialGradient g(gx, gy, r);
		auto c1 = _targetSecondary.lighter(130);
		c1.setAlpha(115);
		auto c2 = _targetSecondary;
		c2.setAlpha(0);
		g.setColorAt(0.0, c1);
		g.setColorAt(1.0, c2);
		p.fillRect(full, g);
	}
}

void ModernPlayerWindow::paintLeftStage(QPainter &p, const Layout &l) const {
	if (p.clipRegion().intersects(QRect(0, 0, width(), int(l.seekBarRect.top())))) {
		// 1. Header Pill
		{
			auto hf = font();
			hf.setPixelSize(12);
			hf.setBold(true);
			p.setFont(hf);
			const auto fm = QFontMetricsF(hf);
			const auto text = _playlistTitle
				+ (_queue.size() > 1
					? QStringLiteral("  ·  %1").arg(_queue.size())
					: QString());
			const auto pillW = std::min(l.headerPill.width(), fm.horizontalAdvance(text) + 32.0);
			const QRectF pill(
				l.headerPill.center().x() - pillW / 2.0,
				l.headerPill.top(),
				pillW,
				28.0);
			p.setBrush(QColor(255, 255, 255, 22));
			p.setPen(QPen(QColor(255, 255, 255, 36), 1.0));
			p.drawRoundedRect(pill, 14.0, 14.0);
			p.setPen(QColor(255, 255, 255, 215));
			p.drawText(
				pill.adjusted(14, 0, -14, 0),
				Qt::AlignCenter,
				fm.elidedText(text, Qt::ElideRight, pill.width() - 28.0));
		}

		// 2. Hero Album Cover with Ambient Shadow & Play Scale
		{
			const auto center = l.coverRect.center();
			const auto ease = 1. - std::pow(1. - _reveal, 3.);
			const auto sz = l.coverRect.width() * _coverScale * (.955 + .045 * ease);
			const QRectF cr(center.x() - sz / 2.0, center.y() - sz / 2.0, sz, sz);

			// Soft accent halo behind cover
			QRadialGradient halo(center, sz * 0.72);
			auto hc = _accent;
			hc.setAlpha(_playing ? 78 : 36);
			halo.setColorAt(0.45, hc);
			halo.setColorAt(1.0, QColor(0, 0, 0, 0));
			p.setPen(Qt::NoPen);
			p.setBrush(halo);
			p.drawEllipse(center, sz * 0.72, sz * 0.72);

			// Rounded Squircle Cover
			p.save();
			QPainterPath clip;
			clip.addRoundedRect(cr, 24.0, 24.0);
			p.setClipPath(clip);
			if (!_cover.isNull()) {
				p.setRenderHint(QPainter::SmoothPixmapTransform);
				const auto draw = [&](const QImage &img) {
					const auto side = std::min(img.width(), img.height());
					p.drawImage(cr, img, QRect((img.width()-side)/2, (img.height()-side)/2, side, side));
				};
				if (!_previousCover.isNull()) draw(_previousCover);
				p.setOpacity(ease);
				draw(_cover);
			} else {
				QLinearGradient ph(cr.topLeft(), cr.bottomRight());
				ph.setColorAt(0.0, QColor(0x28, 0x2B, 0x38));
				ph.setColorAt(1.0, QColor(0x14, 0x15, 0x1B));
				p.fillRect(cr, ph);
				auto nf = font();
				nf.setPixelSize(68);
				p.setFont(nf);
				p.setPen(QColor(255, 255, 255, 72));
				p.drawText(cr, Qt::AlignCenter, QStringLiteral("♫"));
			}
			p.restore();

			p.setPen(QPen(QColor(255, 255, 255, 48), 1.2));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(cr, 24.0, 24.0);
		}

		// 3. Title, Artist & Copy Track Pill Button
		{
			auto tf = font();
			tf.setPixelSize(21);
			tf.setBold(true);
			p.setFont(tf);
			p.setPen(Qt::white);
			p.drawText(
				l.titleRect,
				Qt::AlignLeft | Qt::AlignVCenter,
				QFontMetricsF(tf).elidedText(
					_title.isEmpty() ? QStringLiteral("Нет активного трека") : _title,
					Qt::ElideRight,
					l.titleRect.width()));

			auto af = font();
			af.setPixelSize(14);
			p.setFont(af);
			p.setPen(QColor(255, 255, 255, 178));
			p.drawText(
				l.artistRect,
				Qt::AlignLeft | Qt::AlignVCenter,
				QFontMetricsF(af).elidedText(
					_artist.isEmpty() ? QStringLiteral("LotusGram Audio") : _artist,
					Qt::ElideRight,
					l.artistRect.width()));

			// Copy button
			const auto overCopy = l.copyBtnRect.contains(_hoverPos);
			p.setBrush(QColor(255, 255, 255, overCopy ? 46 : 24));
			p.setPen(QPen(QColor(255, 255, 255, 38), 1.0));
			p.drawRoundedRect(l.copyBtnRect, 12.0, 12.0);
			auto cf = font();
			cf.setPixelSize(13);
			cf.setBold(true);
			p.setFont(cf);
			p.setPen(_copiedFlash ? _accent.lighter(130) : Qt::white);
			p.drawText(l.copyBtnRect, Qt::AlignCenter, _copiedFlash ? QStringLiteral("✓") : QStringLiteral("⧉"));
		}

	}
	// 4. MD3 Expressive Wavy Seekbar + Vertical Pill Thumb
	{
		const auto barLeft = l.seekBarRect.left() + 4.0;
		const auto barRight = l.seekBarRect.right() - 4.0;
		const auto barW = std::max(1.0, barRight - barLeft);
		const auto barY = l.seekBarRect.center().y();
		const auto ratio = _draggingSeek
			? _dragSeekRatio
			: ((_durationMs > 0)
				? std::clamp(double(_positionMs) / double(_durationMs), 0.0, 1.0)
				: 0.0);
		const auto thumbX = barLeft + barW * ratio;
		const auto trackH = 3.4 + 1.4 * _seekDragFactor;

		// Unplayed track
		p.setPen(QPen(QColor(255, 255, 255, 48), trackH, Qt::SolidLine, Qt::RoundCap));
		const auto rest = thumbX + 8.;
		if (barRight > rest) p.drawLine(QPointF(rest, barY), QPointF(barRight, barY));

		// Buffered track
		if (barLeft + barW * _bufferedRatio > rest && _bufferedRatio < 0.995) {
			p.setPen(QPen(QColor(255, 255, 255, 84), trackH, Qt::SolidLine, Qt::RoundCap));
			p.drawLine(QPointF(rest, barY), QPointF(barLeft + barW * _bufferedRatio, barY));
		}

		// Played wavy line
		if (thumbX > barLeft + 8.0) {
			QPainterPath wave;
			const auto len = thumbX - barLeft - 8.;
			const auto steps = std::max(14, int(len / 2.2));
			const auto amp = 2.7 * _waveAmp;
			for (int i = 0; i <= steps; ++i) {
				const auto t = double(i) / steps;
				const auto x = barLeft + len * t;
				const auto edge = std::min(len * 0.28, 10.0);
				const auto dStart = (edge > 0.1) ? std::clamp((x - barLeft) / edge, 0.0, 1.0) : 1.0;
				const auto dEnd = (edge > 0.1) ? std::clamp((thumbX - 8. - x) / edge, 0.0, 1.0) : 1.0;
				const auto dy = amp * dStart * dEnd * std::sin((x - barLeft) * (2.0 * kPi / 26.0) - _phase * 4.4);
				if (i == 0) wave.moveTo(x, barY + dy);
				else wave.lineTo(x, barY + dy);
			}
			const auto activeColor = LerpColor(_accent, Qt::white, 0.44);
			p.setPen(QPen(activeColor, trackH + 0.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.setBrush(Qt::NoBrush);
			p.drawPath(wave);
		}

		// Vertical Pill Thumb
		const auto hoverSeek = l.seekBarRect.contains(_hoverPos) || _draggingSeek;
		const auto thumbW = hoverSeek ? 5.2 : 4.0;
		const auto thumbH = hoverSeek ? 21.0 : 16.0;
		if (hoverSeek) {
			auto glow = _accent;
			glow.setAlpha(95);
			p.setPen(Qt::NoPen);
			p.setBrush(glow);
			p.drawRoundedRect(
				QRectF(thumbX - thumbW - 2.0, barY - thumbH / 2.0 - 2.0, (thumbW + 2.0) * 2.0, thumbH + 4.0),
				thumbW + 2.0,
				thumbW + 2.0);
		}
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		p.drawRoundedRect(
			QRectF(thumbX - thumbW / 2.0, barY - thumbH / 2.0, thumbW, thumbH),
			thumbW / 2.0,
			thumbW / 2.0);

		// Timestamps
		auto tmFont = font();
		tmFont.setPixelSize(11);
		tmFont.setBold(true);
		p.setFont(tmFont);
		p.setPen(QColor(255, 255, 255, 155));
		const auto shownPos = _draggingSeek ? int64(_dragSeekRatio * _durationMs) : _positionMs;
		p.drawText(l.timeLeftRect, Qt::AlignLeft | Qt::AlignVCenter, FormatTimeMs(shownPos));
		p.drawText(
			l.timeRightRect,
			Qt::AlignRight | Qt::AlignVCenter,
			(_durationMs > 0) ? FormatTimeMs(_durationMs) : QStringLiteral("--:--"));
	}

	if (p.clipBoundingRect().bottom() < l.playPauseRect.top() - 6.) return;
	// 5. MD3 Transport Controls Row
	{
		const auto shuffleOn = (Core::App().settings().playerOrderMode() == Media::OrderMode::Shuffle);
		const auto repeatMode = Core::App().settings().playerRepeatMode();

		// Shuffle
		const auto overShuffle = l.shuffleRect.contains(_hoverPos);
		if (overShuffle) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(255, 255, 255, 26));
			p.drawEllipse(l.shuffleRect);
		}
		DrawShuffleIcon(
			p,
			l.shuffleRect,
			shuffleOn ? Qt::white : QColor(255, 255, 255, 130));
		if (shuffleOn) {
			p.setPen(Qt::NoPen);
			p.setBrush(_accent.lighter(130));
			p.drawEllipse(QPointF(l.shuffleRect.center().x(), l.shuffleRect.bottom() - 4.0), 2.5, 2.5);
		}

		// Previous
		const auto overPrev = l.prevRect.contains(_hoverPos);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, overPrev ? 56 : 36));
		p.drawEllipse(l.prevRect);
		DrawSkipIcon(p, l.prevRect, false, Qt::white);

		// Morphing Play/Pause Squircle
		const auto overPlay = l.playPauseRect.contains(_hoverPos);
		const auto insetX = (1.0 - _playMorph) * 6.0;
		const auto radius = Settings::instance().materialEnabled() ? 29. - _playMorph * 11. : 29.;
		p.save();
		const auto pivot = l.playPauseRect.center();
		p.translate(pivot);
		p.scale(1. + .065 * _hoverPlay, 1. + .065 * _hoverPlay);
		p.translate(-pivot);
		const QRectF ppRect = l.playPauseRect.adjusted(insetX, 0.0, -insetX, 0.0);
		auto ppFill = LerpColor(QColor(255, 255, 255, 58), _accent, _playMorph);
		if (overPlay) {
			ppFill = ppFill.lighter(112);
		}
		ppFill.setAlpha(235);
		p.setBrush(ppFill);
		p.setPen(QPen(QColor(255, 255, 255, 55), 1.0));
		p.drawRoundedRect(ppRect, radius, radius);

		// Play / Pause glyph
		const auto c = ppRect.center();
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		if (_playing) {
			p.drawRoundedRect(QRectF(c.x() - 7.5, c.y() - 9.5, 5.2, 19.0), 2.4, 2.4);
			p.drawRoundedRect(QRectF(c.x() + 2.3, c.y() - 9.5, 5.2, 19.0), 2.4, 2.4);
		} else {
			QPainterPath tri;
			tri.moveTo(c.x() - 5.5, c.y() - 10.0);
			tri.lineTo(c.x() + 9.5, c.y());
			tri.lineTo(c.x() - 5.5, c.y() + 10.0);
			tri.closeSubpath();
			p.drawPath(tri);
		}

		p.restore();

		// Next
		const auto overNext = l.nextRect.contains(_hoverPos);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, overNext ? 56 : 36));
		p.drawEllipse(l.nextRect);
		DrawSkipIcon(p, l.nextRect, true, Qt::white);

		// Repeat
		const auto overRepeat = l.repeatRect.contains(_hoverPos);
		if (overRepeat) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(255, 255, 255, 26));
			p.drawEllipse(l.repeatRect);
		}
		const auto repeatActive = (repeatMode != Media::RepeatMode::None);
		DrawRepeatIcon(
			p,
			l.repeatRect,
			repeatMode,
			repeatActive ? Qt::white : QColor(255, 255, 255, 130));
		if (repeatActive) {
			p.setPen(Qt::NoPen);
			p.setBrush(_accent.lighter(130));
			p.drawEllipse(QPointF(l.repeatRect.center().x(), l.repeatRect.bottom() - 4.0), 2.5, 2.5);
		}
	}

	// 6. Bottom Utility Bar: Speed Pill + MD3 Volume Slider
	{
		const auto speed = Core::App().settings().audioPlaybackSpeed(false);
		const auto overSpeed = l.speedRect.contains(_hoverPos);
		p.setBrush(QColor(255, 255, 255, overSpeed ? 44 : 20));
		p.setPen(QPen(QColor(255, 255, 255, 92), 1.1));
		p.drawRoundedRect(l.speedRect, 17.0, 17.0);
		auto sf = font();
		sf.setPixelSize(12);
		sf.setBold(true);
		p.setFont(sf);
		p.setPen(Qt::white);
		p.drawText(l.speedRect, Qt::AlignCenter, FormatSpeedLabel(speed));

		// Volume Mute Icon + Slider
		const auto vol = std::clamp(double(Core::App().settings().songVolume()), 0.0, 1.0);
		const auto overMute = l.muteRect.contains(_hoverPos);
		if (overMute) {
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(255, 255, 255, 26));
			p.drawEllipse(l.muteRect);
		}
		DrawVolumeIcon(p, l.muteRect, vol, QColor(255, 255, 255, 215));

		const auto vLeft = l.volumeBarRect.left() + 4.0;
		const auto vRight = l.volumeBarRect.right() - 4.0;
		const auto vW = std::max(1.0, vRight - vLeft);
		const auto vY = l.volumeBarRect.center().y();
		const auto vX = vLeft + vW * vol;

		p.setPen(QPen(QColor(255, 255, 255, 45), 4.0, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(QPointF(vLeft, vY), QPointF(vRight, vY));
		if (vX > vLeft + 1.0) {
			p.setPen(QPen(LerpColor(_accent, Qt::white, 0.45), 4.2, Qt::SolidLine, Qt::RoundCap));
			p.drawLine(QPointF(vLeft, vY), QPointF(vX, vY));
		}
		const auto hoverVol = l.volumeBarRect.contains(_hoverPos) || _draggingVolume;
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		p.drawEllipse(QPointF(vX, vY), hoverVol ? 6.5 : 5.0, hoverVol ? 6.5 : 5.0);
	}
}

void ModernPlayerWindow::paintRightStage(QPainter &p, const Layout &l) const {
	const auto glass = Settings::instance().liquidGlassEnabled();
	const auto material = Settings::instance().materialEnabled();
	const auto card = l.rightCardRect;
	if (!l.narrow || _panelOpen) {
		const auto radius = material ? 32. : 18.;
		QLinearGradient surface(card.topLeft(), card.bottomRight());
		surface.setColorAt(0., glass ? QColor(255,255,255,30) : LerpColor(QColor(21,22,30), _accent, .14));
		surface.setColorAt(.55, glass ? QColor(9,12,22,102) : QColor(21,22,30));
		surface.setColorAt(1., glass ? QColor(255,255,255,12) : QColor(18,19,26));
		QLinearGradient rim(card.topLeft(), card.bottomRight());
		rim.setColorAt(0., QColor(255,255,255,glass ? 125 : 25));
		rim.setColorAt(.56, QColor(255,255,255,10));
		rim.setColorAt(1., QColor(255,255,255,glass ? 58 : 20));
		p.setBrush(surface);
		p.setPen(QPen(QBrush(rim), 1.));
		p.drawRoundedRect(card, radius, radius);
	}
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0,0,0,55));
	p.drawRoundedRect(l.tabLyricsRect.united(l.tabQueueRect), 18., 18.);
	auto indicator = l.tabLyricsRect;
	indicator.translate(_tabPosition * (l.tabQueueRect.x()-indicator.x()), 0.);
	p.setBrush(LerpColor(_accent, Qt::white, .65));
	p.drawRoundedRect(indicator, 18., 18.);
	auto drawTab = [&](const QRectF &r, const QString &label, bool active) {
		const auto hover = r.contains(_hoverPos);
		auto tf = font();
		tf.setPixelSize(13);
		tf.setBold(true);
		p.setFont(tf);
		p.setPen((active == ((_tabPosition > .5) == (_rightTab == RightTab::Queue))) ? QColor(18,20,28) : QColor(255,255,255,hover ? 255 : 195));
		p.drawText(r, Qt::AlignCenter, label);
	};
	drawTab(l.tabLyricsRect, QStringLiteral("Текст песни"), _rightTab == RightTab::Lyrics);
	drawTab(
		l.tabQueueRect,
		_queue.empty()
			? QStringLiteral("Очередь")
			: QStringLiteral("Очередь (%1)").arg(_queue.size()),
		_rightTab == RightTab::Queue);

	if ((l.narrow && !_panelOpen) || !p.clipBoundingRect().intersects(card)) return;
	p.save();
	QPainterPath clip;
	clip.addRoundedRect(l.rightContentRect, 14.0, 14.0);
	p.setClipPath(clip, Qt::IntersectClip);
	if (_rightTab == RightTab::Lyrics) {
		paintLyrics(p, l.rightContentRect);
	} else {
		paintQueue(p, l.rightContentRect);
	}
	p.restore();
}

void ModernPlayerWindow::paintLyrics(QPainter &p, const QRectF &area) const {
	_lyricHitRects.clear();
	auto lf = font();

	if (_lyricsLoading) {
		lf.setPixelSize(14);
		lf.setBold(true);
		p.setFont(lf);
		p.setPen(QColor(255, 255, 255, 165));
		p.drawText(area, Qt::AlignCenter, QStringLiteral("Ищем синхронизированный текст..."));
		return;
	}
	if (_lyrics.hasSynced()) {
		const auto livePos = _positionMs + 220;
		auto activeIdx = -1;
		for (int i = 0; i < int(_lyrics.syncedLines.size()); ++i) {
			if (_lyrics.syncedLines[i].timeMs <= livePos) {
				activeIdx = i;
			} else {
				break;
			}
		}
		const auto lineH = 54.0;
		const auto activeTint = LerpColor(_accent, Qt::white, 0.72);
		for (int i = 0; i < int(_lyrics.syncedLines.size()); ++i) {
			const auto top = area.top() + 18.0 + i * lineH - _lyricsScrollY;
			if (top + lineH < area.top() - 10.0 || top > area.bottom() + 10.0) {
				continue;
			}
			const auto inset = std::max(10., (area.width() - 760.) * .5);
			const QRectF r(area.left() + inset, top, area.width() - 2*inset, lineH - 4.0);
			_lyricHitRects.push_back({ r, _lyrics.syncedLines[i].timeMs });

			const auto isActive = (i == activeIdx);
			const auto isHover = r.contains(_hoverPos);
			if (isActive || isHover) {
				auto bg = isActive ? _accent : QColor(255, 255, 255);
				bg.setAlpha(isActive ? 42 : 18);
				p.setPen(Qt::NoPen);
				p.setBrush(bg);
				p.drawRoundedRect(r, 12.0, 12.0);
			}
			const auto focus = anim::Disabled() ? double(isActive) : std::max(0., 1. - std::abs(_focusLine - i));
			lf.setPixelSize(int(std::clamp(area.width() / 35., 15., 20.) + focus * 3.));
			lf.setBold(isActive || isHover);
			p.setFont(lf);
			p.setPen(isActive
				? QColor(255,255,255,175)
				: (i < activeIdx
					? QColor(255, 255, 255, 108)
					: QColor(255, 255, 255, 168)));
			const auto textRect = r.adjusted(12. + focus * 5., 1., -12., -1.);
			const auto &line = _lyrics.syncedLines[i];
			const auto flags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap;
			p.drawText(textRect, flags, line.text);
			if (isActive && !anim::Disabled()) {
				// LRC timestamps describe lines, so interpolate the light across the line.
				const auto end = i + 1 < int(_lyrics.syncedLines.size())
					? _lyrics.syncedLines[i + 1].timeMs : _durationMs;
				const auto t = std::clamp(double(livePos - line.timeMs)
					/ std::max(1., double(end - line.timeMs)), 0., 1.);
				const auto span = std::min(textRect.width(), QFontMetricsF(lf).horizontalAdvance(line.text));
				const auto edge = textRect.left() + t * (span + 38.);
				QLinearGradient light(edge - 38., 0., edge, 0.);
				light.setColorAt(0., activeTint);
				light.setColorAt(.55, Qt::white);
				light.setColorAt(1., Qt::transparent);
				p.setPen(QPen(QBrush(light), 1.));
				p.drawText(textRect, flags, line.text);
			}
		}
		return;
	}
	if (!_lyrics.plainLyrics.isEmpty()) {
		lf.setPixelSize(14);
		lf.setBold(false);
		p.setFont(lf);
		p.setPen(QColor(255, 255, 255, 220));
		const auto lines = _lyrics.plainLyrics.split('\n');
		const auto lineH = 26.0;
		for (int i = 0; i < lines.size(); ++i) {
			const auto top = area.top() + 14.0 + i * lineH - _lyricsScrollY;
			if (top + lineH < area.top() || top > area.bottom()) {
				continue;
			}
			p.drawText(
				QRectF(area.left() + 16.0, top, area.width() - 32.0, lineH),
				Qt::AlignLeft | Qt::AlignVCenter,
				lines[i]);
		}
		return;
	}
	lf.setPixelSize(14);
	lf.setBold(true);
	p.setFont(lf);
	p.setPen(QColor(255, 255, 255, 145));
	p.drawText(area, Qt::AlignCenter, QStringLiteral("Текст для этого трека не найден"));
}

void ModernPlayerWindow::paintQueue(QPainter &p, const QRectF &area) const {
	_queueHitRects.clear();
	if (_queue.empty()) {
		auto ef = font();
		ef.setPixelSize(14);
		ef.setBold(true);
		p.setFont(ef);
		p.setPen(QColor(255, 255, 255, 145));
		p.drawText(area, Qt::AlignCenter, QStringLiteral("Очередь воспроизведения пуста"));
		return;
	}

	const auto rowH = 54.0;
	for (int i = 0; i < int(_queue.size()); ++i) {
		const auto &item = _queue[i];
		const auto top = area.top() + 6.0 + i * rowH - _queueScrollY;
		if (top + rowH < area.top() - 10.0 || top > area.bottom() + 10.0) {
			continue;
		}
		const QRectF r(area.left() + 6.0, top, area.width() - 12.0, rowH - 6.0);
		_queueHitRects.push_back({ r, i });

		const auto hover = r.contains(_hoverPos);
		if (item.isCurrent || hover) {
			auto bg = item.isCurrent ? _accent : QColor(255, 255, 255);
			bg.setAlpha(item.isCurrent ? 64 : 22);
			p.setPen(item.isCurrent
				? QPen(QColor(_accent.red(), _accent.green(), _accent.blue(), 150), 1.0)
				: Qt::NoPen);
			p.setBrush(bg);
			p.drawRoundedRect(r, 14.0, 14.0);
		}

		// Left indicator (equalizer for current, track index otherwise)
		const QRectF idxRect(r.left() + 10.0, r.top(), 26.0, r.height());
		if (item.isCurrent) {
			p.setPen(Qt::NoPen);
			p.setBrush(Qt::white);
			const auto baseY = idxRect.center().y() + 6.0;
			for (int b = 0; b < 3; ++b) {
				const auto bh = _playing
					? (4.0 + 8.0 * (0.5 + 0.5 * std::sin(_phase * 5.0 + b * 1.4)))
					: 5.0;
				p.drawRoundedRect(
					QRectF(idxRect.left() + 4.0 + b * 5.0, baseY - bh, 3.0, bh),
					1.5,
					1.5);
			}
		} else {
			auto nf = font();
			nf.setPixelSize(12);
			nf.setBold(true);
			p.setFont(nf);
			p.setPen(QColor(255, 255, 255, 120));
			p.drawText(idxRect, Qt::AlignCenter, QString::number(i + 1));
		}

		// Title & Artist
		const auto textLeft = r.left() + 42.0;
		const auto textW = std::max(40.0, r.width() - 96.0);
		auto tf = font();
		tf.setPixelSize(13);
		tf.setBold(true);
		p.setFont(tf);
		p.setPen(item.isCurrent ? Qt::white : QColor(255, 255, 255, 232));
		p.drawText(
			QRectF(textLeft, r.top() + 7.0, textW, 18.0),
			Qt::AlignLeft | Qt::AlignVCenter,
			QFontMetricsF(tf).elidedText(item.title, Qt::ElideRight, textW));

		auto af = font();
		af.setPixelSize(11);
		p.setFont(af);
		p.setPen(QColor(255, 255, 255, 148));
		p.drawText(
			QRectF(textLeft, r.top() + 25.0, textW, 16.0),
			Qt::AlignLeft | Qt::AlignVCenter,
			QFontMetricsF(af).elidedText(
				item.artist.isEmpty() ? QStringLiteral("LotusGram") : item.artist,
				Qt::ElideRight,
				textW));

		// Duration
		auto df = font();
		df.setPixelSize(11);
		p.setFont(df);
		p.setPen(QColor(255, 255, 255, 130));
		p.drawText(
			QRectF(r.right() - 48.0, r.top(), 40.0, r.height()),
			Qt::AlignRight | Qt::AlignVCenter,
			FormatTimeMs(int64(item.durationSec) * 1000));
	}
}

void ModernPlayerWindow::mousePressEvent(QMouseEvent *e) {
	if (e->button() != Qt::LeftButton) {
		return;
	}
	const auto pt = e->position();
	const auto l = computeLayout();
	if (l.narrow && _panelOpen) return;
	if (l.seekBarRect.adjusted(-4, -6, 4, 6).contains(pt) && _durationMs > 0) {
		_draggingSeek = true;
		if (const auto player = Media::Player::instance()) {
			player->startSeeking(AudioMsgId::Type::Song);
		}
		const auto ratio = std::clamp(
			(pt.x() - (l.seekBarRect.left() + 4.0)) / std::max(1.0, l.seekBarRect.width() - 8.0),
			0.0,
			1.0);
		seekToRatio(ratio, false);
		return;
	}
	if (l.volumeBarRect.adjusted(-4, -6, 4, 6).contains(pt)) {
		_draggingVolume = true;
		const auto ratio = std::clamp(
			(pt.x() - (l.volumeBarRect.left() + 4.0)) / std::max(1.0, l.volumeBarRect.width() - 8.0),
			0.0,
			1.0);
		setVolumeRatio(ratio);
		return;
	}
}

void ModernPlayerWindow::mouseMoveEvent(QMouseEvent *e) {
	const auto old = _hoverPos;
	_hoverPos = e->position();
	const auto l = computeLayout();
	if (_draggingSeek) {
		const auto ratio = std::clamp(
			(_hoverPos.x() - (l.seekBarRect.left() + 4.0)) / std::max(1.0, l.seekBarRect.width() - 8.0),
			0.0,
			1.0);
		seekToRatio(ratio, false);
		return;
	}
	if (_draggingVolume) {
		const auto ratio = std::clamp(
			(_hoverPos.x() - (l.volumeBarRect.left() + 4.0)) / std::max(1.0, l.volumeBarRect.width() - 8.0),
			0.0,
			1.0);
		setVolumeRatio(ratio);
		return;
	}
	const auto clickable = l.back.contains(_hoverPos) || l.playPauseRect.contains(_hoverPos)
		|| l.prevRect.contains(_hoverPos)
		|| l.nextRect.contains(_hoverPos)
		|| l.shuffleRect.contains(_hoverPos)
		|| l.repeatRect.contains(_hoverPos)
		|| l.speedRect.contains(_hoverPos)
		|| l.muteRect.contains(_hoverPos)
		|| l.copyBtnRect.contains(_hoverPos)
		|| l.seekBarRect.contains(_hoverPos)
		|| l.volumeBarRect.contains(_hoverPos)
		|| l.tabLyricsRect.contains(_hoverPos)
		|| l.tabQueueRect.contains(_hoverPos)
		|| l.rightContentRect.contains(_hoverPos);
	setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
	const auto invalidate = [&](QPointF pt) {
		if (l.rightContentRect.contains(pt)) {
			update(QRectF(l.rightContentRect.left(), pt.y() - 64., l.rightContentRect.width(), 128.).toAlignedRect());
		} else {
			update(QRectF(pt.x() - 150., pt.y() - 76., 300., 152.).toAlignedRect());
		}
	};
	invalidate(old);
	invalidate(_hoverPos);
}

void ModernPlayerWindow::mouseReleaseEvent(QMouseEvent *e) {
	if (e->button() != Qt::LeftButton) {
		return;
	}
	const auto pt = e->position();
	const auto l = computeLayout();
	if (_draggingSeek) {
		_draggingSeek = false;
		const auto ratio = std::clamp(
			(pt.x() - (l.seekBarRect.left() + 4.0)) / std::max(1.0, l.seekBarRect.width() - 8.0),
			0.0,
			1.0);
		seekToRatio(ratio, true);
		return;
	}
	if (_draggingVolume) {
		_draggingVolume = false;
		Core::App().saveSettingsDelayed();
		return;
	}

	const auto player = Media::Player::instance();
	if (l.back.contains(pt)) {
		if (l.narrow && _panelOpen) { _panelOpen = false; update(); }
		else close();
		return;
	}
	if (l.tabLyricsRect.contains(pt) || l.tabQueueRect.contains(pt)) {
		_panelOpen = true;
		_rightTab = l.tabLyricsRect.contains(pt) ? RightTab::Lyrics : RightTab::Queue;
		if (_rightTab == RightTab::Queue) refreshQueue();
		update();
		return;
	}
	if (!l.narrow || !_panelOpen) {
		if (l.playPauseRect.contains(pt)) {
			if (player) player->playPause(AudioMsgId::Type::Song);
		} else if (l.prevRect.contains(pt)) {
			if (player) player->previous(AudioMsgId::Type::Song);
		} else if (l.nextRect.contains(pt)) {
			if (player) player->next(AudioMsgId::Type::Song);
		} else if (l.shuffleRect.contains(pt)) {
			toggleShuffle();
		} else if (l.repeatRect.contains(pt)) {
			cycleRepeat();
		} else if (l.speedRect.contains(pt)) {
			cycleSpeed();
		} else if (l.muteRect.contains(pt)) {
			toggleMute();
		} else if (l.copyBtnRect.contains(pt)) {
			if (const auto cb = QGuiApplication::clipboard()) {
				cb->setText(_artist.isEmpty() ? _title : (_artist + QStringLiteral(" — ") + _title));
			}
			_copiedFlash = true;
			_copiedTicks = 45;
			update();
		}
		if (l.narrow) return;
	}
	if (_rightTab == RightTab::Lyrics && l.rightContentRect.contains(pt)) {
		for (const auto &[rect, timeMs] : _lyricHitRects) {
			if (rect.contains(pt) && _durationMs > 0) {
				const auto ratio = std::clamp(double(timeMs) / double(_durationMs), 0.0, 1.0);
				if (player) {
					player->startSeeking(AudioMsgId::Type::Song);
					player->finishSeeking(AudioMsgId::Type::Song, ratio);
				}
				break;
			}
		}
	} else if (_rightTab == RightTab::Queue && l.rightContentRect.contains(pt)) {
		for (const auto &[rect, idx] : _queueHitRects) {
			if (rect.contains(pt) && idx >= 0 && idx < int(_queue.size())) {
				if (player) {
					player->play(_queue[idx].audioId);
				}
				break;
			}
		}
	}
}

void ModernPlayerWindow::wheelEvent(QWheelEvent *e) {
	if (computeLayout().narrow && !_panelOpen) return;
	const auto l = computeLayout();
	const auto deltaY = e->angleDelta().y();
	if (deltaY == 0) {
		return;
	}
	if (l.rightContentRect.contains(e->position())) {
		if (_rightTab == RightTab::Lyrics) {
			_lastManualLyricsScrollMs = ServerClient::nowMonotonicMs();
			const auto maxScroll = _lyrics.hasSynced()
				? std::max(0.0, _lyrics.syncedLines.size() * 54.0 - l.rightContentRect.height() + 48.0)
				: std::max(0.0, _lyrics.plainLyrics.count('\n') * 26.0 - l.rightContentRect.height() + 48.0);
			_lyricsTargetScrollY = std::clamp(_lyricsTargetScrollY - deltaY * 0.65, 0.0, maxScroll);
			_lyricsScrollY = _lyricsTargetScrollY;
		} else {
			const auto maxScroll = std::max(
				0.0,
				_queue.size() * 54.0 - l.rightContentRect.height() + 24.0);
			_queueScrollY = std::clamp(_queueScrollY - deltaY * 0.65, 0.0, maxScroll);
		}
		update();
		e->accept();
	}
}

void ModernPlayerWindow::keyPressEvent(QKeyEvent *e) {
	const auto player = Media::Player::instance();
	switch (e->key()) {
	case Qt::Key_Space:
		if (player) player->playPause(AudioMsgId::Type::Song);
		return;
	case Qt::Key_Escape:
		if (computeLayout().narrow && _panelOpen) { _panelOpen = false; update(); }
		else close();
		return;
	case Qt::Key_Left:
		if (player && _durationMs > 0) {
			const auto ratio = std::clamp(double(_positionMs - 5000) / double(_durationMs), 0.0, 1.0);
			player->startSeeking(AudioMsgId::Type::Song);
			player->finishSeeking(AudioMsgId::Type::Song, ratio);
		}
		return;
	case Qt::Key_Right:
		if (player && _durationMs > 0) {
			const auto ratio = std::clamp(double(_positionMs + 5000) / double(_durationMs), 0.0, 1.0);
			player->startSeeking(AudioMsgId::Type::Song);
			player->finishSeeking(AudioMsgId::Type::Song, ratio);
		}
		return;
	case Qt::Key_Up:
		setVolumeRatio(std::clamp(double(Core::App().settings().songVolume()) + 0.05, 0.0, 1.0));
		Core::App().saveSettingsDelayed();
		return;
	case Qt::Key_Down:
		setVolumeRatio(std::clamp(double(Core::App().settings().songVolume()) - 0.05, 0.0, 1.0));
		Core::App().saveSettingsDelayed();
		return;
	case Qt::Key_N:
		if (player) player->next(AudioMsgId::Type::Song);
		return;
	case Qt::Key_P:
		if (player) player->previous(AudioMsgId::Type::Song);
		return;
	default:
		QWidget::keyPressEvent(e);
	}
}

void ModernPlayerWindow::seekToRatio(double ratio, bool finish) {
	_dragSeekRatio = ratio;
	if (_durationMs > 0) {
		_positionMs = int64(ratio * _durationMs);
	}
	if (const auto player = Media::Player::instance()) {
		if (finish) {
			player->finishSeeking(AudioMsgId::Type::Song, ratio);
		} else {
			player->updateSeeking(AudioMsgId::Type::Song, ratio);
		}
	}
	update();
}

void ModernPlayerWindow::setVolumeRatio(double ratio) {
	const auto clamped = std::clamp(ratio, 0.0, 1.0);
	Core::App().settings().setSongVolume(clamped);
	if (clamped > 0.0) {
		Core::App().settings().setRememberedSongVolume(clamped);
	}
	if (const auto mixer = Media::Player::mixer()) {
		mixer->setSongVolume(clamped);
	}
	update();
}

void ModernPlayerWindow::toggleMute() {
	auto &s = Core::App().settings();
	if (s.songVolume() > 0.001) {
		s.setRememberedSongVolume(s.songVolume());
		setVolumeRatio(0.0);
	} else {
		const auto prev = (s.rememberedSongVolume() > 0.05) ? s.rememberedSongVolume() : 0.8;
		setVolumeRatio(prev);
	}
	Core::App().saveSettingsDelayed();
}

void ModernPlayerWindow::toggleShuffle() {
	auto &s = Core::App().settings();
	const auto next = (s.playerOrderMode() == Media::OrderMode::Shuffle)
		? Media::OrderMode::Default
		: Media::OrderMode::Shuffle;
	s.setPlayerOrderMode(next);
	Core::App().saveSettingsDelayed();
	update();
}

void ModernPlayerWindow::cycleRepeat() {
	auto &s = Core::App().settings();
	const auto cur = s.playerRepeatMode();
	const auto next = (cur == Media::RepeatMode::None)
		? Media::RepeatMode::All
		: (cur == Media::RepeatMode::All)
		? Media::RepeatMode::One
		: Media::RepeatMode::None;
	s.setPlayerRepeatMode(next);
	Core::App().saveSettingsDelayed();
	update();
}

void ModernPlayerWindow::cycleSpeed() {
	auto &s = Core::App().settings();
	const auto cur = s.audioPlaybackSpeed(false);
	auto next = kSpeedPresets[0];
	for (size_t i = 0; i < kSpeedPresets.size(); ++i) {
		if (cur < kSpeedPresets[i] - 0.05) {
			next = kSpeedPresets[i];
			break;
		}
	}
	s.setAudioPlaybackSpeed(next);
	Core::App().saveSettingsDelayed();
	if (const auto player = Media::Player::instance()) {
		player->setPlaybackSpeed(next);
		player->updatePlaybackSpeed();
	}
	update();
}

} // namespace LotusGram
