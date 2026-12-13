/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_settings.h"

#include "core/application.h"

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
		_ghostModeActive = isGhostModeActive();
		save();
		return;
	}
	const auto doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject()) {
		_rpcClientToken = QUuid::createUuid().toString(QUuid::Id128);
		_ghostModeActive = isGhostModeActive();
		save();
		return;
	}
	const auto obj = doc.object();
	_sendReadMessages = obj.value(QStringLiteral("sendReadMessages")).toBool(true);
	_sendReadStories = obj.value(QStringLiteral("sendReadStories")).toBool(true);
	_sendOnlinePackets = obj.value(QStringLiteral("sendOnlinePackets")).toBool(true);
	_sendUploadProgress = obj.value(QStringLiteral("sendUploadProgress")).toBool(true);
	_sendOfflinePacketAfterOnline = obj.value(
		QStringLiteral("sendOfflinePacketAfterOnline")).toBool(false);
	_markReadAfterSend = obj.value(QStringLiteral("markReadAfterSend")).toBool(true);
	_useScheduledMessages = obj.value(QStringLiteral("useScheduledMessages")).toBool(false);

	_liquidGlassEnabled = obj.value(QStringLiteral("liquidGlassEnabled")).toBool(false);
	_showExactNumbers = obj.value(QStringLiteral("showExactNumbers")).toBool(false);
	_showSecondsInTime = obj.value(QStringLiteral("showSecondsInTime")).toBool(false);

	_discordRpcEnabled = obj.value(QStringLiteral("discordRpcEnabled")).toBool(true);
	_discordRpcShowMusic = obj.value(QStringLiteral("discordRpcShowMusic")).toBool(true);
	_discordRpcShowIdle = obj.value(QStringLiteral("discordRpcShowIdle")).toBool(true);
	const auto clientId = obj.value(QStringLiteral("discordRpcClientId")).toString();
	if (!clientId.trimmed().isEmpty()) {
		_discordRpcClientId = clientId.trimmed();
	}
	_showListeningInProfile = obj.value(
		QStringLiteral("showListeningInProfile")).toBool(true);

	_showServerBadges = obj.value(
		QStringLiteral("showServerBadges")).toBool(true);
	_shareListeningStatus = obj.value(
		QStringLiteral("shareListeningStatus")).toBool(true);
	_hideListeningInGhost = obj.value(
		QStringLiteral("hideListeningInGhost")).toBool(true);
	_rpcClientToken = obj.value(
		QStringLiteral("rpcClientToken")).toString().trimmed();
	auto needSaveToken = false;
	if (_rpcClientToken.isEmpty()) {
		_rpcClientToken = QUuid::createUuid().toString(QUuid::Id128);
		needSaveToken = true;
	}

	_ghostModeActive = isGhostModeActive();
	_liquidGlassVar = _liquidGlassEnabled;
	if (needSaveToken) {
		save();
	}
}

void Settings::save() const {
	QJsonObject obj;
	obj.insert(QStringLiteral("sendReadMessages"), _sendReadMessages);
	obj.insert(QStringLiteral("sendReadStories"), _sendReadStories);
	obj.insert(QStringLiteral("sendOnlinePackets"), _sendOnlinePackets);
	obj.insert(QStringLiteral("sendUploadProgress"), _sendUploadProgress);
	obj.insert(
		QStringLiteral("sendOfflinePacketAfterOnline"),
		_sendOfflinePacketAfterOnline);
	obj.insert(QStringLiteral("markReadAfterSend"), _markReadAfterSend);
	obj.insert(QStringLiteral("useScheduledMessages"), _useScheduledMessages);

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

	QFile file(settingsFilePath());
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
	}
}

void Settings::notifyChanged() {
	_ghostModeActive = isGhostModeActive();
	_liquidGlassVar = _liquidGlassEnabled;
	save();
	_changes.fire({});
}

bool Settings::isGhostModeActive() const {
	return !_sendReadMessages
		|| !_sendReadStories
		|| !_sendOnlinePackets
		|| !_sendUploadProgress;
}

void Settings::setGhostModeEnabled(bool enabled) {
	const auto send = !enabled;
	_sendReadMessages = send;
	_sendReadStories = send;
	_sendOnlinePackets = send;
	_sendUploadProgress = send;
	_sendOfflinePacketAfterOnline = enabled;
	notifyChanged();
}

rpl::producer<bool> Settings::ghostModeActiveValue() const {
	return _ghostModeActive.value();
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
