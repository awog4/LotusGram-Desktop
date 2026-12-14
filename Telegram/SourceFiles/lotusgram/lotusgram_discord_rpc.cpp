/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_discord_rpc.h"

#include "data/data_document.h"
#include "lotusgram/lotusgram_settings.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_instance.h"
#include "ui/text/format_song_document_name.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace LotusGram {
namespace {

constexpr uint32_t kOpcodeHandshake = 0;
constexpr uint32_t kOpcodeFrame = 1;
constexpr uint32_t kOpcodeClose = 2;
constexpr crl::time kReconnectInterval = 5000;

} // namespace

DiscordRpc &DiscordRpc::instance() {
	static DiscordRpc inst;
	return inst;
}

DiscordRpc::DiscordRpc()
: _reconnectTimer([=] { syncPresence(false); }) {
}

DiscordRpc::~DiscordRpc() {
	stop();
}

void DiscordRpc::start() {
	if (_started) {
		return;
	}
	_started = true;
	_appStartTimestamp = QDateTime::currentSecsSinceEpoch();

	if (const auto player = Media::Player::instance()) {
		player->updatedNotifier(
		) | rpl::on_next([=](const Media::Player::TrackState &state) {
			handleTrackState(state);
		}, _lifetime);
	}

	Settings::instance().changes(
	) | rpl::on_next([=] {
		if (!Settings::instance().discordRpcEnabled() || Settings::instance().presenceHidden()) {
			disconnectPipe();
			_lastSentSignature.clear();
		} else {
			if (_connectedClientId != Settings::instance().discordRpcClientId()) {
				disconnectPipe();
				_lastSentSignature.clear();
			}
			syncPresence(true);
		}
	}, _lifetime);

	_reconnectTimer.callEach(kReconnectInterval);
	syncPresence(true);
}

void DiscordRpc::stop() {
	if (!_started) {
		return;
	}
	_started = false;
	_reconnectTimer.cancel();
	_lifetime.destroy();
	disconnectPipe();
	_currentTrackText = QString();
	_lastSentSignature.clear();
}

void DiscordRpc::handleTrackState(const Media::Player::TrackState &state) {
	if (state.id.type() != AudioMsgId::Type::Song) {
		return;
	}
	const auto document = state.id.audio();
	const auto playing = (state.state == Media::Player::State::Playing
		|| state.state == Media::Player::State::Starting
		|| state.state == Media::Player::State::Resuming);

	if (!document || !playing) {
		const auto wasPlaying = _isPlaying;
		_isPlaying = false;
		_trackTitle.clear();
		_trackPerformer.clear();
		_trackStartTs = 0;
		_trackEndTs = 0;
		_currentTrackText = QString();
		if (wasPlaying) {
			syncPresence(true);
		}
		return;
	}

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

	const auto displayText = performer.isEmpty()
		? title
		: (performer + QStringLiteral(" — ") + title);

	const auto nowSecs = QDateTime::currentSecsSinceEpoch();
	int64_t startTs = 0;
	int64_t endTs = 0;
	if (state.frequency > 0 && state.length > 0) {
		const auto posSecs = state.position / state.frequency;
		const auto lenSecs = state.length / state.frequency;
		startTs = nowSecs - posSecs;
		endTs = startTs + lenSecs;
	}

	const auto trackChanged = (!_isPlaying
		|| _trackTitle != title
		|| _trackPerformer != performer
		|| std::abs(_trackStartTs - startTs) > 3);

	_isPlaying = true;
	_trackTitle = title;
	_trackPerformer = performer;
	_trackStartTs = startTs;
	_trackEndTs = endTs;
	_currentTrackText = displayText;

	if (trackChanged) {
		syncPresence(false);
	}
}

bool DiscordRpc::ensureConnected() {
#ifdef Q_OS_WIN
	if (_pipe && _pipe != INVALID_HANDLE_VALUE) {
		drainIncoming();
		return true;
	}
	const auto clientId = Settings::instance().discordRpcClientId();
	if (clientId.isEmpty()) {
		return false;
	}
	for (int i = 0; i < 10; ++i) {
		const auto pipeName = QStringLiteral("\\\\.\\pipe\\discord-ipc-%1").arg(i);
		const auto wideName = pipeName.toStdWString();
		HANDLE h = CreateFileW(
			wideName.c_str(),
			GENERIC_READ | GENERIC_WRITE,
			0,
			nullptr,
			OPEN_EXISTING,
			0,
			nullptr);
		if (h != INVALID_HANDLE_VALUE) {
			_pipe = h;
			_connectedClientId = clientId;

			QJsonObject handshake;
			handshake.insert(QStringLiteral("v"), 1);
			handshake.insert(QStringLiteral("client_id"), clientId);
			const auto payload = QJsonDocument(handshake).toJson(
				QJsonDocument::Compact);
			if (!writeFrame(kOpcodeHandshake, payload)) {
				disconnectPipe();
				return false;
			}
			drainIncoming();
			return true;
		}
	}
#endif // Q_OS_WIN
	return false;
}

void DiscordRpc::disconnectPipe() {
#ifdef Q_OS_WIN
	if (_pipe && _pipe != INVALID_HANDLE_VALUE) {
		writeFrame(kOpcodeClose, QByteArrayLiteral("{}"));
		CloseHandle(static_cast<HANDLE>(_pipe));
	}
	_pipe = nullptr;
	_connectedClientId.clear();
#endif // Q_OS_WIN
}

bool DiscordRpc::writeFrame(uint32_t opcode, const QByteArray &payload) {
#ifdef Q_OS_WIN
	if (!_pipe || _pipe == INVALID_HANDLE_VALUE) {
		return false;
	}
	uint32_t header[2] = { opcode, static_cast<uint32_t>(payload.size()) };
	DWORD written = 0;
	if (!WriteFile(
			static_cast<HANDLE>(_pipe),
			header,
			sizeof(header),
			&written,
			nullptr) || written != sizeof(header)) {
		return false;
	}
	if (!payload.isEmpty()) {
		if (!WriteFile(
				static_cast<HANDLE>(_pipe),
				payload.constData(),
				static_cast<DWORD>(payload.size()),
				&written,
				nullptr) || written != static_cast<DWORD>(payload.size())) {
			return false;
		}
	}
	return true;
#else
	Q_UNUSED(opcode);
	Q_UNUSED(payload);
	return false;
#endif // Q_OS_WIN
}

void DiscordRpc::drainIncoming() {
#ifdef Q_OS_WIN
	if (!_pipe || _pipe == INVALID_HANDLE_VALUE) {
		return;
	}
	DWORD available = 0;
	while (PeekNamedPipe(
			static_cast<HANDLE>(_pipe),
			nullptr,
			0,
			nullptr,
			&available,
			nullptr) && available > 0) {
		char buf[1024];
		DWORD toRead = (available < sizeof(buf)) ? available : sizeof(buf);
		DWORD bytesRead = 0;
		if (!ReadFile(static_cast<HANDLE>(_pipe), buf, toRead, &bytesRead, nullptr)
			|| bytesRead == 0) {
			break;
		}
	}
#endif // Q_OS_WIN
}

void DiscordRpc::syncPresence(bool force) {
	const auto &settings = Settings::instance();
	if (!settings.discordRpcEnabled() || settings.presenceHidden()) {
		disconnectPipe();
		_lastSentSignature.clear();
		return;
	}

	QString signature;
	QJsonObject activity;
	bool hasActivity = false;

	if (_isPlaying && settings.discordRpcShowMusic() && !_trackTitle.isEmpty()) {
		hasActivity = true;
		// Activity type 2 = Listening
		activity.insert(QStringLiteral("type"), 2);
		activity.insert(QStringLiteral("details"), _trackTitle);
		activity.insert(
			QStringLiteral("state"),
			_trackPerformer.isEmpty()
				? QStringLiteral("LotusGram Desktop")
				: _trackPerformer);
		if (_trackStartTs > 0 && _trackEndTs > _trackStartTs) {
			QJsonObject timestamps;
			timestamps.insert(QStringLiteral("start"), static_cast<qint64>(_trackStartTs));
			timestamps.insert(QStringLiteral("end"), static_cast<qint64>(_trackEndTs));
			activity.insert(QStringLiteral("timestamps"), timestamps);
		}
		QJsonObject assets;
		assets.insert(QStringLiteral("large_image"), QStringLiteral("lotusgram"));
		assets.insert(QStringLiteral("large_text"), QStringLiteral("LotusGram Desktop"));
		activity.insert(QStringLiteral("assets"), assets);

		signature = QStringLiteral("music:%1|%2|%3|%4")
			.arg(_trackTitle, _trackPerformer)
			.arg(_trackStartTs)
			.arg(_trackEndTs);
	} else if (settings.discordRpcShowIdle()) {
		hasActivity = true;
		activity.insert(QStringLiteral("type"), 0);
		activity.insert(QStringLiteral("details"), QStringLiteral("LotusGram Desktop"));
		activity.insert(QStringLiteral("state"), QStringLiteral("В сети"));
		QJsonObject timestamps;
		timestamps.insert(QStringLiteral("start"), static_cast<qint64>(_appStartTimestamp));
		activity.insert(QStringLiteral("timestamps"), timestamps);
		QJsonObject assets;
		assets.insert(QStringLiteral("large_image"), QStringLiteral("lotusgram"));
		assets.insert(QStringLiteral("large_text"), QStringLiteral("LotusGram Desktop"));
		activity.insert(QStringLiteral("assets"), assets);

		signature = QStringLiteral("idle");
	} else {
		hasActivity = false;
		signature = QStringLiteral("clear");
	}

	if (!force && signature == _lastSentSignature && _pipe) {
		drainIncoming();
		return;
	}

	if (!ensureConnected()) {
		return;
	}

	QJsonObject args;
	args.insert(
		QStringLiteral("pid"),
		static_cast<qint64>(QCoreApplication::applicationPid()));
	if (hasActivity) {
		args.insert(QStringLiteral("activity"), activity);
	} else {
		args.insert(QStringLiteral("activity"), QJsonValue::Null);
	}

	QJsonObject frame;
	frame.insert(QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY"));
	frame.insert(QStringLiteral("args"), args);
	frame.insert(
		QStringLiteral("nonce"),
		QUuid::createUuid().toString(QUuid::WithoutBraces));

	const auto payload = QJsonDocument(frame).toJson(QJsonDocument::Compact);
	if (writeFrame(kOpcodeFrame, payload)) {
		_lastSentSignature = signature;
		drainIncoming();
	} else {
		disconnectPipe();
		_lastSentSignature.clear();
	}
}

} // namespace LotusGram
