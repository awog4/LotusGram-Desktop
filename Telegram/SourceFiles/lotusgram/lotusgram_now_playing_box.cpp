/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_now_playing_box.h"

#include "base/timer.h"
#include "lotusgram/lotusgram_settings.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "window/window_session_controller.h"

#include <QtCore/QPointer>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QRadialGradient>

#include <algorithm>
#include <cmath>

namespace LotusGram {
namespace {

constexpr auto kPi = 3.14159265358979323846;

[[nodiscard]] QString FormatMs(int64 ms) {
	const auto totalSec = std::max<int64>(0, ms / 1000);
	const auto mins = totalSec / 60;
	const auto secs = totalSec % 60;
	return QStringLiteral("%1:%2")
		.arg(mins)
		.arg(secs, 2, 10, QLatin1Char('0'));
}

[[nodiscard]] QImage BlurBackdrop(const QImage &src) {
	if (src.isNull()) {
		return QImage();
	}
	// Fast multi-pass downsample/upsample Gaussian-like ambient blur
	auto tiny = src.scaled(28, 28, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
	tiny = tiny.scaled(12, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	return tiny.scaled(420, 560, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

class NowPlayingCardWidget final : public Ui::RpWidget {
public:
	NowPlayingCardWidget(
		QWidget *parent,
		RpcTrackInfo track,
		QImage localCover,
		Fn<void()> onClose)
	: RpWidget(parent)
	, _track(std::move(track))
	, _cover(std::move(localCover))
	, _onClose(std::move(onClose))
	, _animTimer([=] { tick(); }) {
		setMouseTracking(true);
		setFixedHeight(506);
		applyCover(_cover);
		loadRemoteCoverIfNeeded();

		ServerClient::instance().rpcUpdated(
		) | rpl::filter([uid = _track.userId](uint64 updated) {
			return uid != 0 && updated == uid;
		}) | rpl::on_next([=] {
			if (const auto latest = ServerClient::instance().trackForUser(_track.userId)) {
				const auto trackChanged = (latest->title != _track.title)
					|| (latest->artist != _track.artist);
				_track = *latest;
				if (trackChanged) {
					_lyricsLoaded = false;
					_lyricsLoading = false;
					_lyrics = {};
					_cover = QImage();
					_blurredBg = QImage();
					++_revision;
					loadRemoteCoverIfNeeded();
					if (_lyricsMode) {
						loadLyrics();
					}
				} else if (_cover.isNull() && !_track.coverUrl.isEmpty()) {
					loadRemoteCoverIfNeeded();
				}
				update();
			}
		}, lifetime());

		_animTimer.callEach(33);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		QPainter p(this);
		PainterHighQualityEnabler hq(p);

		const auto w = double(width());
		const auto h = double(height());
		const QRectF fullRect(0.0, 0.0, w, h);

		// 1. Base & Blurred Cover Ambient Backdrop
		p.fillRect(fullRect, QColor(0x0E, 0x0E, 0x14));
		if (!_blurredBg.isNull()) {
			p.save();
			p.setOpacity(Settings::instance().liquidGlassEnabled() ? .92 : .52);
			p.drawImage(fullRect, _blurredBg);
			p.restore();
		}
		{
			QLinearGradient vignette(0.0, 0.0, 0.0, h);
			auto topTint = QColor(
				int(_accent.red() * 0.42 + 11 * 0.58),
				int(_accent.green() * 0.42 + 11 * 0.58),
				int(_accent.blue() * 0.42 + 18 * 0.58),
				175);
			vignette.setColorAt(0.0, topTint);
			vignette.setColorAt(0.55, QColor(11, 11, 18, 212));
			vignette.setColorAt(1.0, QColor(8, 8, 13, 245));
			p.fillRect(fullRect, vignette);
		}

		if (Settings::instance().liquidGlassEnabled()) {
			const auto pane = fullRect.adjusted(12., 64., -12., -12.);
			QLinearGradient gloss(pane.topLeft(), pane.bottomRight());
			gloss.setColorAt(0., QColor(255,255,255,31));
			gloss.setColorAt(.62, QColor(255,255,255,6));
			gloss.setColorAt(1., QColor(255,255,255,18));
			p.setPen(QPen(QColor(255,255,255,52), 1.));
			p.setBrush(gloss);
			p.drawRoundedRect(pane, 28., 28.);
		}

		// 2. Top Header: Live Equalizer Source Pill + Close Button
		{
			const auto label = QStringLiteral("Слушает в ") + _track.sourceDisplayName();
			auto pillFont = font();
			pillFont.setPixelSize(12);
			pillFont.setBold(true);
			p.setFont(pillFont);
			const auto fm = QFontMetricsF(pillFont);
			const auto pw = 12.0 + 16.0 + 8.0 + fm.horizontalAdvance(label) + 14.0;
			const auto ph = 30.0;
			const QRectF pillRect(20.0, 18.0, std::min(pw, w - 84.0), ph);

			auto pillFill = _accent;
			pillFill.setAlpha(64);
			auto pillBorder = _accent;
			pillBorder.setAlpha(155);
			p.setBrush(pillFill);
			p.setPen(QPen(pillBorder, 1.0));
			p.drawRoundedRect(pillRect, ph / 2.0, ph / 2.0);

			// 3-bar animated equalizer
			const auto eqX = pillRect.left() + 12.0;
			const auto eqBaseY = pillRect.center().y() + 5.5;
			p.setPen(Qt::NoPen);
			p.setBrush(Qt::white);
			for (int i = 0; i < 3; ++i) {
				const auto phase = _phase * 5.2 + i * 1.45;
				const auto barH = _track.playing
					? (4.0 + 7.5 * (0.5 + 0.5 * std::sin(phase)))
					: 4.5;
				p.drawRoundedRect(
					QRectF(eqX + i * 4.5, eqBaseY - barH, 2.7, barH),
					1.3,
					1.3);
			}

			p.setPen(Qt::white);
			p.drawText(
				QRectF(eqX + 20.0, pillRect.top(), pillRect.width() - 36.0, ph),
				Qt::AlignVCenter | Qt::AlignLeft,
				fm.elidedText(label, Qt::ElideRight, pillRect.width() - 38.0));

			// Close circle button (top right)
			_closeRect = QRectF(w - 50.0, 17.0, 32.0, 32.0);
			p.setBrush(QColor(255, 255, 255, _hoverClose ? 48 : 26));
			p.setPen(QPen(QColor(255, 255, 255, 48), 1.0));
			p.drawEllipse(_closeRect);
			p.setPen(QPen(Qt::white, 1.7, Qt::SolidLine, Qt::RoundCap));
			const auto c = _closeRect.center();
			p.drawLine(QPointF(c.x() - 4.5, c.y() - 4.5), QPointF(c.x() + 4.5, c.y() + 4.5));
			p.drawLine(QPointF(c.x() + 4.5, c.y() - 4.5), QPointF(c.x() - 4.5, c.y() + 4.5));
		}

		// 3. Center Hero Stage: Rotating 12-Petal Lotus Aura + 148x148 Squircle Cover OR Lyrics
		const QRectF stageRect(20.0, 62.0, w - 40.0, 212.0);
		if (!_lyricsMode) {
			const auto center = stageRect.center();
			// Rotating 12-petal lotus halo
			p.save();
			p.translate(center);
			p.rotate(std::fmod(_phase * 7.5, 360.0));
			QPainterPath flower;
			constexpr auto kSteps = 120;
			const auto R = 98. + 3. * std::sin(_phase * 2.);
			for (int i = 0; i <= kSteps; ++i) {
				const auto theta = (2.0 * kPi * i) / kSteps;
				const auto r = R * (0.935 + 0.065 * std::cos(12.0 * theta));
				const QPointF pt(r * std::cos(theta), r * std::sin(theta));
				if (i == 0) flower.moveTo(pt);
				else flower.lineTo(pt);
			}
			flower.closeSubpath();
			QRadialGradient flowerGrad(0, 0, R);
			auto halo1 = QColor(
				std::min(255, int(_accent.red() * 0.76 + 255 * 0.24)),
				std::min(255, int(_accent.green() * 0.76 + 255 * 0.24)),
				std::min(255, int(_accent.blue() * 0.76 + 255 * 0.24)),
				145);
			auto halo2 = halo1;
			halo2.setAlpha(45);
			flowerGrad.setColorAt(0.55, halo1);
			flowerGrad.setColorAt(1.0, halo2);
			p.setPen(QPen(QColor(255, 255, 255, 40), 1.0));
			p.setBrush(flowerGrad);
			if (Settings::instance().materialEnabled()) p.drawPath(flower);
			p.restore();

			// Upright 148x148 Squircle Cover Art
			const auto covSz = 154. + 10. * _intro;
			const QRectF covRect(
				center.x() - covSz / 2.0,
				center.y() - covSz / 2.0,
				covSz,
				covSz);
			p.save();
			QPainterPath clip;
			clip.addRoundedRect(covRect, 34.0, 34.0);
			p.setClipPath(clip);
			if (!_cover.isNull()) {
				const auto side = std::min(_cover.width(), _cover.height());
				p.setOpacity(_intro);
				p.setRenderHint(QPainter::SmoothPixmapTransform);
				p.drawImage(covRect, _cover, QRect((_cover.width()-side)/2, (_cover.height()-side)/2, side, side));
			} else {
				QLinearGradient ph(covRect.topLeft(), covRect.bottomRight());
				ph.setColorAt(0.0, QColor(0x28, 0x2B, 0x38));
				ph.setColorAt(1.0, QColor(0x16, 0x17, 0x1E));
				p.fillRect(covRect, ph);
				auto noteFont = font();
				noteFont.setPixelSize(46);
				p.setFont(noteFont);
				p.setPen(QColor(255, 255, 255, 95));
				p.drawText(covRect, Qt::AlignCenter, QStringLiteral("♫"));
			}
			p.restore();

			p.setPen(QPen(QColor(255, 255, 255, 76), 1.3));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(covRect, 34.0, 34.0);
		} else {
			// Inline Synced / Plain Lyrics Surface
			p.setBrush(QColor(0, 0, 0, 105));
			p.setPen(QPen(QColor(255, 255, 255, 38), 1.0));
			p.drawRoundedRect(stageRect, 24.0, 24.0);

			auto lyrFont = font();
			lyrFont.setBold(true);
			if (_lyricsLoading) {
				lyrFont.setPixelSize(14);
				p.setFont(lyrFont);
				p.setPen(QColor(255, 255, 255, 165));
				p.drawText(stageRect, Qt::AlignCenter, QStringLiteral("Загрузка текста..."));
			} else if (_lyrics.hasSynced()) {
				const auto livePos = _track.livePositionMs() + 180;
				auto activeIdx = 0;
				for (int i = 0; i < int(_lyrics.syncedLines.size()); ++i) {
					if (_lyrics.syncedLines[i].timeMs <= livePos) {
						activeIdx = i;
					} else {
						break;
					}
				}
				const auto inner = stageRect.adjusted(18.0, 14.0, -18.0, -14.0);
				for (int off = -2; off <= 2; ++off) {
					const auto idx = activeIdx + off;
					if (idx < 0 || idx >= int(_lyrics.syncedLines.size())) {
						continue;
					}
					const auto isCurrent = (off == 0);
					lyrFont.setPixelSize(isCurrent ? 16 : 13);
					p.setFont(lyrFont);
					p.setPen(isCurrent
						? Qt::white
						: QColor(255, 255, 255, (off < 0) ? 95 : 135));
					const QRectF lineRect(
						inner.left(),
						inner.center().y() + off * 36.0 - 18.0,
						inner.width(),
						36.0);
					p.drawText(
						lineRect,
						Qt::AlignCenter | Qt::TextWordWrap,
						_lyrics.syncedLines[idx].text);
				}
			} else if (!_lyrics.plainLyrics.isEmpty()) {
				lyrFont.setPixelSize(13);
				lyrFont.setBold(false);
				p.setFont(lyrFont);
				p.setPen(QColor(255, 255, 255, 220));
				p.drawText(
					stageRect.adjusted(18.0, 14.0, -18.0, -14.0),
					Qt::AlignCenter | Qt::TextWordWrap,
					_lyrics.plainLyrics.left(320));
			} else {
				lyrFont.setPixelSize(14);
				p.setFont(lyrFont);
				p.setPen(QColor(255, 255, 255, 150));
				p.drawText(stageRect, Qt::AlignCenter, QStringLiteral("Текст для этого трека не найден"));
			}
		}

		// 4. Title & Artist Typography
		auto y = 272.0;
		{
			auto titleFont = font();
			titleFont.setPixelSize(19);
			if (QFontMetricsF(titleFont).horizontalAdvance(_track.title) > w - 48.) titleFont.setPixelSize(16);
			titleFont.setBold(true);
			p.setFont(titleFont);
			p.setPen(Qt::white);
			const auto fm = QFontMetricsF(titleFont);
			const auto wrapped = fm.horizontalAdvance(_track.title) > w - 48.;
			p.drawText(QRectF(24., y, w-48., 44.), Qt::AlignCenter | Qt::TextWordWrap,
				fm.elidedText(_track.title, Qt::ElideRight, (w-48.) * (wrapped ? 1.8 : 1.)));
			y += 44.;

			auto artistFont = font();
			artistFont.setPixelSize(14);
			p.setFont(artistFont);
			p.setPen(QColor(255, 255, 255, 195));
			const auto afm = QFontMetricsF(artistFont);
			const auto artist = _track.artist.isEmpty()
				? QStringLiteral("Неизвестный исполнитель")
				: _track.artist;
			p.drawText(
				QRectF(24.0, y, w - 48.0, 22.0),
				Qt::AlignCenter,
				afm.elidedText(artist, Qt::ElideRight, w - 48.0));
			y += 30.0;
		}

		// 5. Read-Only MD3 Expressive Wavy Progress Bar
		{
			const auto barLeft = 24.0;
			const auto barW = w - 48.0;
			const auto barY = y + 8.0;
			const auto livePos = _track.livePositionMs();
			const auto progress = (_track.durationMs > 0)
				? std::clamp(double(livePos) / double(_track.durationMs), 0.0, 1.0)
				: 0.0;
			const auto splitX = barLeft + barW * progress;

			// Remaining unplayed track
			if (splitX + 6.0 < barLeft + barW) {
				p.setPen(QPen(QColor(255, 255, 255, 68), 3.5, Qt::SolidLine, Qt::RoundCap));
				p.drawLine(QPointF(splitX + 6.0, barY), QPointF(barLeft + barW, barY));
			}

			// Played MD3 wavy segment
			if (splitX > barLeft + 2.0) {
				QPainterPath wave;
				const auto len = splitX - barLeft;
				const auto steps = std::max(12, int(len / 2.5));
				const auto amp = _track.playing ? 2.6 : 0.0;
				for (int i = 0; i <= steps; ++i) {
					const auto t = double(i) / steps;
					const auto x = barLeft + len * t;
					const auto edge = std::min(len * 0.25, 10.0);
					const auto dStart = (edge > 0.1) ? std::clamp((x - barLeft) / edge, 0.0, 1.0) : 1.0;
					const auto dEnd = (edge > 0.1) ? std::clamp((splitX - x) / edge, 0.0, 1.0) : 1.0;
					const auto taper = dStart * dEnd;
					const auto dy = amp * taper * std::sin((x - barLeft) * (2.0 * kPi / 26.0) - _phase * 4.2);
					if (i == 0) wave.moveTo(x, barY + dy);
					else wave.lineTo(x, barY + dy);
				}
				const auto activeColor = QColor(
					std::min(255, int(_accent.red() * 0.55 + 255 * 0.45)),
					std::min(255, int(_accent.green() * 0.55 + 255 * 0.45)),
					std::min(255, int(_accent.blue() * 0.55 + 255 * 0.45)));
				p.setPen(QPen(activeColor, 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				p.setBrush(Qt::NoBrush);
				p.drawPath(wave);
			}

			// Timestamps
			auto timeFont = font();
			timeFont.setPixelSize(11);
			timeFont.setBold(true);
			p.setFont(timeFont);
			p.setPen(QColor(255, 255, 255, 175));
			p.drawText(QRectF(barLeft, barY + 10.0, 80.0, 16.0), Qt::AlignLeft, FormatMs(livePos));
			p.drawText(
				QRectF(barLeft + barW - 80.0, barY + 10.0, 80.0, 16.0),
				Qt::AlignRight,
				(_track.durationMs > 0) ? FormatMs(_track.durationMs) : QStringLiteral("--:--"));
			y += 38.0;
		}

		// 6. Connected MD3 Action Button Pair (Copy Track | Find on YouTube Music)
		{
			const auto gap = 6.0;
			const auto halfW = (w - 48.0 - gap) / 2.0;
			_copyRect = QRectF(24.0, y, halfW, 46.0);
			_findRect = QRectF(24.0 + halfW + gap, y, halfW, 46.0);

			auto drawConnectedBtn = [&](const QRectF &r, bool isLeft, const QColor &fill, const QString &text) {
				const auto outerR = 23.0;
				const auto innerR = Settings::instance().materialEnabled() ? 7. : 23.;
				QPainterPath path;
				if (isLeft) {
					path.moveTo(r.left() + outerR, r.top());
					path.lineTo(r.right() - innerR, r.top());
					path.quadTo(r.right(), r.top(), r.right(), r.top() + innerR);
					path.lineTo(r.right(), r.bottom() - innerR);
					path.quadTo(r.right(), r.bottom(), r.right() - innerR, r.bottom());
					path.lineTo(r.left() + outerR, r.bottom());
					path.quadTo(r.left(), r.bottom(), r.left(), r.bottom() - outerR);
					path.lineTo(r.left(), r.top() + outerR);
					path.quadTo(r.left(), r.top(), r.left() + outerR, r.top());
				} else {
					path.moveTo(r.left() + innerR, r.top());
					path.lineTo(r.right() - outerR, r.top());
					path.quadTo(r.right(), r.top(), r.right(), r.top() + outerR);
					path.lineTo(r.right(), r.bottom() - outerR);
					path.quadTo(r.right(), r.bottom(), r.right() - outerR, r.bottom());
					path.lineTo(r.left() + innerR, r.bottom());
					path.quadTo(r.left(), r.bottom(), r.left(), r.bottom() - innerR);
					path.lineTo(r.left(), r.top() + innerR);
					path.quadTo(r.left(), r.top(), r.left() + innerR, r.top());
				}
				path.closeSubpath();
				p.setPen(Qt::NoPen);
				p.setBrush(fill);
				p.drawPath(path);

				auto bf = font();
				bf.setPixelSize(13);
				bf.setBold(true);
				p.setFont(bf);
				p.setPen(Qt::white);
				p.drawText(r, Qt::AlignCenter, text);
			};

			drawConnectedBtn(
				_copyRect,
				true,
				QColor(255, 255, 255, _hoverCopy ? 58 : 38),
				_copiedFlash ? QStringLiteral("Скопировано ✓") : QStringLiteral("Скопировать"));
			drawConnectedBtn(
				_findRect,
				false,
				_hoverFind ? _accent.lighter(112) : _accent,
				QStringLiteral("Найти трек"));
			y += 54.0;
		}

		// 7. Bottom Lyrics Toggle Pill
		{
			_lyricsRect = QRectF(24.0, y, w - 48.0, 42.0);
			auto fill = _lyricsMode
				? QColor(_accent.red(), _accent.green(), _accent.blue(), _hoverLyrics ? 105 : 82)
				: QColor(255, 255, 255, _hoverLyrics ? 46 : 28);
			auto border = _lyricsMode
				? QColor(_accent.red(), _accent.green(), _accent.blue(), 185)
				: QColor(255, 255, 255, 48);
			p.setBrush(fill);
			p.setPen(QPen(border, 1.0));
			p.drawRoundedRect(_lyricsRect, 21.0, 21.0);

			auto bf = font();
			bf.setPixelSize(13);
			bf.setBold(true);
			p.setFont(bf);
			p.setPen(Qt::white);
			p.drawText(
				_lyricsRect,
				Qt::AlignCenter,
				_lyricsMode ? QStringLiteral("Показать обложку") : QStringLiteral("Текст песни"));
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto pt = e->position();
		const auto hc = _closeRect.contains(pt);
		const auto hcp = _copyRect.contains(pt);
		const auto hf = _findRect.contains(pt);
		const auto hl = _lyricsRect.contains(pt);
		if (hc != _hoverClose || hcp != _hoverCopy || hf != _hoverFind || hl != _hoverLyrics) {
			_hoverClose = hc;
			_hoverCopy = hcp;
			_hoverFind = hf;
			_hoverLyrics = hl;
			setCursor((hc || hcp || hf || hl) ? Qt::PointingHandCursor : Qt::ArrowCursor);
			update();
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (e->button() != Qt::LeftButton) {
			return;
		}
		const auto pt = e->position();
		if (_closeRect.contains(pt)) {
			if (_onClose) {
				_onClose();
			}
			return;
		}
		if (_copyRect.contains(pt)) {
			if (const auto cb = QGuiApplication::clipboard()) {
				cb->setText(_track.displayLabel());
			}
			_copiedFlash = true;
			_copiedTicks = 45;
			update();
			return;
		}
		if (_findRect.contains(pt)) {
			QUrl url(QStringLiteral("https://music.youtube.com/search"));
			QUrlQuery q;
			q.addQueryItem(QStringLiteral("q"), _track.displayLabel());
			url.setQuery(q);
			QDesktopServices::openUrl(url);
			return;
		}
		if (_lyricsRect.contains(pt)) {
			_lyricsMode = !_lyricsMode;
			if (_lyricsMode && !_lyricsLoaded && !_lyricsLoading) {
				loadLyrics();
			}
			update();
		}
	}

private:
	void tick() {
		_phase += 0.033;
		_intro += (1. - _intro) * .22;
		if (_copiedTicks > 0 && --_copiedTicks == 0) {
			_copiedFlash = false;
		}
		update();
	}

	void applyCover(const QImage &img) {
		if (!img.isNull()) {
			_intro = 0.;
			_cover = img;
			_blurredBg = BlurBackdrop(img);
			_accent = ExtractAccentColor(img, QColor(0xE9, 0x74, 0xB4));
			update();
		}
	}

	void loadRemoteCoverIfNeeded() {
		if (!_cover.isNull()) {
			return;
		}
		const auto guard = QPointer<NowPlayingCardWidget>(this);
		if (!_track.coverUrl.isEmpty()) {
			ServerClient::instance().fetchCoverByUrl(_track.coverUrl, [guard, revision = _revision](QImage img) {
				if (guard && guard->_revision == revision && !img.isNull()) {
					guard->applyCover(img);
				}
			});
			return;
		}
		ServerClient::instance().fetchTrackCover(
			_track.artist,
			_track.title,
			[guard, revision = _revision](QImage img, QString) {
				if (guard && guard->_revision == revision && !img.isNull()) {
					guard->applyCover(img);
				}
			});
	}

	void loadLyrics() {
		_lyricsLoading = true;
		update();
		const auto guard = QPointer<NowPlayingCardWidget>(this);
		const auto durSec = int(_track.durationMs / 1000);
		ServerClient::instance().fetchLyrics(
			_track.artist,
			_track.title,
			durSec,
			[guard, revision = _revision](LyricsResult res) {
				if (!guard || guard->_revision != revision) {
					return;
				}
				guard->_lyricsLoading = false;
				guard->_lyricsLoaded = true;
				guard->_lyrics = std::move(res);
				guard->update();
			});
	}

	RpcTrackInfo _track;
	int _revision = 0;
	double _intro = 0.;
	QImage _cover;
	QImage _blurredBg;
	QColor _accent = QColor(0xE9, 0x74, 0xB4);
	Fn<void()> _onClose;
	base::Timer _animTimer;
	double _phase = 0.0;

	bool _lyricsMode = false;
	bool _lyricsLoaded = false;
	bool _lyricsLoading = false;
	LyricsResult _lyrics;

	bool _copiedFlash = false;
	int _copiedTicks = 0;

	QRectF _closeRect;
	QRectF _copyRect;
	QRectF _findRect;
	QRectF _lyricsRect;
	bool _hoverClose = false;
	bool _hoverCopy = false;
	bool _hoverFind = false;
	bool _hoverLyrics = false;
};

} // namespace

void ShowNowPlayingBox(
		not_null<Window::SessionController*> controller,
		const RpcTrackInfo &track,
		QImage localCover) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(404);
		box->setNoContentMargin(true);
		box->addRow(
			object_ptr<NowPlayingCardWidget>(
				box,
				track,
				localCover,
				[=] { box->closeBox(); }),
			style::margins(0, 0, 0, 0));
	}));
}

} // namespace LotusGram
