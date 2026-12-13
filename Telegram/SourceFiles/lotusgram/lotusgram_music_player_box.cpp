/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_music_player_box.h"

#include "base/timer.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "lotusgram/lotusgram_settings.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_instance.h"
#include "ui/image/image.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/text/format_song_document_name.h"
#include "ui/toast/toast.h"
#include "window/window_session_controller.h"

#include "styles/style_layers.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QWheelEvent>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <algorithm>
#include <cmath>
#include <vector>

namespace LotusGram {
namespace {

constexpr auto kCardWidth = 390;
constexpr auto kCardHeight = 560;
constexpr auto kCoverSize = 172;
constexpr auto kCoverRadius = 26;
constexpr auto kWaveTop = 342;
constexpr auto kWaveHeight = 28;
constexpr auto kSidePad = 24;
constexpr auto kAnimIntervalMs = 40; // 25 fps, lightweight & smooth

struct LyricLine {
	int64 timeMs = -1; // -1 for unsynced plain lyrics
	QString text;
};

[[nodiscard]] QString FormatDurationMs(int64 secs) {
	if (secs < 0) {
		secs = 0;
	}
	const auto m = secs / 60;
	const auto s = secs % 60;
	return QStringLiteral("%1:%2")
		.arg(m)
		.arg(s, 2, 10, QChar('0'));
}

[[nodiscard]] QColor ExtractAccentColor(const QImage &img) {
	if (img.isNull()) {
		return QColor(178, 42, 68); // Lotus crimson-rose fallback
	}
	const auto small = img.scaled(
		16,
		16,
		Qt::IgnoreAspectRatio,
		Qt::FastTransformation).convertToFormat(QImage::Format_RGB32);
	int64 rSum = 0, gSum = 0, bSum = 0, weightSum = 0;
	for (int y = 0; y < small.height(); ++y) {
		const auto *line = reinterpret_cast<const QRgb*>(small.scanLine(y));
		for (int x = 0; x < small.width(); ++x) {
			const auto c = QColor(line[x]);
			const auto sat = c.hsvSaturation();
			const auto val = c.value();
			// Prefer vibrant mid-bright pixels
			const auto w = 1 + (sat / 32) + ((val > 40 && val < 230) ? 2 : 0);
			rSum += c.red() * w;
			gSum += c.green() * w;
			bSum += c.blue() * w;
			weightSum += w;
		}
	}
	if (weightSum <= 0) {
		return QColor(178, 42, 68);
	}
	auto result = QColor(
		int(rSum / weightSum),
		int(gSum / weightSum),
		int(bSum / weightSum));
	int h = 0, s = 0, v = 0;
	result.getHsv(&h, &s, &v);
	if (h < 0) {
		return QColor(178, 42, 68);
	}
	s = std::clamp(s, 125, 220);
	v = std::clamp(v, 145, 210);
	return QColor::fromHsv(h, s, v);
}

[[nodiscard]] std::vector<LyricLine> ParseLrc(const QString &lrc) {
	std::vector<LyricLine> result;
	static const QRegularExpression re(
		QStringLiteral(R"(\[(\d+):(\d+)(?:\.(\d+))?\])"));
	const auto lines = lrc.split(QChar('\n'));
	for (const auto &rawLine : lines) {
		auto it = re.globalMatch(rawLine);
		std::vector<int64> stamps;
		while (it.hasNext()) {
			const auto m = it.next();
			const auto mins = m.captured(1).toLongLong();
			const auto secs = m.captured(2).toLongLong();
			auto frac = m.captured(3);
			int64 ms = 0;
			if (frac.size() == 2) {
				ms = frac.toLongLong() * 10;
			} else if (frac.size() >= 3) {
				ms = frac.left(3).toLongLong();
			}
			stamps.push_back((mins * 60 + secs) * 1000 + ms);
		}
		auto text = rawLine;
		text.remove(re);
		text = text.trimmed();
		if (text.isEmpty()) {
			continue;
		}
		if (stamps.empty()) {
			result.push_back({ -1, text });
		} else {
			for (const auto ts : stamps) {
				result.push_back({ ts, text });
			}
		}
	}
	std::stable_sort(
		result.begin(),
		result.end(),
		[](const LyricLine &a, const LyricLine &b) {
			return a.timeMs < b.timeMs;
		});
	return result;
}

[[nodiscard]] std::vector<LyricLine> ParsePlainLyrics(const QString &plain) {
	std::vector<LyricLine> result;
	const auto lines = plain.split(QChar('\n'));
	for (const auto &line : lines) {
		result.push_back({ -1, line.trimmed() });
	}
	return result;
}

class MusicPlayerWidget final : public Ui::RpWidget {
public:
	MusicPlayerWidget(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		Fn<void()> closeCallback);
	~MusicPlayerWidget();

private:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;

	void applyTrackState(const Media::Player::TrackState &state);
	void rebuildBackgroundCache();
	void updateCoverFromDocument(DocumentData *document);
	void fetchLyrics();
	void handleLyricsJson(const QByteArray &data, bool isSearch);

	[[nodiscard]] QRect waveHitRect() const;
	[[nodiscard]] QRect prevBtnRect() const;
	[[nodiscard]] QRect playBtnRect() const;
	[[nodiscard]] QRect nextBtnRect() const;
	[[nodiscard]] QRect copyBtnRect() const;
	[[nodiscard]] QRect findBtnRect() const;
	[[nodiscard]] QRect lyricsBtnRect() const;
	[[nodiscard]] QRect lyricsAreaRect() const;

	void paintMainPlayer(QPainter &p);
	void paintLyricsView(QPainter &p);
	void paintPillButton(
		QPainter &p,
		const QRect &rect,
		const QString &text,
		const QColor &bg,
		const QColor &border,
		bool hovered);

	const not_null<Window::SessionController*> _controller;
	Fn<void()> _closeCallback;

	QNetworkAccessManager _nam;
	QNetworkReply *_lyricsReply = nullptr;

	DocumentData *_currentDocument = nullptr;
	std::shared_ptr<Data::DocumentMedia> _docMedia;
	QImage _coverImage;
	QColor _accentColor = QColor(178, 42, 68);
	QPixmap _bgCache;

	QString _title;
	QString _performer;
	bool _isPlaying = false;
	int64 _positionSecs = 0;
	int64 _lengthSecs = 0;
	int64 _positionMs = 0;
	float64 _progress = 0.0;

	bool _seeking = false;
	float64 _animPhase = 0.0;
	QPoint _hoverPos = QPoint(-1, -1);

	// Lyrics state
	bool _showLyrics = false;
	bool _lyricsLoading = false;
	bool _lyricsSynced = false;
	QString _lyricsLoadedKey;
	QString _lyricsStatus;
	std::vector<LyricLine> _lyrics;
	int _lyricsScrollY = 0;

	base::Timer _animTimer;
	rpl::lifetime _lifetime;
};

MusicPlayerWidget::MusicPlayerWidget(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	Fn<void()> closeCallback)
: RpWidget(parent)
, _controller(controller)
, _closeCallback(std::move(closeCallback))
, _animTimer([=] {
	if (_isPlaying && isVisible()) {
		_animPhase += 0.06;
		if (_animPhase > 6283.0) {
			_animPhase = 0.0;
		}
		update();
	}
}) {
	setMouseTracking(true);
	resize(kCardWidth, kCardHeight);
	rebuildBackgroundCache();

	if (const auto player = Media::Player::instance()) {
		applyTrackState(player->getState(AudioMsgId::Type::Song));
		player->updatedNotifier(
		) | rpl::on_next([=](const Media::Player::TrackState &state) {
			if (state.id.type() == AudioMsgId::Type::Song) {
				applyTrackState(state);
			}
		}, _lifetime);
	}

	_animTimer.callEach(kAnimIntervalMs);
}

MusicPlayerWidget::~MusicPlayerWidget() {
	if (_lyricsReply) {
		_lyricsReply->abort();
		_lyricsReply->deleteLater();
		_lyricsReply = nullptr;
	}
}

void MusicPlayerWidget::applyTrackState(const Media::Player::TrackState &state) {
	const auto document = state.id.audio();
	_isPlaying = (state.state == Media::Player::State::Playing
		|| state.state == Media::Player::State::Starting
		|| state.state == Media::Player::State::Resuming);

	if (state.frequency > 0 && state.length > 0) {
		_positionSecs = state.position / state.frequency;
		_lengthSecs = state.length / state.frequency;
		_positionMs = (state.position * 1000) / state.frequency;
		if (!_seeking) {
			_progress = std::clamp(
				float64(state.position) / float64(state.length),
				0.0,
				1.0);
		}
	} else {
		_positionSecs = 0;
		_lengthSecs = 0;
		_positionMs = 0;
		if (!_seeking) {
			_progress = 0.0;
		}
	}

	if (document != _currentDocument) {
		_currentDocument = document;
		updateCoverFromDocument(document);
		_lyricsScrollY = 0;
		if (_showLyrics) {
			fetchLyrics();
		}
	}

	if (document) {
		QString title;
		QString performer;
		if (const auto song = document->song()) {
			title = song->title.trimmed();
			performer = song->performer.trimmed();
		}
		if (title.isEmpty()) {
			title = document->filename().trimmed();
		}
		if (title.isEmpty()) {
			title = Ui::Text::FormatSongNameFor(document).string();
		}
		_title = title;
		_performer = performer;
	} else {
		_title = QStringLiteral("Ничего не играет");
		_performer = QStringLiteral("LotusGram Desktop");
	}

	update();
}

void MusicPlayerWidget::updateCoverFromDocument(DocumentData *document) {
	_coverImage = QImage();
	_docMedia = nullptr;
	if (document) {
		_docMedia = document->createMediaView();
		if (_docMedia) {
			if (const auto thumb = _docMedia->thumbnail()) {
				_coverImage = thumb->original();
			} else if (const auto thumbInline = _docMedia->thumbnailInline()) {
				_coverImage = thumbInline->original();
			}
		}
	}
	if (_coverImage.isNull()) {
		_coverImage = QImage(QStringLiteral(":/gui/art/logo_256.png"));
	}
	_accentColor = ExtractAccentColor(_coverImage);
	rebuildBackgroundCache();
}

void MusicPlayerWidget::rebuildBackgroundCache() {
	const auto ratio = style::DevicePixelRatio();
	_bgCache = QPixmap(QSize(kCardWidth, kCardHeight) * ratio);
	_bgCache.setDevicePixelRatio(ratio);
	_bgCache.fill(Qt::transparent);

	QPainter p(&_bgCache);
	p.setRenderHint(QPainter::Antialiasing, true);

	QPainterPath clip;
	clip.addRoundedRect(QRectF(0, 0, kCardWidth, kCardHeight), 24, 24);
	p.setClipPath(clip);

	// Base deep dark fill
	p.fillRect(QRect(0, 0, kCardWidth, kCardHeight), QColor(15, 14, 18));

	// Dynamic album-color radial glow at top-center
	QRadialGradient glow(kCardWidth * 0.5, 165, 290);
	auto cTop = _accentColor;
	cTop.setAlpha(155);
	auto cMid = _accentColor.darker(190);
	cMid.setAlpha(95);
	glow.setColorAt(0.0, cTop);
	glow.setColorAt(0.55, cMid);
	glow.setColorAt(1.0, QColor(14, 13, 17, 0));
	p.fillRect(QRect(0, 0, kCardWidth, kCardHeight), glow);

	// Liquid glass specular top sheen if Liquid Glass is enabled
	if (Settings::instance().liquidGlassEnabled()) {
		QLinearGradient sheen(0, 0, 0, 120);
		sheen.setColorAt(0.0, QColor(255, 255, 255, 34));
		sheen.setColorAt(1.0, QColor(255, 255, 255, 0));
		p.fillRect(QRect(0, 0, kCardWidth, 120), sheen);

		p.setPen(QPen(QColor(255, 255, 255, 48), 1.5));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(QRectF(1, 1, kCardWidth - 2, kCardHeight - 2), 23, 23);
	}
}

QRect MusicPlayerWidget::waveHitRect() const {
	return QRect(kSidePad, kWaveTop, kCardWidth - kSidePad * 2, kWaveHeight);
}

QRect MusicPlayerWidget::prevBtnRect() const {
	const auto cx = kCardWidth / 2;
	return QRect(cx - 72, 386, 36, 36);
}

QRect MusicPlayerWidget::playBtnRect() const {
	const auto cx = kCardWidth / 2;
	return QRect(cx - 22, 382, 44, 44);
}

QRect MusicPlayerWidget::nextBtnRect() const {
	const auto cx = kCardWidth / 2;
	return QRect(cx + 36, 386, 36, 36);
}

QRect MusicPlayerWidget::copyBtnRect() const {
	const auto w = (kCardWidth - kSidePad * 2 - 10) / 2;
	return QRect(kSidePad, 440, w, 46);
}

QRect MusicPlayerWidget::findBtnRect() const {
	const auto w = (kCardWidth - kSidePad * 2 - 10) / 2;
	return QRect(kSidePad + w + 10, 440, w, 46);
}

QRect MusicPlayerWidget::lyricsBtnRect() const {
	return QRect(kSidePad, 496, kCardWidth - kSidePad * 2, 46);
}

QRect MusicPlayerWidget::lyricsAreaRect() const {
	return QRect(kSidePad, 88, kCardWidth - kSidePad * 2, 392);
}

void MusicPlayerWidget::paintPillButton(
		QPainter &p,
		const QRect &rect,
		const QString &text,
		const QColor &bg,
		const QColor &border,
		bool hovered) {
	p.save();
	auto fill = bg;
	if (hovered) {
		fill = fill.lighter(118);
	}
	const auto r = rect.height() / 2.0;
	p.setBrush(fill);
	p.setPen(QPen(border, 1.0));
	p.drawRoundedRect(QRectF(rect), r, r);

	QFont f = p.font();
	f.setPixelSize(14);
	f.setWeight(QFont::DemiBold);
	p.setFont(f);
	p.setPen(QColor(255, 255, 255, 240));
	p.drawText(rect, Qt::AlignCenter, text);
	p.restore();
}

void MusicPlayerWidget::paintEvent(QPaintEvent *e) {
	Q_UNUSED(e);
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);

	if (!_bgCache.isNull()) {
		p.drawPixmap(0, 0, _bgCache);
	}

	// Top drag handle
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(255, 255, 255, 75));
	p.drawRoundedRect(QRectF((kCardWidth - 40) / 2.0, 12, 40, 4), 2, 2);

	// Top translucent pill: "||| Вы слушаете в LotusGram"
	const auto pillW = 228;
	const auto pillH = 30;
	const auto pillRect = QRectF((kCardWidth - pillW) / 2.0, 28, pillW, pillH);
	p.setBrush(QColor(255, 255, 255, 18));
	p.setPen(QPen(QColor(255, 255, 255, 55), 1.0));
	p.drawRoundedRect(pillRect, pillH / 2.0, pillH / 2.0);

	// Mini animated equalizer bars inside the pill
	const auto eqX = pillRect.left() + 16;
	const auto eqCy = pillRect.center().y();
	p.setPen(Qt::NoPen);
	p.setBrush(_accentColor.lighter(150));
	for (int i = 0; i < 3; ++i) {
		const auto h = _isPlaying
			? (5.0 + 6.0 * (0.5 + 0.5 * std::sin(_animPhase * 2.2 + i * 1.4)))
			: (i == 1 ? 10.0 : 6.0);
		p.drawRoundedRect(
			QRectF(eqX + i * 5.0, eqCy - h / 2.0, 3.0, h),
			1.5,
			1.5);
	}

	QFont pillFont = p.font();
	pillFont.setPixelSize(12);
	pillFont.setWeight(QFont::Medium);
	p.setFont(pillFont);
	p.setPen(QColor(255, 255, 255, 235));
	p.drawText(
		QRectF(eqX + 20, pillRect.top(), pillRect.width() - 36, pillH),
		Qt::AlignVCenter | Qt::AlignLeft,
		QStringLiteral("Вы слушаете в LotusGram"));

	if (_showLyrics) {
		paintLyricsView(p);
	} else {
		paintMainPlayer(p);
	}

	// Bottom full-width button: "Текст песни" / "Назад к плееру"
	const auto lRect = lyricsBtnRect();
	paintPillButton(
		p,
		lRect,
		_showLyrics
			? QStringLiteral("← Назад к плееру")
			: QStringLiteral("≡  Текст песни"),
		QColor(255, 255, 255, 24),
		QColor(255, 255, 255, 36),
		lRect.contains(_hoverPos));
}

void MusicPlayerWidget::paintMainPlayer(QPainter &p) {
	const auto cx = kCardWidth / 2.0;
	const auto cy = 178.0;

	// Rotating scalloped/flower halo behind album cover
	p.save();
	p.translate(cx, cy);
	p.rotate(_animPhase * 6.0);
	QPainterPath flower;
	constexpr int kSteps = 120;
	constexpr int kPetals = 12;
	constexpr double kBaseR = 104.0;
	constexpr double kAmp = 7.5;
	for (int i = 0; i <= kSteps; ++i) {
		const double angle = (2.0 * M_PI * i) / kSteps;
		const double r = kBaseR + kAmp * std::sin(kPetals * angle);
		const QPointF pt(r * std::cos(angle), r * std::sin(angle));
		if (i == 0) {
			flower.moveTo(pt);
		} else {
			flower.lineTo(pt);
		}
	}
	flower.closeSubpath();
	auto haloColor = _accentColor.lighter(130);
	haloColor.setAlpha(95);
	p.setPen(Qt::NoPen);
	p.setBrush(haloColor);
	p.drawPath(flower);
	p.restore();

	// Rounded album cover artwork
	const QRectF coverRect(
		cx - kCoverSize / 2.0,
		cy - kCoverSize / 2.0,
		kCoverSize,
		kCoverSize);
	p.save();
	QPainterPath coverClip;
	coverClip.addRoundedRect(coverRect, kCoverRadius, kCoverRadius);
	p.setClipPath(coverClip);
	if (!_coverImage.isNull()) {
		const auto scaled = _coverImage.scaled(
			int(kCoverSize * style::DevicePixelRatio()),
			int(kCoverSize * style::DevicePixelRatio()),
			Qt::KeepAspectRatioByExpanding,
			Qt::SmoothTransformation);
		const auto sx = (scaled.width() - int(kCoverSize * style::DevicePixelRatio())) / 2;
		const auto sy = (scaled.height() - int(kCoverSize * style::DevicePixelRatio())) / 2;
		p.drawImage(
			coverRect,
			scaled,
			QRectF(
				sx,
				sy,
				kCoverSize * style::DevicePixelRatio(),
				kCoverSize * style::DevicePixelRatio()));
	} else {
		p.fillRect(coverRect, _accentColor.darker(150));
	}
	p.restore();

	// Subtle glossy rim on cover
	p.setPen(QPen(QColor(255, 255, 255, 45), 1.0));
	p.setBrush(Qt::NoBrush);
	p.drawRoundedRect(coverRect, kCoverRadius, kCoverRadius);

	// Track Title
	QFont titleFont = p.font();
	titleFont.setPixelSize(20);
	titleFont.setWeight(QFont::Bold);
	p.setFont(titleFont);
	p.setPen(QColor(255, 255, 255, 248));
	const auto titleMetrics = QFontMetrics(titleFont);
	const auto elidedTitle = titleMetrics.elidedText(
		_title.isEmpty() ? QStringLiteral("LotusGram") : _title,
		Qt::ElideRight,
		kCardWidth - kSidePad * 2);
	p.drawText(
		QRect(kSidePad, 286, kCardWidth - kSidePad * 2, 28),
		Qt::AlignCenter,
		elidedTitle);

	// Performer / Artist
	QFont subFont = p.font();
	subFont.setPixelSize(14);
	subFont.setWeight(QFont::Normal);
	p.setFont(subFont);
	p.setPen(QColor(255, 255, 255, 175));
	const auto subMetrics = QFontMetrics(subFont);
	const auto elidedPerf = subMetrics.elidedText(
		_performer,
		Qt::ElideRight,
		kCardWidth - kSidePad * 2);
	p.drawText(
		QRect(kSidePad, 314, kCardWidth - kSidePad * 2, 22),
		Qt::AlignCenter,
		elidedPerf);

	// Wavy progress bar
	const auto wRect = waveHitRect();
	const auto waveY = wRect.center().y();
	const auto waveLeft = float64(wRect.left());
	const auto waveWidth = float64(wRect.width());
	const auto splitX = waveLeft + waveWidth * _progress;

	// Remaining straight track
	p.setPen(QPen(QColor(255, 255, 255, 65), 3.0, Qt::SolidLine, Qt::RoundCap));
	p.drawLine(QPointF(splitX, waveY), QPointF(wRect.right(), waveY));

	// Elapsed wavy sine line
	if (splitX > waveLeft + 2.0) {
		QPainterPath wavePath;
		constexpr double kWaveAmp = 3.2;
		constexpr double kWaveFreq = 0.24;
		const double phase = _isPlaying ? (_animPhase * 1.6) : 0.0;
		bool first = true;
		for (double x = waveLeft; x <= splitX; x += 2.0) {
			const double dy = kWaveAmp * std::sin((x - waveLeft) * kWaveFreq - phase);
			if (first) {
				wavePath.moveTo(x, waveY + dy);
				first = false;
			} else {
				wavePath.lineTo(x, waveY + dy);
			}
		}
		auto waveColor = _accentColor.lighter(155);
		p.setPen(QPen(waveColor, 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		p.setBrush(Qt::NoBrush);
		p.drawPath(wavePath);

		// Playhead dot
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, 240));
		p.drawEllipse(QPointF(splitX, waveY), 4.5, 4.5);
	}

	// Time labels (0:56 ... 2:44)
	QFont timeFont = p.font();
	timeFont.setPixelSize(12);
	p.setFont(timeFont);
	p.setPen(QColor(255, 255, 255, 165));
	p.drawText(
		QRect(kSidePad, kWaveTop + kWaveHeight, 60, 18),
		Qt::AlignLeft | Qt::AlignVCenter,
		FormatDurationMs(_positionSecs));
	p.drawText(
		QRect(kCardWidth - kSidePad - 60, kWaveTop + kWaveHeight, 60, 18),
		Qt::AlignRight | Qt::AlignVCenter,
		FormatDurationMs(_lengthSecs));

	// Playback controls (Prev / Play-Pause / Next)
	const auto drawControl = [&](const QRect &r, const QString &sym, bool primary) {
		const auto hov = r.contains(_hoverPos);
		p.setPen(Qt::NoPen);
		p.setBrush(primary
			? (hov ? _accentColor.lighter(125) : _accentColor)
			: QColor(255, 255, 255, hov ? 42 : 20));
		p.drawEllipse(r);
		QFont cf = p.font();
		cf.setPixelSize(primary ? 18 : 14);
		p.setFont(cf);
		p.setPen(QColor(255, 255, 255, 245));
		p.drawText(r, Qt::AlignCenter, sym);
	};
	drawControl(prevBtnRect(), QStringLiteral("⏮"), false);
	drawControl(playBtnRect(), _isPlaying ? QStringLiteral("⏸") : QStringLiteral("▶"), true);
	drawControl(nextBtnRect(), QStringLiteral("⏭"), false);

	// Action buttons: "Скопировать" & "Найти трек"
	const auto cRect = copyBtnRect();
	paintPillButton(
		p,
		cRect,
		QStringLiteral("❐  Скопировать"),
		QColor(255, 255, 255, 26),
		QColor(255, 255, 255, 36),
		cRect.contains(_hoverPos));

	const auto fRect = findBtnRect();
	paintPillButton(
		p,
		fRect,
		QStringLiteral("🔍  Найти трек"),
		_accentColor,
		_accentColor.lighter(130),
		fRect.contains(_hoverPos));
}

void MusicPlayerWidget::paintLyricsView(QPainter &p) {
	const auto area = lyricsAreaRect();
	p.save();
	p.setClipRect(area);

	// Small track header inside lyrics view
	QFont hdrFont = p.font();
	hdrFont.setPixelSize(14);
	hdrFont.setWeight(QFont::Bold);
	p.setFont(hdrFont);
	p.setPen(QColor(255, 255, 255, 220));
	const auto hdrText = _performer.isEmpty()
		? _title
		: (_performer + QStringLiteral(" — ") + _title);
	p.drawText(
		QRect(area.left(), area.top(), area.width(), 24),
		Qt::AlignCenter,
		QFontMetrics(hdrFont).elidedText(hdrText, Qt::ElideRight, area.width()));

	const auto textArea = QRect(
		area.left(),
		area.top() + 32,
		area.width(),
		area.height() - 32);
	p.setClipRect(textArea);

	if (_lyricsLoading) {
		QFont lf = p.font();
		lf.setPixelSize(15);
		p.setFont(lf);
		p.setPen(QColor(255, 255, 255, 180));
		p.drawText(textArea, Qt::AlignCenter, QStringLiteral("Загрузка текста песни..."));
		p.restore();
		return;
	}

	if (_lyrics.empty()) {
		QFont lf = p.font();
		lf.setPixelSize(14);
		p.setFont(lf);
		p.setPen(QColor(255, 255, 255, 175));
		p.drawText(
			textArea,
			Qt::AlignCenter | Qt::TextWordWrap,
			_lyricsStatus.isEmpty()
				? QStringLiteral("Текст песни не найден")
				: _lyricsStatus);
		p.restore();
		return;
	}

	// Find active synced line
	int activeIdx = -1;
	if (_lyricsSynced) {
		for (int i = 0; i < int(_lyrics.size()); ++i) {
			if (_lyrics[i].timeMs >= 0 && _lyrics[i].timeMs <= _positionMs + 250) {
				activeIdx = i;
			}
		}
	}

	QFont lineFont = p.font();
	lineFont.setPixelSize(15);
	const auto lineHeight = 30;

	int scrollY = _lyricsScrollY;
	if (_lyricsSynced && activeIdx >= 0) {
		const auto targetY = activeIdx * lineHeight - textArea.height() / 2 + lineHeight;
		scrollY = std::max(0, targetY);
	}

	for (int i = 0; i < int(_lyrics.size()); ++i) {
		const auto y = textArea.top() + i * lineHeight - scrollY;
		if (y + lineHeight < textArea.top() || y > textArea.bottom()) {
			continue;
		}
		const auto isActive = (_lyricsSynced && i == activeIdx);
		lineFont.setWeight(isActive ? QFont::Bold : QFont::Normal);
		lineFont.setPixelSize(isActive ? 16 : 14);
		p.setFont(lineFont);
		p.setPen(isActive
			? QColor(255, 255, 255, 255)
			: QColor(255, 255, 255, _lyricsSynced ? 120 : 210));
		p.drawText(
			QRect(textArea.left(), y, textArea.width(), lineHeight),
			Qt::AlignCenter,
			QFontMetrics(lineFont).elidedText(
				_lyrics[i].text,
				Qt::ElideRight,
				textArea.width()));
	}

	p.restore();
}

void MusicPlayerWidget::fetchLyrics() {
	const auto key = _performer + QStringLiteral("|") + _title;
	if (key == _lyricsLoadedKey && !_lyrics.empty()) {
		return;
	}
	if (_lyricsReply) {
		_lyricsReply->abort();
		_lyricsReply->deleteLater();
		_lyricsReply = nullptr;
	}
	_lyrics.clear();
	_lyricsSynced = false;
	_lyricsScrollY = 0;
	_lyricsLoadedKey = key;

	if (_title.isEmpty() || !_currentDocument) {
		_lyricsLoading = false;
		_lyricsStatus = QStringLiteral("Нет активного трека");
		update();
		return;
	}

	_lyricsLoading = true;
	_lyricsStatus.clear();
	update();

	QUrl url(QStringLiteral("https://lrclib.net/api/get"));
	QUrlQuery q;
	q.addQueryItem(QStringLiteral("track_name"), _title);
	if (!_performer.isEmpty()) {
		q.addQueryItem(QStringLiteral("artist_name"), _performer);
	}
	url.setQuery(q);

	QNetworkRequest req(url);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("LotusGramDesktop/7.5.3"));
	_lyricsReply = _nam.get(req);
	const auto reply = _lyricsReply;
	connect(reply, &QNetworkReply::finished, this, [=] {
		if (_lyricsReply != reply) {
			reply->deleteLater();
			return;
		}
		_lyricsReply = nullptr;
		const auto status = reply->attribute(
			QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const auto body = reply->readAll();
		reply->deleteLater();

		if (status == 200 && !body.isEmpty()) {
			handleLyricsJson(body, false);
			return;
		}

		// Fallback to LRCLIB search endpoint
		QUrl searchUrl(QStringLiteral("https://lrclib.net/api/search"));
		QUrlQuery sq;
		sq.addQueryItem(
			QStringLiteral("q"),
			_performer.isEmpty()
				? _title
				: (_performer + QStringLiteral(" ") + _title));
		searchUrl.setQuery(sq);

		QNetworkRequest sreq(searchUrl);
		sreq.setHeader(
			QNetworkRequest::UserAgentHeader,
			QStringLiteral("LotusGramDesktop/7.5.3"));
		_lyricsReply = _nam.get(sreq);
		const auto sreply = _lyricsReply;
		connect(sreply, &QNetworkReply::finished, this, [=] {
			if (_lyricsReply != sreply) {
				sreply->deleteLater();
				return;
			}
			_lyricsReply = nullptr;
			const auto sbody = sreply->readAll();
			sreply->deleteLater();
			handleLyricsJson(sbody, true);
		});
	});
}

void MusicPlayerWidget::handleLyricsJson(const QByteArray &data, bool isSearch) {
	_lyricsLoading = false;
	const auto doc = QJsonDocument::fromJson(data);
	QJsonObject obj;
	if (isSearch && doc.isArray()) {
		const auto arr = doc.array();
		if (!arr.isEmpty() && arr.first().isObject()) {
			obj = arr.first().toObject();
		}
	} else if (doc.isObject()) {
		obj = doc.object();
	}

	const auto synced = obj.value(QStringLiteral("syncedLyrics")).toString().trimmed();
	const auto plain = obj.value(QStringLiteral("plainLyrics")).toString().trimmed();

	if (!synced.isEmpty()) {
		_lyrics = ParseLrc(synced);
		_lyricsSynced = !_lyrics.empty();
	} else if (!plain.isEmpty()) {
		_lyrics = ParsePlainLyrics(plain);
		_lyricsSynced = false;
	}

	if (_lyrics.empty()) {
		_lyricsStatus = QStringLiteral("Текст песни не найден в базе LRCLIB");
	}
	update();
}

void MusicPlayerWidget::mousePressEvent(QMouseEvent *e) {
	if (e->button() != Qt::LeftButton) {
		return;
	}
	const auto pos = e->pos();

	if (lyricsBtnRect().contains(pos)) {
		_showLyrics = !_showLyrics;
		if (_showLyrics) {
			fetchLyrics();
		}
		update();
		return;
	}

	if (_showLyrics) {
		return;
	}

	if (waveHitRect().contains(pos) && _lengthSecs > 0) {
		_seeking = true;
		const auto wRect = waveHitRect();
		_progress = std::clamp(
			float64(pos.x() - wRect.left()) / float64(wRect.width()),
			0.0,
			1.0);
		if (const auto player = Media::Player::instance()) {
			player->startSeeking(AudioMsgId::Type::Song);
		}
		update();
		return;
	}

	if (playBtnRect().contains(pos)) {
		if (const auto player = Media::Player::instance()) {
			player->playPause(AudioMsgId::Type::Song);
		}
		return;
	}
	if (prevBtnRect().contains(pos)) {
		if (const auto player = Media::Player::instance()) {
			player->previous(AudioMsgId::Type::Song);
		}
		return;
	}
	if (nextBtnRect().contains(pos)) {
		if (const auto player = Media::Player::instance()) {
			player->next(AudioMsgId::Type::Song);
		}
		return;
	}
	if (copyBtnRect().contains(pos)) {
		const auto full = _performer.isEmpty()
			? _title
			: (_performer + QStringLiteral(" — ") + _title);
		QGuiApplication::clipboard()->setText(full);
		_controller->showToast(QStringLiteral("Скопировано: ") + full);
		return;
	}
	if (findBtnRect().contains(pos)) {
		const auto query = _performer.isEmpty()
			? _title
			: (_performer + QStringLiteral(" ") + _title);
		QUrl url(QStringLiteral("https://music.yandex.ru/search"));
		QUrlQuery q;
		q.addQueryItem(QStringLiteral("text"), query);
		url.setQuery(q);
		QDesktopServices::openUrl(url);
		return;
	}
}

void MusicPlayerWidget::mouseMoveEvent(QMouseEvent *e) {
	_hoverPos = e->pos();
	if (_seeking) {
		const auto wRect = waveHitRect();
		_progress = std::clamp(
			float64(e->pos().x() - wRect.left()) / float64(wRect.width()),
			0.0,
			1.0);
		update();
		return;
	}
	const auto overInteractive = lyricsBtnRect().contains(_hoverPos)
		|| (!_showLyrics && (waveHitRect().contains(_hoverPos)
			|| playBtnRect().contains(_hoverPos)
			|| prevBtnRect().contains(_hoverPos)
			|| nextBtnRect().contains(_hoverPos)
			|| copyBtnRect().contains(_hoverPos)
			|| findBtnRect().contains(_hoverPos)));
	setCursor(overInteractive ? Qt::PointingHandCursor : Qt::ArrowCursor);
	update();
}

void MusicPlayerWidget::mouseReleaseEvent(QMouseEvent *e) {
	if (_seeking && e->button() == Qt::LeftButton) {
		_seeking = false;
		if (const auto player = Media::Player::instance()) {
			player->finishSeeking(AudioMsgId::Type::Song, _progress);
		}
		update();
	}
}

void MusicPlayerWidget::wheelEvent(QWheelEvent *e) {
	if (_showLyrics && !_lyrics.empty()) {
		const auto maxScroll = std::max(
			0,
			int(_lyrics.size()) * 30 - lyricsAreaRect().height() + 60);
		_lyricsScrollY = std::clamp(
			_lyricsScrollY - e->angleDelta().y() / 2,
			0,
			maxScroll);
		update();
		e->accept();
	}
}

} // namespace

void ShowMusicPlayerBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(kCardWidth);
		box->setNoContentMargin(true);
		box->addRow(
			object_ptr<MusicPlayerWidget>(
				box,
				controller,
				[=] { box->closeBox(); }),
			QMargins());
	}));
}

} // namespace LotusGram
