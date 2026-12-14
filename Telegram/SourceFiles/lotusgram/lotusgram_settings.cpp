/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_settings.h"

#include "core/application.h"
#include "main/main_account.h"
#include "main/main_session.h"
#include <QtCore/QSaveFile>
#include <algorithm>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>

namespace LotusGram {

Settings &Settings::instance() {
	static Settings inst;
	if (!inst._loaded) {
		inst.load();
	}
	return inst;
}

Settings::Settings() = default;

QString Settings::settingsFilePath() const {
	const auto dir = cWorkingDir() + QStringLiteral("tdata");
	QDir().mkpath(dir);
	return dir + QStringLiteral("/lotusgram_settings.json");
}

void Settings::load() {
	if (_loaded) {
		return;
	}
	_loaded = true;

	QFile file(settingsFilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		_rpcClientToken = QUuid::createUuid().toString(QUuid::Id128);

		save();
		return;
	}
	const auto doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject()) {
		_rpcClientToken = QUuid::createUuid().toString(QUuid::Id128);

		save();
		return;
	}
	const auto obj = doc.object();
	const auto read = [](Settings &g, const QJsonObject &obj) {
		g._sendReadMessages = obj.value(QStringLiteral("sendReadMessages")).toBool(true);
		g._sendReadStories = obj.value(QStringLiteral("sendReadStories")).toBool(true);
		g._sendOnlinePackets = obj.value(QStringLiteral("sendOnlinePackets")).toBool(true);
		g._sendUploadProgress = obj.value(QStringLiteral("sendUploadProgress")).toBool(true);
		g._sendOfflinePacketAfterOnline = obj.value(
		QStringLiteral("sendOfflinePacketAfterOnline")).toBool(false);
		g._markReadAfterSend = obj.value(QStringLiteral("markReadAfterSend")).toBool(false);
		g._useScheduledMessages = obj.value(QStringLiteral("useScheduledMessages")).toBool(false);

		g._locks = obj.value("locks").toInt() & 31;
		g._silent = std::clamp(obj.value("silent").toInt(), 0, 2);
	};
	read(*this, obj);
	const auto accounts = obj.value("ghostAccounts").toObject();
	for (auto i = accounts.begin(); i != accounts.end(); ++i) {
		if (const auto id = i.key().toULongLong(); id && i.value().isObject()) {
			auto &g = _accounts[id];
			g.reset(new Settings);
			read(*g, i.value().toObject());
		}
	}
	_player = obj.value("player").toBool(true);
	_material = obj.value("material").toBool(true);
	const auto optedIn = obj.value("rpcOptInV2").toBool(false);
	_liquidGlassEnabled = obj.value(QStringLiteral("liquidGlassEnabled")).toBool(false);
	_showExactNumbers = obj.value(QStringLiteral("showExactNumbers")).toBool(false);
	_showSecondsInTime = obj.value(QStringLiteral("showSecondsInTime")).toBool(false);

	_discordRpcEnabled = optedIn && obj.value(QStringLiteral("discordRpcEnabled")).toBool(false);
	_discordRpcShowMusic = obj.value(QStringLiteral("discordRpcShowMusic")).toBool(true);
	_discordRpcShowIdle = obj.value(QStringLiteral("discordRpcShowIdle")).toBool(true);
	const auto clientId = obj.value(QStringLiteral("discordRpcClientId")).toString();
	if (!clientId.trimmed().isEmpty()) {
		_discordRpcClientId = clientId.trimmed();
	}
	_showListeningInProfile = optedIn && obj.value(
		QStringLiteral("showListeningInProfile")).toBool(false);

	_showServerBadges = obj.value(
		QStringLiteral("showServerBadges")).toBool(true);
	_shareListeningStatus = optedIn && obj.value(
		QStringLiteral("shareListeningStatus")).toBool(false);
	_hideListeningInGhost = obj.value(
		QStringLiteral("hideListeningInGhost")).toBool(true);
	_rpcClientToken = obj.value(
		QStringLiteral("rpcClientToken")).toString().trimmed();
	auto needSaveToken = false;
	if (_rpcClientToken.isEmpty()) {
		_rpcClientToken = QUuid::createUuid().toString(QUuid::Id128);
		needSaveToken = true;
	}

	_liquidGlassVar = _liquidGlassEnabled;
	if (needSaveToken) {
		save();
	}
}

void Settings::save() const {
	QJsonObject obj;
	const auto write = [](const Settings &g, QJsonObject &obj) {
		obj.insert(QStringLiteral("sendReadMessages"), g._sendReadMessages);
		obj.insert(QStringLiteral("sendReadStories"), g._sendReadStories);
		obj.insert(QStringLiteral("sendOnlinePackets"), g._sendOnlinePackets);
		obj.insert(QStringLiteral("sendUploadProgress"), g._sendUploadProgress);
		obj.insert(
			QStringLiteral("sendOfflinePacketAfterOnline"),
			g._sendOfflinePacketAfterOnline);
		obj.insert(QStringLiteral("markReadAfterSend"), g._markReadAfterSend);
		obj.insert(QStringLiteral("useScheduledMessages"), g._useScheduledMessages);

		obj.insert("locks", g._locks);
		obj.insert("silent", g._silent);
	};
	write(*this, obj);
	QJsonObject accounts;
	for (const auto &[id, g] : _accounts) {
		QJsonObject entry;
		write(*g, entry);
		accounts.insert(QString::number(id), entry);
	}
	obj.insert("ghostAccounts", accounts);
	obj.insert("player", _player);
	obj.insert("material", _material);
	obj.insert("rpcOptInV2", true);
	obj.insert(QStringLiteral("liquidGlassEnabled"), _liquidGlassEnabled);
	obj.insert(QStringLiteral("showExactNumbers"), _showExactNumbers);
	obj.insert(QStringLiteral("showSecondsInTime"), _showSecondsInTime);

	obj.insert(QStringLiteral("discordRpcEnabled"), _discordRpcEnabled);
	obj.insert(QStringLiteral("discordRpcShowMusic"), _discordRpcShowMusic);
	obj.insert(QStringLiteral("discordRpcShowIdle"), _discordRpcShowIdle);
	obj.insert(QStringLiteral("discordRpcClientId"), _discordRpcClientId);
	obj.insert(QStringLiteral("showListeningInProfile"), _showListeningInProfile);
	obj.insert(QStringLiteral("showServerBadges"), _showServerBadges);
	obj.insert(QStringLiteral("shareListeningStatus"), _shareListeningStatus);
	obj.insert(QStringLiteral("hideListeningInGhost"), _hideListeningInGhost);
	obj.insert(QStringLiteral("rpcClientToken"), _rpcClientToken);

	QSaveFile file(settingsFilePath());
	const auto data = QJsonDocument(obj).toJson(QJsonDocument::Indented);
	if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size()) {
		file.commit();
	}
}

Settings &Settings::ghost(uint64 id) {
	const auto i = _accounts.find(id);
	return i == _accounts.end() ? *this : *i->second;
}

void Settings::setCustomGhost(uint64 id, bool custom) {
	if (!id || custom == customGhost(id)) return;
	if (custom) {
		auto &g = _accounts[id];
		g.reset(new Settings);
		g->_sendReadMessages = _sendReadMessages;
		g->_sendReadStories = _sendReadStories;
		g->_sendOnlinePackets = _sendOnlinePackets;
		g->_sendUploadProgress = _sendUploadProgress;
		g->_sendOfflinePacketAfterOnline = _sendOfflinePacketAfterOnline;
		g->_markReadAfterSend = _markReadAfterSend;
		g->_useScheduledMessages = _useScheduledMessages;
		g->_silent = _silent;
		g->_locks = _locks;
	} else {
		_accounts.erase(id);
	}
	notifyChanged();
}

bool Settings::presenceHidden() const {
	if (!_hideListeningInGhost || !Core::IsAppLaunched()) return false;
	const auto &a = Core::App().activeAccount();
	return a.sessionExists() && instance().ghost(a.session().userId().bare).isGhostModeActive();
}

void Settings::notifyChanged() {
	if (this != &instance()) {
		instance().notifyChanged();
		return;
	}

	_liquidGlassVar = _liquidGlassEnabled;
	save();
	_changes.fire({});
}

bool Settings::isGhostModeActive() const {
	return !_sendReadMessages
		|| !_sendReadStories
		|| !_sendOnlinePackets
		|| !_sendUploadProgress || _sendOfflinePacketAfterOnline;
}

void Settings::setGhostModeEnabled(bool enabled) {
	const auto send = !enabled;
	if (!(_locks & 1)) _sendReadMessages = send;
	if (!(_locks & 2)) _sendReadStories = send;
	if (!(_locks & 4)) _sendOnlinePackets = send;
	if (!(_locks & 8)) _sendUploadProgress = send;
	if (!(_locks & 16)) _sendOfflinePacketAfterOnline = enabled;
	notifyChanged();
}


void Settings::setSendReadMessages(bool value) {
	if (_sendReadMessages != value) {
		_sendReadMessages = value;
		notifyChanged();
	}
}

void Settings::setSendReadStories(bool value) {
	if (_sendReadStories != value) {
		_sendReadStories = value;
		notifyChanged();
	}
}

void Settings::setSendOnlinePackets(bool value) {
	if (_sendOnlinePackets != value) {
		_sendOnlinePackets = value;
		notifyChanged();
	}
}

void Settings::setSendUploadProgress(bool value) {
	if (_sendUploadProgress != value) {
		_sendUploadProgress = value;
		notifyChanged();
	}
}

void Settings::setSendOfflinePacketAfterOnline(bool value) {
	if (_sendOfflinePacketAfterOnline != value) {
		_sendOfflinePacketAfterOnline = value;
		notifyChanged();
	}
}

void Settings::setMarkReadAfterSend(bool value) {
	if (_markReadAfterSend != value) {
		_markReadAfterSend = value;
		notifyChanged();
	}
}

void Settings::setUseScheduledMessages(bool value) {
	if (_useScheduledMessages != value) {
		_useScheduledMessages = value;
		notifyChanged();
	}
}

void Settings::setLiquidGlassEnabled(bool value) {
	if (_liquidGlassEnabled != value) {
		_liquidGlassEnabled = value;
		notifyChanged();
	}
}

rpl::producer<bool> Settings::liquidGlassEnabledValue() const {
	return _liquidGlassVar.value();
}

void Settings::setShowExactNumbers(bool value) {
	if (_showExactNumbers != value) {
		_showExactNumbers = value;
		notifyChanged();
	}
}

void Settings::setShowSecondsInTime(bool value) {
	if (_showSecondsInTime != value) {
		_showSecondsInTime = value;
		notifyChanged();
	}
}

void Settings::setDiscordRpcEnabled(bool value) {
	if (_discordRpcEnabled != value) {
		_discordRpcEnabled = value;
		notifyChanged();
	}
}

void Settings::setDiscordRpcShowMusic(bool value) {
	if (_discordRpcShowMusic != value) {
		_discordRpcShowMusic = value;
		notifyChanged();
	}
}

void Settings::setDiscordRpcShowIdle(bool value) {
	if (_discordRpcShowIdle != value) {
		_discordRpcShowIdle = value;
		notifyChanged();
	}
}

void Settings::setDiscordRpcClientId(const QString &value) {
	const auto trimmed = value.trimmed();
	if (!trimmed.isEmpty() && _discordRpcClientId != trimmed) {
		_discordRpcClientId = trimmed;
		notifyChanged();
	}
}

void Settings::setShowListeningInProfile(bool value) {
	if (_showListeningInProfile != value) {
		_showListeningInProfile = value;
		notifyChanged();
	}
}

void Settings::setShowServerBadges(bool value) {
	if (_showServerBadges != value) {
		_showServerBadges = value;
		notifyChanged();
	}
}

void Settings::setShareListeningStatus(bool value) {
	if (_shareListeningStatus != value) {
		_shareListeningStatus = value;
		notifyChanged();
	}
}

void Settings::setHideListeningInGhost(bool value) {
	if (_hideListeningInGhost != value) {
		_hideListeningInGhost = value;
		notifyChanged();
	}
}

} // namespace LotusGram
