/*
This file is part of LotusGram Desktop.
*/
#include "settings/sections/settings_lotusgram.h"

#include "lotusgram/lotusgram_music_player_box.h"
#include "lotusgram/lotusgram_player_window.h"
#include "lotusgram/lotusgram_server.h"
#include "lotusgram/lotusgram_settings.h"
#include "settings/settings_common.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

namespace Settings {
namespace {

void ShowDiscordClientIdBox(not_null<Ui::GenericBox*> box) {
	box->setTitle(rpl::single(u"Discord Application ID"_q));

	const auto field = box->addRow(
		object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"Client ID"_q),
			LotusGram::Settings::instance().discordRpcClientId()));

	box->setFocusCallback([=] {
		field->setFocusFast();
	});

	const auto save = [=] {
		const auto value = field->getLastText().trimmed();
		if (!value.isEmpty()) {
			LotusGram::Settings::instance().setDiscordRpcClientId(value);
		}
		box->closeBox();
	};

	field->submits() | rpl::on_next(save, field->lifetime());

	box->addButton(rpl::single(u"Сохранить"_q), save);
	box->addButton(rpl::single(u"Отмена"_q), [=] { box->closeBox(); });
}

} // namespace

LotusGramSection::LotusGramSection(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

rpl::producer<QString> LotusGramSection::title() {
	return rpl::single(u"LotusGram"_q);
}

void LotusGramSection::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	auto &settings = LotusGram::Settings::instance();

	Ui::AddSkip(content);
	Ui::AddSubsectionTitle(content, rpl::single(u"Режим призрака (Ghost Mode)"_q));

	const auto ghostMaster = content->add(
		object_ptr<Ui::SettingsButton>(
			content,
			rpl::single(u"Режим призрака"_q),
			st::settingsButtonNoIcon));
	ghostMaster->toggleOn(settings.ghostModeActiveValue());
	ghostMaster->toggledChanges(
	) | rpl::filter([](bool toggled) {
		return toggled != LotusGram::Settings::instance().isGhostModeActive();
	}) | rpl::on_next([](bool toggled) {
		LotusGram::Settings::instance().setGhostModeEnabled(toggled);
	}, ghostMaster->lifetime());

	const auto addToggle = [&](
			const QString &label,
			Fn<bool()> getter,
			Fn<void(bool)> setter) {
		const auto btn = content->add(
			object_ptr<Ui::SettingsButton>(
				content,
				rpl::single(label),
				st::settingsButtonNoIcon));
		btn->toggleOn(
			rpl::single(rpl::empty)
				| rpl::then(LotusGram::Settings::instance().changes())
				| rpl::map([=] { return getter(); })
				| rpl::distinct_until_changed());
		btn->toggledChanges(
		) | rpl::filter([=](bool toggled) {
			return toggled != getter();
		}) | rpl::on_next([=](bool toggled) {
			setter(toggled);
		}, btn->lifetime());
	};

	addToggle(
		u"Не читать сообщения"_q,
		[] { return !LotusGram::Settings::instance().sendReadMessagesRaw(); },
		[](bool v) { LotusGram::Settings::instance().setSendReadMessages(!v); });

	addToggle(
		u"Не читать истории"_q,
		[] { return !LotusGram::Settings::instance().sendReadStories(); },
		[](bool v) { LotusGram::Settings::instance().setSendReadStories(!v); });

	addToggle(
		u"Не отправлять статус «В сети»"_q,
		[] { return !LotusGram::Settings::instance().sendOnlinePackets(); },
		[](bool v) { LotusGram::Settings::instance().setSendOnlinePackets(!v); });

	addToggle(
		u"Не отправлять статус «Печатает...»"_q,
		[] { return !LotusGram::Settings::instance().sendUploadProgress(); },
		[](bool v) { LotusGram::Settings::instance().setSendUploadProgress(!v); });

	addToggle(
		u"Отправлять «Не в сети» после сообщения"_q,
		[] { return LotusGram::Settings::instance().sendOfflinePacketAfterOnline(); },
		[](bool v) { LotusGram::Settings::instance().setSendOfflinePacketAfterOnline(v); });

	addToggle(
		u"Читать чат после отправки сообщения"_q,
		[] { return LotusGram::Settings::instance().markReadAfterSend(); },
		[](bool v) { LotusGram::Settings::instance().setMarkReadAfterSend(v); });

	addToggle(
		u"Режим отложки (отправка без входа в сеть)"_q,
		[] { return LotusGram::Settings::instance().useScheduledMessages(); },
		[](bool v) { LotusGram::Settings::instance().setUseScheduledMessages(v); });

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);

	Ui::AddSubsectionTitle(content, rpl::single(u"Внешний вид и интерфейс"_q));

	addToggle(
		u"Дизайн Liquid Glass"_q,
		[] { return LotusGram::Settings::instance().liquidGlassEnabled(); },
		[](bool v) { LotusGram::Settings::instance().setLiquidGlassEnabled(v); });

	addToggle(
		u"Точные (неокруглённые) числа"_q,
		[] { return LotusGram::Settings::instance().showExactNumbers(); },
		[](bool v) { LotusGram::Settings::instance().setShowExactNumbers(v); });

	addToggle(
		u"Показывать секунды во времени"_q,
		[] { return LotusGram::Settings::instance().showSecondsInTime(); },
		[](bool v) { LotusGram::Settings::instance().setShowSecondsInTime(v); });

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);

	Ui::AddSubsectionTitle(content, rpl::single(u"Discord RPC и музыка"_q));

	addToggle(
		u"Включить Discord RPC"_q,
		[] { return LotusGram::Settings::instance().discordRpcEnabled(); },
		[](bool v) { LotusGram::Settings::instance().setDiscordRpcEnabled(v); });

	addToggle(
		u"Показывать играющую музыку в Discord"_q,
		[] { return LotusGram::Settings::instance().discordRpcShowMusic(); },
		[](bool v) { LotusGram::Settings::instance().setDiscordRpcShowMusic(v); });

	addToggle(
		u"Показывать статус LotusGram без музыки"_q,
		[] { return LotusGram::Settings::instance().discordRpcShowIdle(); },
		[](bool v) { LotusGram::Settings::instance().setDiscordRpcShowIdle(v); });

	addToggle(
		u"Показывать «Слушает ·» с обложкой в профиле"_q,
		[] { return LotusGram::Settings::instance().showListeningInProfile(); },
		[](bool v) { LotusGram::Settings::instance().setShowListeningInProfile(v); });

	addToggle(
		u"Передавать текущий трек на сервер (Now Playing)"_q,
		[] { return LotusGram::Settings::instance().shareListeningStatus(); },
		[](bool v) { LotusGram::Settings::instance().setShareListeningStatus(v); });

	addToggle(
		u"Скрывать играющий трек в режиме призрака"_q,
		[] { return LotusGram::Settings::instance().hideListeningInGhost(); },
		[](bool v) { LotusGram::Settings::instance().setHideListeningInGhost(v); });

	AddButtonWithLabel(
		content,
		rpl::single(u"Открыть плеер LotusGram (MD3)"_q),
		rpl::single(u"Окно"_q),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		LotusGram::ModernPlayerWindow::Show(controller());
	});

	AddButtonWithLabel(
		content,
		rpl::single(u"Discord Application ID"_q),
		rpl::single(rpl::empty)
			| rpl::then(LotusGram::Settings::instance().changes())
			| rpl::map([] {
				return LotusGram::Settings::instance().discordRpcClientId();
			}),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		controller()->show(Box(ShowDiscordClientIdBox));
	});

	AddButtonWithLabel(
		content,
		rpl::single(u"Компактный плеер (окно чата)"_q),
		rpl::single(u"Открыть"_q),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		LotusGram::ShowMusicPlayerBox(controller());
	});

	Ui::AddSkip(content);
	Ui::AddDivider(content);
	Ui::AddSkip(content);

	Ui::AddSubsectionTitle(content, rpl::single(u"Серверные метки LotusGram"_q));

	addToggle(
		u"Показывать серверные метки профилей"_q,
		[] { return LotusGram::Settings::instance().showServerBadges(); },
		[](bool v) { LotusGram::Settings::instance().setShowServerBadges(v); });

	AddButtonWithLabel(
		content,
		rpl::single(u"Синхронизировать метки сейчас"_q),
		rpl::single(u"Обновить"_q),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		LotusGram::ServerClient::instance().syncBadges(true);
	});

	Ui::AddSkip(content);

	Ui::ResizeFitChild(this, content);
}

Type LotusGramId() {
	return LotusGramSection::Id();
}

} // namespace Settings
