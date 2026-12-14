/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_server.h"

#include "core/application.h"
#include "data/data_document.h"
#include "data/data_peer.h"
#include "data/data_peer_id.h"
#include "lotusgram/lotusgram_settings.h"
#include "main/main_account.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_instance.h"
#include "ui/text/format_song_document_name.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace LotusGram {
namespace {

constexpr auto kServerBaseUrl = "https://195-62-49-251.sslip.io";
constexpr auto kBadgesSyncDebounceMs = int64(60'000);
constexpr auto kBadgesPeriodicSyncMs = crl::time(5 * 60'000);
constexpr auto kRpcCacheTtlMs = int64(10'000);
constexpr auto kRpcActiveTtlMs = int64(120'000);
constexpr auto kRpcHeartbeatMs = crl::time(40'000);
constexpr auto kNetworkTimeoutMs = 8000;

[[nodiscard]] double RelativeLuminance(const QColor &c) {
	auto channel = [](double v) {
		return (v <= 0.03928)
			? (v / 12.92)
			: std::pow((v + 0.055) / 1.055, 2.4);
	};
	return 0.2126 * channel(c.redF())
		+ 0.7152 * channel(c.greenF())
		+ 0.0722 * channel(c.blueF());
}

[[nodiscard]] double ContrastAgainstWhite(const QColor &c) {
	const auto l = RelativeLuminance(c);
	return (1.0 + 0.05) / (l + 0.05);
}

[[nodiscard]] QString CleanLyricsQuery(const QString &input) {
	static const QRegularExpression kParenNoise(
		QStringLiteral(
			R"(\s*[\(\[](?:official\s*(?:audio|video|lyric\s*video|music\s*video|visualizer)|lyrics?|visualizer|slowed|reverb|explicit|hd|hq|remastered(?:\s*\d+)?|audio|prod\.?[^\)\]]*|feat\.?[^\)\]]*|ft\.?[^\)\]]*)[\)\]])"),
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression kFileExt(
		QStringLiteral(R"(\.(?:mp3|flac|m4a|ogg|opus|wav)$)"),
		QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression kMultiSpace(QStringLiteral(R"(\s{2,})"));

	auto out = input.trimmed();
	out.remove(kParenNoise);
	out.remove(kFileExt);
	out.replace(kMultiSpace, QStringLiteral(" "));
	return out.trimmed();
}

[[nodiscard]] std::vector<LyricLine> ParseLrc(const QString &lrc) {
	static const QRegularExpression kTimeRe(
		QStringLiteral(R"(\[(\d{1,3}):(\d{2})(?:\.(\d{1,3}))?\])"));

	std::vector<LyricLine> lines;
	const auto rawLines = lrc.split('\n');
	for (const auto &rawLine : rawLines) {
		auto matches = kTimeRe.globalMatch(rawLine);
		std::vector<int64> timestamps;
		auto lastEnd = 0;
		while (matches.hasNext()) {
			const auto m = matches.next();
			const auto mins = m.captured(1).toLongLong();
			const auto secs = m.captured(2).toLongLong();
			auto ms = int64(0);
			const auto frac = m.captured(3);
			if (frac.size() == 1) {
				ms = frac.toLongLong() * 100;
			} else if (frac.size() == 2) {
				ms = frac.toLongLong() * 10;
			} else if (frac.size() == 3) {
				ms = frac.toLongLong();
			}
			timestamps.push_back((mins * 60 + secs) * 1000 + ms);
			lastEnd = std::max(lastEnd, int(m.capturedEnd()));
		}
		if (timestamps.empty()) {
			continue;
		}
		const auto text = rawLine.mid(lastEnd).trimmed();
		if (text.isEmpty()) {
			continue;
		}
		for (const auto ts : timestamps) {
			lines.push_back({ ts, text });
		}
	}
	std::stable_sort(
		lines.begin(),
		lines.end(),
		[](const LyricLine &a, const LyricLine &b) {
			return a.timeMs < b.timeMs;
		});
	return lines;
}

[[nodiscard]] QNetworkRequest MakeJsonRequest(const QUrl &url) {
	QNetworkRequest req(url);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("LotusGram/Desktop"));
	req.setRawHeader("Accept", "application/json");
	req.setTransferTimeout(kNetworkTimeoutMs);
	return req;
}

} // namespace

int64 ServerClient::nowMonotonicMs() {
	static QElapsedTimer timer = [] {
		QElapsedTimer t;
		t.start();
		return t;
	}();
	return timer.elapsed();
}

bool RpcTrackInfo::isActive() const {
	if (!playing || title.trimmed().isEmpty()) {
		return false;
	}
	return (ServerClient::nowMonotonicMs() - fetchedElapsedMs) < kRpcActiveTtlMs;
}

int64 RpcTrackInfo::livePositionMs() const {
	if (!playing) {
		return std::max<int64>(0, positionMs);
	}
	const auto elapsed = std::max<int64>(
		0,
		ServerClient::nowMonotonicMs() - fetchedElapsedMs);
	const auto live = std::max<int64>(0, positionMs) + elapsed;
	return (durationMs > 0) ? std::min(durationMs, live) : live;
}

QString RpcTrackInfo::displayLabel() const {
	if (!artist.trimmed().isEmpty()) {
		return artist.trimmed() + QStringLiteral(" — ") + title.trimmed();
	}
	return title.trimmed();
}

QString RpcTrackInfo::sourceDisplayName() const {
	const auto s = source.trimmed().toLower();
	if (s == u"spotify"_q) return u"Spotify"_q;
	if (s == u"yandex"_q) return u"Яндекс Музыка"_q;
	if (s == u"youtube_music"_q) return u"YouTube Music"_q;
	if (s == u"youtube"_q) return u"YouTube"_q;
	if (s == u"soundcloud"_q) return u"SoundCloud"_q;
	if (s == u"vk"_q) return u"VK Музыка"_q;
	if (s == u"apple_music"_q) return u"Apple Music"_q;
	if (s == u"deezer"_q) return u"Deezer"_q;
	if (s == u"zvuk"_q) return u"Звук"_q;
	if (s == u"telegram"_q) return u"LotusGram"_q;
	return u"Music"_q;
}

QColor ExtractAccentColor(const QImage &image, QColor fallback) {
	if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
		return fallback;
	}
	const auto tiny = image.scaled(
		12,
		12,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);

	auto bestScore = -1.0f;
	auto bestColor = fallback;
	for (auto y = 0; y < tiny.height(); ++y) {
		for (auto x = 0; x < tiny.width(); ++x) {
			const auto c = tiny.pixelColor(x, y);
			if (c.alpha() < 128) {
				continue;
			}
			float h = 0.f, s = 0.f, v = 0.f;
			c.getHsvF(&h, &s, &v);
			if (v < 0.25f || s < 0.22f) {
				continue;
			}
			const auto score = s * 1.3f + v;
			if (score > bestScore) {
				bestScore = score;
				bestColor = c;
			}
		}
	}
	if (bestScore <= 0.f) {
		return fallback;
	}

	float h = 0.f, s = 0.f, v = 0.f;
	bestColor.getHsvF(&h, &s, &v);
	s = std::clamp(s, 0.45f, 0.85f);
	v = std::clamp(v, 0.68f, 0.95f);
	auto color = QColor::fromHsvF(std::max(0.f, h), s, v);
	for (auto i = 0; i < 16 && ContrastAgainstWhite(color) < 3.5; ++i) {
		color = QColor::fromRgbF(
			color.redF() * 0.92f,
			color.greenF() * 0.92f,
			color.blueF() * 0.92f);
	}
	return color;
}

ServerClient &ServerClient::instance() {
	static ServerClient inst;
	return inst;
}

ServerClient::ServerClient()
: _badgesTimer([=] { syncBadges(false); })
, _rpcHeartbeatTimer([=] { handleHeartbeat(); }) {
}

ServerClient::~ServerClient() {
	stop();
}

void ServerClient::start() {
	if (_started) {
		return;
	}
	_started = true;
	_nam = std::make_unique<QNetworkAccessManager>();

	loadBadgesCacheFromDisk();
	syncBadges(true);
	_badgesTimer.callEach(kBadgesPeriodicSyncMs);

	if (const auto player = Media::Player::instance()) {
		player->updatedNotifier(
		) | rpl::on_next([=](const Media::Player::TrackState &state) {
			handleTrackState(state);
		}, _lifetime);
	}

	Settings::instance().changes(
	) | rpl::on_next([=] {
		if (!shouldPublishSelfTrack()) {
			clearSelfTrack();
		} else if (_selfTrack && _selfTrack->playing) {
			publishSelfTrack(true);
		}
		_badgesUpdated.fire({});
		if (const auto selfId = currentSelfUserId()) {
			_rpcUpdated.fire_copy(selfId);
		}
	}, _lifetime);

	_rpcHeartbeatTimer.callEach(kRpcHeartbeatMs);
}

void ServerClient::stop() {
	if (!_started) {
		return;
	}
	_started = false;
	_badgesTimer.cancel();
	_rpcHeartbeatTimer.cancel();
	_lifetime.destroy();
	_pendingCoverUrlCallbacks.clear();
	_pendingLyricsCallbacks.clear();
	_nam.reset();
}

QString ServerClient::badgesCachePath() const {
	const auto dir = cWorkingDir() + QStringLiteral("tdata");
	QDir().mkpath(dir);
	return dir + QStringLiteral("/lotusgram_badges.json");
}

QString ServerClient::iconsCacheDir() const {
	const auto dir = cWorkingDir() + QStringLiteral("tdata/lotus_badges_icons");
	QDir().mkpath(dir);
	return dir;
}

QString ServerClient::iconFilePath(const QString &iconUrl) const {
	const auto hash = QString::fromLatin1(
		QCryptographicHash::hash(
			iconUrl.toUtf8(),
			QCryptographicHash::Sha256).toHex());
	return iconsCacheDir() + QLatin1Char('/') + hash + QStringLiteral(".png");
}

uint64 ServerClient::currentSelfUserId() const {
	if (!Core::IsAppLaunched()) {
		return 0;
	}
	const auto &account = Core::App().activeAccount();
	if (!account.sessionExists()) {
		return 0;
	}
	return account.session().userId().bare;
}

bool ServerClient::shouldPublishSelfTrack() const {
	const auto &settings = Settings::instance();
	if (!_selfTrack || !_selfTrack->userId || _selfTrack->userId != currentSelfUserId()) {
		return false;
	}
	if (!settings.shareListeningStatus()) {
		return false;
	}
	if (settings.presenceHidden()) {
		return false;
	}
	return true;
}

void ServerClient::loadBadgesCacheFromDisk() {
	QFile file(badgesCachePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject()) {
		return;
	}
	const auto root = doc.object();
	_badgesEtag = root.value(QStringLiteral("etag")).toString();
	const auto raw = root.value(QStringLiteral("payload")).toString().toUtf8();
	if (!raw.isEmpty()) {
		parseBadgesJson(raw);
		prewarmBadgeIcons();
		if (!_badges.isEmpty()) {
			_badgesUpdated.fire({});
		}
	}
}

void ServerClient::saveBadgesCacheToDisk(const QByteArray &rawJson) const {
	QJsonObject root;
	root.insert(QStringLiteral("etag"), _badgesEtag);
	root.insert(QStringLiteral("payload"), QString::fromUtf8(rawJson));
	QFile file(badgesCachePath());
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
	}
}

void ServerClient::parseBadgesJson(const QByteArray &rawJson) {
	const auto doc = QJsonDocument::fromJson(rawJson);
	if (!doc.isObject()) {
		return;
	}
	const auto map = doc.object().value(QStringLiteral("badges")).toObject();
	QHash<int64, BadgeInfo> parsed;
	for (auto it = map.begin(); it != map.end(); ++it) {
		auto ok = false;
		const auto peerId = it.key().toLongLong(&ok);
		if (!ok || !it.value().isObject()) {
			continue;
		}
		const auto obj = it.value().toObject();
		const auto iconUrl = obj.value(QStringLiteral("icon")).toString().trimmed();
		if (iconUrl.isEmpty()) {
			continue;
		}
		BadgeInfo info;
		info.peerId = peerId;
		info.iconUrl = iconUrl;
		info.iconName = obj.value(QStringLiteral("icon_name")).toString().trimmed().toLower();
		const auto dev = info.iconName == u"dev"_q;
		const auto test = info.iconName == u"test"_q;
		if (dev || test || info.iconName == u"sup"_q) {
			info.iconUrl = u"role:"_q + info.iconName;
			if (!_badgeIcons.contains(info.iconUrl)) {
				QImage mark(128, 128, QImage::Format_ARGB32_Premultiplied);
				mark.fill(Qt::transparent);
				QPainter p(&mark);
				p.setRenderHint(QPainter::Antialiasing);
				p.scale(4., 4.);
				QLinearGradient fill(4, 2, 26, 30);
				fill.setColorAt(0., QColor(dev ? 0xC68AFF : test ? 0x58EDDC : 0xFF98BB));
				fill.setColorAt(1., QColor(dev ? 0x8550EA : test ? 0x148AC4 : 0xE44879));
				p.setPen(Qt::NoPen);
				p.setBrush(fill);
				p.drawRoundedRect(QRectF(1, 1, 30, 30), 11, 11);
				p.setPen(QPen(Qt::white, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				p.setBrush(Qt::NoBrush);
				QPainterPath glyph;
				if (dev) {
					glyph.moveTo(11, 11); glyph.lineTo(6, 16); glyph.lineTo(11, 21);
					glyph.moveTo(21, 11); glyph.lineTo(26, 16); glyph.lineTo(21, 21);
					glyph.moveTo(18, 8); glyph.lineTo(14, 24);
				} else if (test) {
					glyph.moveTo(12, 7); glyph.lineTo(20, 7);
					glyph.moveTo(14, 7); glyph.lineTo(14, 13); glyph.lineTo(8, 23);
					glyph.lineTo(24, 23); glyph.lineTo(18, 13); glyph.lineTo(18, 7);
					glyph.moveTo(12, 18); glyph.lineTo(20, 18);
				} else {
					glyph.moveTo(16, 24);
					glyph.cubicTo(0, 13, 11, 4, 16, 12);
					glyph.cubicTo(21, 4, 32, 13, 16, 24);
					p.setBrush(Qt::white);
				}
				p.drawPath(glyph);
				p.end();
				_badgeIcons.insert(info.iconUrl, mark);
			}
		}
		info.title = obj.value(QStringLiteral("title")).toString(
			QStringLiteral("LotusGram")).trimmed();
		info.description = obj.value(QStringLiteral("description")).toString().trimmed();
		info.updatedAt = obj.value(QStringLiteral("updated_at")).toInteger(0);
		parsed.insert(peerId, std::move(info));
	}
	_badges = std::move(parsed);
}

void ServerClient::prewarmBadgeIcons() {
	auto loaded = 0;
	for (const auto &info : _badges) {
		if (info.iconUrl.isEmpty() || _badgeIcons.contains(info.iconUrl)) {
			continue;
		}
		if (loaded >= 64) {
			break;
		}
		QImage img(iconFilePath(info.iconUrl));
		if (!img.isNull()) {
			_badgeIcons.insert(
				info.iconUrl,
				img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
			++loaded;
		} else {
			downloadBadgeIcon(info.iconUrl);
		}
	}
}

void ServerClient::syncBadges(bool force) {
	if (!Settings::instance().showServerBadges()) return;
	if (!_started || !_nam || _badgesSyncing) {
		return;
	}
	const auto now = nowMonotonicMs();
	if (!force && _lastBadgesSyncMs > 0 && (now - _lastBadgesSyncMs) < kBadgesSyncDebounceMs) {
		return;
	}
	_badgesSyncing = true;

	auto req = MakeJsonRequest(
		QUrl(QString::fromLatin1(kServerBaseUrl) + QStringLiteral("/api/v1/badges")));
	if (!_badgesEtag.isEmpty()) {
		req.setRawHeader("If-None-Match", _badgesEtag.toUtf8());
	}

	const auto reply = _nam->get(req);
	QObject::connect(reply, &QNetworkReply::finished, [this, reply] {
		reply->deleteLater();
		_badgesSyncing = false;
		if (!_started) {
			return;
		}
		const auto status = reply->attribute(
			QNetworkRequest::HttpStatusCodeAttribute).toInt();
		_lastBadgesSyncMs = nowMonotonicMs();
		if (status == 304) {
			prewarmBadgeIcons();
			return;
		}
		if (reply->error() != QNetworkReply::NoError || status != 200) {
			return;
		}
		const auto body = reply->readAll();
		const auto etag = QString::fromUtf8(reply->rawHeader("ETag")).trimmed();
		if (!etag.isEmpty()) {
			_badgesEtag = etag;
		}
		parseBadgesJson(body);
		saveBadgesCacheToDisk(body);
		prewarmBadgeIcons();
		_badgesUpdated.fire({});
	});
}

std::optional<BadgeInfo> ServerClient::badgeForPeer(
		not_null<PeerData*> peer) const {
	if (!Settings::instance().showServerBadges() || _badges.isEmpty()) {
		return std::nullopt;
	}
	if (peer->isUser()) {
		const auto uid = int64(peerToUser(peer->id).bare);
		if (const auto it = _badges.constFind(uid); it != _badges.constEnd()) {
			return *it;
		}
		return std::nullopt;
	}
	if (peer->isChat()) {
		const auto cid = int64(peerToChat(peer->id).bare);
		for (const auto candidate : { -cid, cid }) {
			if (const auto it = _badges.constFind(candidate); it != _badges.constEnd()) {
				return *it;
			}
		}
		return std::nullopt;
	}
	if (peer->isChannel()) {
		const auto chId = int64(peerToChannel(peer->id).bare);
		const auto botApiId = -1000000000000LL - chId;
		for (const auto candidate : { botApiId, -chId, chId }) {
			if (const auto it = _badges.constFind(candidate); it != _badges.constEnd()) {
				return *it;
			}
		}
	}
	return std::nullopt;
}

QImage ServerClient::badgeIcon(const QString &iconUrl) {
	if (iconUrl.isEmpty()) {
		return QImage();
	}
	if (const auto it = _badgeIcons.constFind(iconUrl); it != _badgeIcons.constEnd()) {
		return *it;
	}
	QImage diskImg(iconFilePath(iconUrl));
	if (!diskImg.isNull()) {
		const auto conv = diskImg.convertToFormat(QImage::Format_ARGB32_Premultiplied);
		_badgeIcons.insert(iconUrl, conv);
		return conv;
	}
	downloadBadgeIcon(iconUrl);
	return QImage();
}

void ServerClient::downloadBadgeIcon(const QString &iconUrl) {
	if (!_started || !_nam || iconUrl.isEmpty() || _downloadingBadgeIcons.contains(iconUrl)) {
		return;
	}
	_downloadingBadgeIcons.insert(iconUrl);
	QNetworkRequest req((QUrl(iconUrl)));
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("LotusGram/Desktop"));
	req.setTransferTimeout(kNetworkTimeoutMs);
	const auto reply = _nam->get(req);
	QObject::connect(reply, &QNetworkReply::finished, [this, reply, iconUrl] {
		reply->deleteLater();
		_downloadingBadgeIcons.remove(iconUrl);
		if (!_started || reply->error() != QNetworkReply::NoError) {
			return;
		}
		const auto bytes = reply->readAll();
		QImage img;
		if (!img.loadFromData(bytes)) {
			return;
		}
		QFile out(iconFilePath(iconUrl));
		if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			out.write(bytes);
		}
		_badgeIcons.insert(
			iconUrl,
			img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
		_badgesUpdated.fire({});
	});
}

void ServerClient::handleTrackState(const Media::Player::TrackState &state) {
	if (state.id.type() != AudioMsgId::Type::Song) {
		return;
	}
	const auto document = state.id.audio();
	const auto playing = (state.state == Media::Player::State::Playing
		|| state.state == Media::Player::State::Starting
		|| state.state == Media::Player::State::Resuming);

	const auto selfId = currentSelfUserId();
	if (!document || !playing || document->session().userId().bare != selfId) {
		const auto wasPlaying = _selfTrack && _selfTrack->playing;
		if (_selfTrack) {
			_selfTrack->playing = false;
		}
		if (wasPlaying) {
			clearSelfTrack();
			if (selfId) {
				_rpcUpdated.fire_copy(selfId);
			}
		}
		return;
	}

	QString title;
	QString artist;
	if (const auto song = document->song()) {
		title = song->title.trimmed();
		artist = song->performer.trimmed();
	}
	if (title.isEmpty()) {
		const auto formatted = Ui::Text::FormatSongNameFor(document).string();
		const auto dashIdx = formatted.indexOf(QStringLiteral(" — "));
		if (dashIdx > 0) {
			artist = formatted.left(dashIdx).trimmed();
			title = formatted.mid(dashIdx + 3).trimmed();
		} else {
			title = formatted.trimmed();
		}
	}
	if (title.isEmpty()) {
		return;
	}

	const auto freq = (state.frequency > 0) ? state.frequency : 48000;
	const auto durationMs = (state.length > 0)
		? int64((state.length * 1000LL) / freq)
		: int64(document->duration());
	const auto positionMs = (state.position > 0)
		? int64((state.position * 1000LL) / freq)
		: int64(0);

	const auto prevCoverUrl = (_selfTrack
		&& _selfTrack->title == title
		&& _selfTrack->artist == artist)
		? _selfTrack->coverUrl
		: QString();
	const auto prevPreviewUrl = (_selfTrack
		&& _selfTrack->title == title
		&& _selfTrack->artist == artist)
		? _selfTrack->previewUrl
		: QString();

	const auto trackChanged = !_selfTrack
		|| !_selfTrack->playing
		|| _selfTrack->title != title
		|| _selfTrack->artist != artist;

	RpcTrackInfo info;
	info.userId = selfId;
	info.title = title;
	info.artist = artist;
	info.source = QStringLiteral("telegram");
	info.clientPlatform = QStringLiteral("desktop");
	info.durationMs = std::max<int64>(0, durationMs);
	info.positionMs = std::max<int64>(0, positionMs);
	info.playing = true;
	info.fetchedElapsedMs = nowMonotonicMs();
	info.coverUrl = prevCoverUrl;
	info.previewUrl = prevPreviewUrl;
	_selfTrack = info;

	if (trackChanged && selfId) {
		_rpcUpdated.fire_copy(selfId);
	}
	if (_lastPublishedUserId && _lastPublishedUserId != selfId) {
		clearSelfTrack();
	}
	if (shouldPublishSelfTrack()) {
		publishSelfTrack(false);
	} else {
		clearSelfTrack();
	}
}

void ServerClient::handleHeartbeat() {
	if (!_started || !_selfTrack || !_selfTrack->playing) {
		return;
	}
	if (!shouldPublishSelfTrack()) {
		clearSelfTrack();
		return;
	}
	publishSelfTrack(true);
}

void ServerClient::publishSelfTrack(bool forceHeartbeat) {
	if (!shouldPublishSelfTrack()) return;
	if (!_started || !_nam || !_selfTrack || !_selfTrack->playing) {
		return;
	}
	const auto selfId = currentSelfUserId();
	if (!selfId) {
		return;
	}
	_selfTrack->userId = selfId;

	const auto now = nowMonotonicMs();
	const auto sig = _selfTrack->artist + QStringLiteral("::") + _selfTrack->title;
	const auto livePos = _selfTrack->livePositionMs();
	const auto expectedPos = (_lastPublishedPosMs >= 0)
		? (_lastPublishedPosMs + std::max<int64>(0, now - _lastPublishedAtMs))
		: int64(-1);
	const auto seekJumped = (expectedPos >= 0)
		&& (std::abs(livePos - expectedPos) > 2500);
	const auto heartbeatDue = (now - _lastPublishedAtMs) >= kRpcHeartbeatMs;

	if (!forceHeartbeat
		&& sig == _lastPublishedSignature
		&& !seekJumped
		&& !heartbeatDue) {
		return;
	}

	_lastPublishedSignature = sig;
	_lastPublishedPosMs = livePos;
	_lastPublishedAtMs = now;
	_lastPublishedUserId = selfId;

	QJsonObject body;
	body.insert(QStringLiteral("user_id"), qint64(selfId));
	body.insert(QStringLiteral("client_token"), Settings::instance().rpcClientToken());
	body.insert(QStringLiteral("title"), _selfTrack->title);
	body.insert(QStringLiteral("artist"), _selfTrack->artist);
	body.insert(QStringLiteral("source"), _selfTrack->source);
	body.insert(QStringLiteral("client_platform"), QStringLiteral("desktop"));
	body.insert(QStringLiteral("duration_ms"), qint64(_selfTrack->durationMs));
	body.insert(QStringLiteral("position_ms"), qint64(livePos));
	body.insert(QStringLiteral("playing"), true);

	auto req = MakeJsonRequest(
		QUrl(QString::fromLatin1(kServerBaseUrl) + QStringLiteral("/api/v1/rpc/update")));
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

	const auto reply = _nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
	QObject::connect(reply, &QNetworkReply::finished, [this, reply, selfId, sig] {
		reply->deleteLater();
		if (!_started || reply->error() != QNetworkReply::NoError) {
			return;
		}
		const auto doc = QJsonDocument::fromJson(reply->readAll());
		if (!doc.isObject()) {
			return;
		}
		const auto obj = doc.object();
		const auto coverUrl = obj.value(QStringLiteral("cover_url")).toString().trimmed();
		const auto previewUrl = obj.value(QStringLiteral("preview_url")).toString().trimmed();
		if (_selfTrack
			&& (_selfTrack->artist + QStringLiteral("::") + _selfTrack->title) == sig) {
			auto changed = false;
			if (!coverUrl.isEmpty() && _selfTrack->coverUrl != coverUrl) {
				_selfTrack->coverUrl = coverUrl;
				changed = true;
			}
			if (!previewUrl.isEmpty() && _selfTrack->previewUrl != previewUrl) {
				_selfTrack->previewUrl = previewUrl;
				changed = true;
			}
			if (!coverUrl.isEmpty()) {
				fetchCoverByUrl(coverUrl, [this, selfId](QImage) {
					_rpcUpdated.fire_copy(selfId);
				});
			}
			if (changed) {
				_rpcUpdated.fire_copy(selfId);
			}
		}
	});
}

void ServerClient::clearSelfTrack() {
	if (!_started || !_nam || _lastPublishedUserId == 0) {
		return;
	}
	const auto uid = _lastPublishedUserId;
	_lastPublishedUserId = 0;
	_lastPublishedSignature.clear();
	_lastPublishedPosMs = -1;

	QJsonObject body;
	body.insert(QStringLiteral("user_id"), qint64(uid));
	body.insert(QStringLiteral("client_token"), Settings::instance().rpcClientToken());

	auto req = MakeJsonRequest(
		QUrl(QString::fromLatin1(kServerBaseUrl) + QStringLiteral("/api/v1/rpc/clear")));
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));

	const auto reply = _nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
	QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

void ServerClient::fetchUserTrack(uint64 userId, bool force) {
	if (!Settings::instance().showListeningInProfile() || userId == currentSelfUserId()) return;
	if (!_started || !_nam || userId == 0) {
		return;
	}
	const auto now = nowMonotonicMs();
	if (!force) {
		if (const auto it = _remoteRpcCache.constFind(userId); it != _remoteRpcCache.constEnd()) {
			if ((now - it->fetchedAtMs) < kRpcCacheTtlMs) {
				return;
			}
		}
	}
	if (_fetchingRpcUsers.contains(userId)) {
		return;
	}
	_fetchingRpcUsers.insert(userId);

	auto req = MakeJsonRequest(
		QUrl(QString::fromLatin1(kServerBaseUrl)
			+ QStringLiteral("/api/v1/rpc/")
			+ QString::number(userId)));
	const auto reply = _nam->get(req);
	QObject::connect(reply, &QNetworkReply::finished, [this, reply, userId] {
		reply->deleteLater();
		_fetchingRpcUsers.remove(userId);
		if (!_started || reply->error() != QNetworkReply::NoError) {
			return;
		}
		const auto doc = QJsonDocument::fromJson(reply->readAll());
		if (!doc.isObject()) {
			return;
		}
		const auto obj = doc.object();
		const auto nowMs = nowMonotonicMs();
		if (!obj.value(QStringLiteral("active")).toBool(false)) {
			_remoteRpcCache.insert(userId, { std::nullopt, nowMs });
			_rpcUpdated.fire_copy(userId);
			return;
		}
		RpcTrackInfo track;
		track.userId = userId;
		track.title = obj.value(QStringLiteral("title")).toString().trimmed();
		track.artist = obj.value(QStringLiteral("artist")).toString().trimmed();
		track.source = obj.value(QStringLiteral("source")).toString(QStringLiteral("telegram"));
		track.clientPlatform = obj.value(QStringLiteral("client_platform")).toString(QStringLiteral("android"));
		track.durationMs = std::max<int64>(0, obj.value(QStringLiteral("duration_ms")).toInteger(0));
		const auto rawPos = std::max<int64>(0, obj.value(QStringLiteral("position_ms")).toInteger(0));
		const auto updatedAt = obj.value(QStringLiteral("updated_at")).toInteger(0);
		const auto serverNow = obj.value(QStringLiteral("server_now")).toInteger(0);
		const auto drift = (serverNow > updatedAt && updatedAt > 0)
			? (serverNow - updatedAt)
			: int64(0);
		track.playing = obj.value(QStringLiteral("playing")).toBool(true);
		const auto adjPos = track.playing ? (rawPos + drift) : rawPos;
		track.positionMs = (track.durationMs > 0)
			? std::min(track.durationMs, adjPos)
			: adjPos;
		track.fetchedElapsedMs = nowMs;
		track.coverUrl = obj.value(QStringLiteral("cover_url")).toString().trimmed();
		track.previewUrl = obj.value(QStringLiteral("preview_url")).toString().trimmed();

		if (track.title.isEmpty()) {
			_remoteRpcCache.insert(userId, { std::nullopt, nowMs });
		} else {
			const auto coverUrl = track.coverUrl;
			_remoteRpcCache.insert(userId, { track, nowMs });
			if (!coverUrl.isEmpty()) {
				fetchCoverByUrl(coverUrl, [this, userId](QImage) {
					_rpcUpdated.fire_copy(userId);
				});
			}
		}
		_rpcUpdated.fire_copy(userId);
	});
}

std::optional<RpcTrackInfo> ServerClient::trackForUser(uint64 userId) const {
	if (!userId || !Settings::instance().showListeningInProfile()) {
		return std::nullopt;
	}
	if (userId == currentSelfUserId()) {
		if (_selfTrack && _selfTrack->isActive()) {
			return _selfTrack;
		}
	}
	if (const auto it = _remoteRpcCache.constFind(userId); it != _remoteRpcCache.constEnd()) {
		if (it->track && it->track->isActive()) {
			return it->track;
		}
	}
	return std::nullopt;
}

QImage ServerClient::cachedCoverForUrl(const QString &url) const {
	if (url.isEmpty()) {
		return QImage();
	}
	return _coverImageCache.value(url);
}

void ServerClient::fetchCoverByUrl(
		const QString &url,
		Fn<void(QImage)> callback) {
	if (url.isEmpty()) {
		if (callback) {
			callback(QImage());
		}
		return;
	}
	if (const auto it = _coverImageCache.constFind(url); it != _coverImageCache.constEnd()) {
		if (callback) {
			callback(*it);
		}
		return;
	}
	if (!_started || !_nam) {
		if (callback) {
			callback(QImage());
		}
		return;
	}
	auto &list = _pendingCoverUrlCallbacks[url];
	const auto alreadyFetching = !list.empty();
	if (callback) {
		list.push_back(std::move(callback));
	}
	if (alreadyFetching) {
		return;
	}

	QNetworkRequest req((QUrl(url)));
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("LotusGram/Desktop"));
	req.setTransferTimeout(kNetworkTimeoutMs);
	const auto reply = _nam->get(req);
	QObject::connect(reply, &QNetworkReply::finished, [this, reply, url] {
		reply->deleteLater();
		QImage img;
		if (_started && reply->error() == QNetworkReply::NoError) {
			if (img.loadFromData(reply->readAll())) {
				img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
				if (_coverImageCache.size() > 64) {
					_coverImageCache.clear();
				}
				_coverImageCache.insert(url, img);
			}
		}
		const auto callbacks = _pendingCoverUrlCallbacks.take(url);
		for (const auto &cb : callbacks) {
			if (cb) {
				cb(img);
			}
		}
	});
}

void ServerClient::fetchTrackCover(
		const QString &artist,
		const QString &title,
		Fn<void(QImage, QString)> callback) {
	if (!callback) {
		return;
	}
	const auto key = artist.trimmed().toLower()
		+ QStringLiteral("::")
		+ title.trimmed().toLower();
	if (title.trimmed().isEmpty() || !_started || !_nam) {
		callback(QImage(), QString());
		return;
	}
	if (const auto it = _trackCoverUrlCache.constFind(key); it != _trackCoverUrlCache.constEnd()) {
		const auto url = *it;
		if (url.isEmpty()) {
			callback(QImage(), QString());
			return;
		}
		fetchCoverByUrl(url, [cb = std::move(callback), url](QImage img) {
			cb(std::move(img), url);
		});
		return;
	}

	QUrl url(QString::fromLatin1(kServerBaseUrl) + QStringLiteral("/api/v1/track/cover"));
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("artist"), artist.trimmed());
	query.addQueryItem(QStringLiteral("title"), title.trimmed());
	url.setQuery(query);

	const auto reply = _nam->get(MakeJsonRequest(url));
	QObject::connect(reply, &QNetworkReply::finished, [this, reply, key, cb = std::move(callback)]() mutable {
		reply->deleteLater();
		if (!_started || reply->error() != QNetworkReply::NoError) {
			cb(QImage(), QString());
			return;
		}
		const auto doc = QJsonDocument::fromJson(reply->readAll());
		const auto coverUrl = doc.isObject()
			? doc.object().value(QStringLiteral("cover_url")).toString().trimmed()
			: QString();
		if (_trackCoverUrlCache.size() > 256) {
			_trackCoverUrlCache.clear();
		}
		_trackCoverUrlCache.insert(key, coverUrl);
		if (coverUrl.isEmpty()) {
			cb(QImage(), QString());
			return;
		}
		fetchCoverByUrl(coverUrl, [cb = std::move(cb), coverUrl](QImage img) {
			cb(std::move(img), coverUrl);
		});
	});
}

void ServerClient::fetchLyrics(
		const QString &artist,
		const QString &title,
		int durationSec,
		Fn<void(LyricsResult)> callback) {
	if (!callback) {
		return;
	}
	const auto cleanArtist = CleanLyricsQuery(artist);
	const auto cleanTitle = CleanLyricsQuery(title);
	if (cleanTitle.isEmpty() || !_started || !_nam) {
		callback({});
		return;
	}
	const auto key = cleanArtist.toLower()
		+ QStringLiteral("::")
		+ cleanTitle.toLower();
	if (const auto it = _lyricsCache.constFind(key); it != _lyricsCache.constEnd()) {
		callback(*it);
		return;
	}
	auto &pending = _pendingLyricsCallbacks[key];
	const auto alreadyFetching = !pending.empty();
	pending.push_back(std::move(callback));
	if (alreadyFetching) {
		return;
	}

	QUrl getUrl(QStringLiteral("https://lrclib.net/api/get"));
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("track_name"), cleanTitle);
	if (!cleanArtist.isEmpty()) {
		query.addQueryItem(QStringLiteral("artist_name"), cleanArtist);
	}
	if (durationSec > 0) {
		query.addQueryItem(QStringLiteral("duration"), QString::number(durationSec));
	}
	getUrl.setQuery(query);

	const auto reply = _nam->get(MakeJsonRequest(getUrl));
	QObject::connect(reply, &QNetworkReply::finished, [this, reply, key, cleanArtist, cleanTitle] {
		reply->deleteLater();
		if (!_started) {
			return;
		}
		if (reply->error() == QNetworkReply::NoError) {
			parseLyricsPayload(key, reply->readAll(), false, cleanArtist, cleanTitle);
			return;
		}
		// Fallback to /api/search
		QUrl searchUrl(QStringLiteral("https://lrclib.net/api/search"));
		QUrlQuery q;
		q.addQueryItem(
			QStringLiteral("q"),
			(cleanArtist.isEmpty() ? cleanTitle : (cleanArtist + QLatin1Char(' ') + cleanTitle)));
		searchUrl.setQuery(q);
		const auto reply2 = _nam->get(MakeJsonRequest(searchUrl));
		QObject::connect(reply2, &QNetworkReply::finished, [this, reply2, key, cleanArtist, cleanTitle] {
			reply2->deleteLater();
			if (!_started) {
				return;
			}
			if (reply2->error() == QNetworkReply::NoError) {
				parseLyricsPayload(key, reply2->readAll(), true, cleanArtist, cleanTitle);
			} else {
				finishLyricsRequest(key, {});
			}
		});
	});
}

void ServerClient::parseLyricsPayload(
		const QString &cacheKey,
		const QByteArray &body,
		bool isSearchArray,
		const QString &fallbackArtist,
		const QString &fallbackTitle) {
	const auto doc = QJsonDocument::fromJson(body);
	auto extractObj = [](const QJsonObject &obj) -> LyricsResult {
		LyricsResult res;
		const auto synced = obj.value(QStringLiteral("syncedLyrics")).toString().trimmed();
		const auto plain = obj.value(QStringLiteral("plainLyrics")).toString().trimmed();
		if (!synced.isEmpty()) {
			res.syncedLines = ParseLrc(synced);
		}
		res.plainLyrics = plain;
		if (!res.isEmpty()) {
			res.source = QStringLiteral("LRCLIB");
		}
		return res;
	};

	LyricsResult result;
	if (!isSearchArray && doc.isObject()) {
		result = extractObj(doc.object());
	} else if (isSearchArray && doc.isArray()) {
		for (const auto &val : doc.array()) {
			if (!val.isObject()) {
				continue;
			}
			auto candidate = extractObj(val.toObject());
			if (candidate.hasSynced()) {
				result = std::move(candidate);
				break;
			}
			if (result.isEmpty() && !candidate.isEmpty()) {
				result = std::move(candidate);
			}
		}
	}

	if (!isSearchArray && result.isEmpty() && _nam) {
		QUrl searchUrl(QStringLiteral("https://lrclib.net/api/search"));
		QUrlQuery q;
		q.addQueryItem(
			QStringLiteral("q"),
			(fallbackArtist.isEmpty()
				? fallbackTitle
				: (fallbackArtist + QLatin1Char(' ') + fallbackTitle)));
		searchUrl.setQuery(q);
		const auto reply2 = _nam->get(MakeJsonRequest(searchUrl));
		QObject::connect(reply2, &QNetworkReply::finished, [this, reply2, cacheKey, fallbackArtist, fallbackTitle] {
			reply2->deleteLater();
			if (!_started) {
				return;
			}
			if (reply2->error() == QNetworkReply::NoError) {
				parseLyricsPayload(cacheKey, reply2->readAll(), true, fallbackArtist, fallbackTitle);
			} else {
				finishLyricsRequest(cacheKey, {});
			}
		});
		return;
	}

	finishLyricsRequest(cacheKey, std::move(result));
}

void ServerClient::finishLyricsRequest(
		const QString &cacheKey,
		LyricsResult result) {
	if (_lyricsCache.size() > 128) {
		_lyricsCache.clear();
	}
	_lyricsCache.insert(cacheKey, result);
	const auto callbacks = _pendingLyricsCallbacks.take(cacheKey);
	for (const auto &cb : callbacks) {
		if (cb) {
			cb(result);
		}
	}
}

} // namespace LotusGram
