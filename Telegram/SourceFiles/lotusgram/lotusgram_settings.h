/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include <QtCore/QString>
#include <rpl/event_stream.h>
#include <rpl/producer.h>
#include <rpl/variable.h>

namespace LotusGram {

class Settings final {
public:
	static Settings &instance();

	void load();
	void save() const;

	// Ghost Mode settings
	[[nodiscard]] bool sendReadMessages() const {
		return _sendReadMessages || _allowReadDepth > 0;
	}
	[[nodiscard]] bool sendReadMessagesRaw() const { return _sendReadMessages; }
	void setSendReadMessages(bool value);

	struct ScopedAllowRead final {
		ScopedAllowRead() { ++Settings::instance()._allowReadDepth; }
		~ScopedAllowRead() { --Settings::instance()._allowReadDepth; }
		ScopedAllowRead(const ScopedAllowRead &) = delete;
		ScopedAllowRead &operator=(const ScopedAllowRead &) = delete;
	};

	[[nodiscard]] bool sendReadStories() const { return _sendReadStories; }
	void setSendReadStories(bool value);

	[[nodiscard]] bool sendOnlinePackets() const { return _sendOnlinePackets; }
	void setSendOnlinePackets(bool value);

	[[nodiscard]] bool sendUploadProgress() const { return _sendUploadProgress; }
	void setSendUploadProgress(bool value);

	[[nodiscard]] bool sendOfflinePacketAfterOnline() const {
		return _sendOfflinePacketAfterOnline;
	}
	void setSendOfflinePacketAfterOnline(bool value);

	[[nodiscard]] bool markReadAfterSend() const { return _markReadAfterSend; }
	void setMarkReadAfterSend(bool value);

	[[nodiscard]] bool useScheduledMessages() const {
		return _useScheduledMessages;
	}
	void setUseScheduledMessages(bool value);

	// Appearance & Formatting
	[[nodiscard]] bool liquidGlassEnabled() const {
		return _liquidGlassEnabled;
	}
	void setLiquidGlassEnabled(bool value);
	[[nodiscard]] rpl::producer<bool> liquidGlassEnabledValue() const;

	[[nodiscard]] bool showExactNumbers() const { return _showExactNumbers; }
	void setShowExactNumbers(bool value);

	[[nodiscard]] bool showSecondsInTime() const { return _showSecondsInTime; }
	void setShowSecondsInTime(bool value);

	[[nodiscard]] bool isGhostModeActive() const;
	void setGhostModeEnabled(bool enabled);
	[[nodiscard]] rpl::producer<bool> ghostModeActiveValue() const;

	// Discord RPC & Profile Listening settings
	[[nodiscard]] bool discordRpcEnabled() const { return _discordRpcEnabled; }
	void setDiscordRpcEnabled(bool value);

	[[nodiscard]] bool discordRpcShowMusic() const { return _discordRpcShowMusic; }
	void setDiscordRpcShowMusic(bool value);

	[[nodiscard]] bool discordRpcShowIdle() const { return _discordRpcShowIdle; }
	void setDiscordRpcShowIdle(bool value);

	[[nodiscard]] QString discordRpcClientId() const { return _discordRpcClientId; }
	void setDiscordRpcClientId(const QString &value);

	[[nodiscard]] bool showListeningInProfile() const {
		return _showListeningInProfile;
	}
	void setShowListeningInProfile(bool value);

	// LotusGram Server Badges & Music RPC
	[[nodiscard]] bool showServerBadges() const {
		return _showServerBadges;
	}
	void setShowServerBadges(bool value);

	[[nodiscard]] bool shareListeningStatus() const {
		return _shareListeningStatus;
	}
	void setShareListeningStatus(bool value);

	[[nodiscard]] bool hideListeningInGhost() const {
		return _hideListeningInGhost;
	}
	void setHideListeningInGhost(bool value);

	[[nodiscard]] QString rpcClientToken() const {
		return _rpcClientToken;
	}

	[[nodiscard]] rpl::producer<> changes() const { return _changes.events(); }

private:
	Settings();

	[[nodiscard]] QString settingsFilePath() const;
	void notifyChanged();

	bool _loaded = false;
	int _allowReadDepth = 0;

	// Ghost mode (true = normal Telegram behavior, false = ghost/suppressed)
	bool _sendReadMessages = true;
	bool _sendReadStories = true;
	bool _sendOnlinePackets = true;
	bool _sendUploadProgress = true;
	bool _sendOfflinePacketAfterOnline = false;
	bool _markReadAfterSend = true;
	bool _useScheduledMessages = false;

	// Appearance & Formatting
	bool _liquidGlassEnabled = false;
	bool _showExactNumbers = false;
	bool _showSecondsInTime = false;

	// Discord RPC & Music
	bool _discordRpcEnabled = true;
	bool _discordRpcShowMusic = true;
	bool _discordRpcShowIdle = true;
	QString _discordRpcClientId = QStringLiteral("1359570425982943352");
	bool _showListeningInProfile = true;

	// Server Badges & Music RPC
	bool _showServerBadges = true;
	bool _shareListeningStatus = true;
	bool _hideListeningInGhost = true;
	QString _rpcClientToken;

	rpl::variable<bool> _ghostModeActive = false;
	rpl::variable<bool> _liquidGlassVar = false;
	rpl::event_stream<> _changes;
};

} // namespace LotusGram
