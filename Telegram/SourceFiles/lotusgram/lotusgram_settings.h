/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include <QtCore/QString>
#include <map>
#include <memory>
#include <rpl/event_stream.h>
#include <rpl/producer.h>
#include <rpl/variable.h>

namespace LotusGram {

class Settings final {
public:
	static Settings &instance();

	void load();
	void save() const;

	Settings &ghost(uint64 id);
	bool customGhost(uint64 id) const { return _accounts.count(id) != 0; }
	void setCustomGhost(uint64 id, bool custom);
	int locks() const { return _locks; }
	void setLocks(int mask) { _locks = mask & 31; notifyChanged(); }
	int silentMode() const { return _silent; }
	void setSilentMode(int mode) { _silent = mode; notifyChanged(); }
	bool playerEnabled() const { return _player; }
	void setPlayerEnabled(bool on) { _player = on; notifyChanged(); }
	bool materialEnabled() const { return _material; }
	void setMaterialEnabled(bool on) { _material = on; notifyChanged(); }
	bool presenceHidden() const;
	// Ghost Mode settings

	[[nodiscard]] bool sendReadMessagesRaw() const { return _sendReadMessages; }
	void setSendReadMessages(bool value);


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

	std::map<uint64, std::unique_ptr<Settings>> _accounts;
	int _locks = 0;
	int _silent = 0;
	bool _player = true;
	bool _material = true;
	bool _loaded = false;

	// Ghost mode (true = normal Telegram behavior, false = ghost/suppressed)
	bool _sendReadMessages = true;
	bool _sendReadStories = true;
	bool _sendOnlinePackets = true;
	bool _sendUploadProgress = true;
	bool _sendOfflinePacketAfterOnline = false;
	bool _markReadAfterSend = false;
	bool _useScheduledMessages = false;

	// Appearance & Formatting
	bool _liquidGlassEnabled = false;
	bool _showExactNumbers = false;
	bool _showSecondsInTime = false;

	// Discord RPC & Music
	bool _discordRpcEnabled = false;
	bool _discordRpcShowMusic = true;
	bool _discordRpcShowIdle = true;
	QString _discordRpcClientId = QStringLiteral("1359570425982943352");
	bool _showListeningInProfile = false;

	// Server Badges & Music RPC
	bool _showServerBadges = true;
	bool _shareListeningStatus = false;
	bool _hideListeningInGhost = true;
	QString _rpcClientToken;

	rpl::variable<bool> _liquidGlassVar = false;
	rpl::event_stream<> _changes;
};

} // namespace LotusGram
