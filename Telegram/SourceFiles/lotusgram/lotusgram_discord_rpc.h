/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include "base/timer.h"

#include <QtCore/QString>
#include <rpl/lifetime.h>
#include <rpl/producer.h>
#include <rpl/variable.h>

#include <cstdint>

namespace Media::Player {
struct TrackState;
} // namespace Media::Player

namespace LotusGram {

class DiscordRpc final {
public:
	static DiscordRpc &instance();

	void start();
	void stop();

	[[nodiscard]] QString currentTrackText() const {
		return _currentTrackText.current();
	}
	[[nodiscard]] rpl::producer<QString> currentTrackTextValue() const {
		return _currentTrackText.value();
	}

private:
	DiscordRpc();
	~DiscordRpc();

	void handleTrackState(const Media::Player::TrackState &state);
	void syncPresence(bool force = false);

	bool ensureConnected();
	void disconnectPipe();
	bool writeFrame(uint32_t opcode, const QByteArray &payload);
	void drainIncoming();

	bool _started = false;
	void *_pipe = nullptr; // HANDLE on Windows
	QString _connectedClientId;
	int64_t _appStartTimestamp = 0;

	// Current playing music state
	bool _isPlaying = false;
	QString _trackTitle;
	QString _trackPerformer;
	int64_t _trackStartTs = 0;
	int64_t _trackEndTs = 0;
	QString _lastSentSignature;

	rpl::variable<QString> _currentTrackText;
	base::Timer _reconnectTimer;
	rpl::lifetime _lifetime;
};

} // namespace LotusGram
