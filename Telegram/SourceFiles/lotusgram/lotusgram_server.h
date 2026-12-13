/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include "base/timer.h"

#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QImage>
#include <rpl/event_stream.h>
#include <rpl/lifetime.h>
#include <rpl/producer.h>

#include <memory>
#include <optional>
#include <vector>

class DocumentData;
class PeerData;
class QNetworkAccessManager;

namespace Media::Player {
struct TrackState;
} // namespace Media::Player

namespace LotusGram {

struct BadgeInfo {
	int64 peerId = 0;
	QString iconUrl;
	QString iconName;
	QString title;
	QString description;
	int64 updatedAt = 0;
};

struct RpcTrackInfo {
	uint64 userId = 0;
	QString title;
	QString artist;
	QString source = QStringLiteral("telegram");
	QString clientPlatform = QStringLiteral("desktop");
	int64 durationMs = 0;
	int64 positionMs = 0;
	bool playing = false;
	int64 fetchedElapsedMs = 0;
	QString coverUrl;
	QString previewUrl;

	[[nodiscard]] bool isActive() const;
	[[nodiscard]] int64 livePositionMs() const;
	[[nodiscard]] QString displayLabel() const;
	[[nodiscard]] QString sourceDisplayName() const;
};

struct LyricLine {
	int64 timeMs = 0;
	QString text;
};

struct LyricsResult {
	std::vector<LyricLine> syncedLines;
	QString plainLyrics;
	QString source;

	[[nodiscard]] bool hasSynced() const {
		return !syncedLines.empty();
	}
	[[nodiscard]] bool isEmpty() const {
		return syncedLines.empty() && plainLyrics.trimmed().isEmpty();
	}
};

[[nodiscard]] QColor ExtractAccentColor(
	const QImage &image,
	QColor fallback = QColor(0x4F, 0x78, 0xFF));

class ServerClient final {
public:
	static ServerClient &instance();

	void start();
	void stop();

	// Server Badges
	void syncBadges(bool force = false);
	[[nodiscard]] std::optional<BadgeInfo> badgeForPeer(
		not_null<PeerData*> peer) const;
	[[nodiscard]] QImage badgeIcon(const QString &iconUrl);
	[[nodiscard]] rpl::producer<> badgesUpdated() const {
		return _badgesUpdated.events();
	}

	// Music RPC (Now Playing)
	void fetchUserTrack(uint64 userId, bool force = false);
	[[nodiscard]] std::optional<RpcTrackInfo> trackForUser(
		uint64 userId) const;
	[[nodiscard]] rpl::producer<uint64> rpcUpdated() const {
		return _rpcUpdated.events();
	}

	// Cover Art & Lyrics
	[[nodiscard]] QImage cachedCoverForUrl(const QString &url) const;
	void fetchCoverByUrl(
		const QString &url,
		Fn<void(QImage)> callback = nullptr);
	void fetchTrackCover(
		const QString &artist,
		const QString &title,
		Fn<void(QImage, QString)> callback);
	void fetchLyrics(
		const QString &artist,
		const QString &title,
		int durationSec,
		Fn<void(LyricsResult)> callback);

	[[nodiscard]] static int64 nowMonotonicMs();

private:
	ServerClient();
	~ServerClient();

	struct RemoteRpcCache {
		std::optional<RpcTrackInfo> track;
		int64 fetchedAtMs = 0;
	};

	[[nodiscard]] QString badgesCachePath() const;
	[[nodiscard]] QString iconsCacheDir() const;
	[[nodiscard]] QString iconFilePath(const QString &iconUrl) const;
	[[nodiscard]] uint64 currentSelfUserId() const;
	[[nodiscard]] bool shouldPublishSelfTrack() const;

	void loadBadgesCacheFromDisk();
	void saveBadgesCacheToDisk(const QByteArray &rawJson) const;
	void parseBadgesJson(const QByteArray &rawJson);
	void prewarmBadgeIcons();
	void downloadBadgeIcon(const QString &iconUrl);

	void handleTrackState(const Media::Player::TrackState &state);
	void publishSelfTrack(bool forceHeartbeat);
	void clearSelfTrack();
	void handleHeartbeat();

	void parseLyricsPayload(
		const QString &cacheKey,
		const QByteArray &body,
		bool isSearchArray,
		const QString &fallbackArtist,
		const QString &fallbackTitle);
	void finishLyricsRequest(
		const QString &cacheKey,
		LyricsResult result);

	bool _started = false;
	std::unique_ptr<QNetworkAccessManager> _nam;
	base::Timer _badgesTimer;
	base::Timer _rpcHeartbeatTimer;
	rpl::lifetime _lifetime;

	// Badges state
	bool _badgesSyncing = false;
	int64 _lastBadgesSyncMs = 0;
	QString _badgesEtag;
	QHash<int64, BadgeInfo> _badges;
	QHash<QString, QImage> _badgeIcons;
	QSet<QString> _downloadingBadgeIcons;
	rpl::event_stream<> _badgesUpdated;

	// Music RPC state
	std::optional<RpcTrackInfo> _selfTrack;
	QString _lastPublishedSignature;
	int64 _lastPublishedPosMs = -1;
	int64 _lastPublishedAtMs = 0;
	uint64 _lastPublishedUserId = 0;
	QHash<uint64, RemoteRpcCache> _remoteRpcCache;
	QSet<uint64> _fetchingRpcUsers;
	rpl::event_stream<uint64> _rpcUpdated;

	// Cover art cache
	QHash<QString, QImage> _coverImageCache;
	QHash<QString, QString> _trackCoverUrlCache;
	QHash<QString, std::vector<Fn<void(QImage)>>> _pendingCoverUrlCallbacks;

	// Lyrics cache
	QHash<QString, LyricsResult> _lyricsCache;
	QHash<QString, std::vector<Fn<void(LyricsResult)>>> _pendingLyricsCallbacks;
};

} // namespace LotusGram
