/*
This file is part of LotusGram Desktop.
*/
#include "settings/sections/settings_lotusgram.h"

#include "lotusgram/lotusgram_music_player_box.h"
#include "lotusgram/lotusgram_player_window.h"
#include "lotusgram/lotusgram_server.h"
#include "lotusgram/lotusgram_settings.h"
#include "settings/settings_common.h"
#include "main/main_session.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "window/themes/window_theme_preview.h"
#include "window/themes/window_theme_editor_box.h"
#include "window/window_controller.h"
#include "window/main_window.h"
#include "lotusgram/lotusgram_surface.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/painter.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

namespace Settings {
namespace {

void PreviewLotusTheme(const QString &name) {
	const auto path = u":/gui/lotus/"_q + name + u".tdesktop-theme"_q;
	if (auto preview = Window::Theme::PreviewFromFile(QByteArray(), path, {})) {
		Window::Theme::Apply(std::move(preview));
	}
}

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
	const auto root = Ui::CreateChild<Ui::VerticalLayout>(this);
	auto content = root;
	auto rows = root;
	const auto header = root->add(object_ptr<Ui::FixedHeightWidget>(
		root, style::ConvertScale(144)));
	header->paintRequest() | rpl::on_next([=] {
		QPainter p(header);
		PainterHighQualityEnabler hq(p);
		const auto w = header->width();
		const auto unit = header->height() / 144.;
		const auto surface = header->rect().adjusted(10, 6, -10, -6);
		LotusGram::PaintSurface(p, surface, st::windowBg->c, st::windowBgActive->c);
		const auto side = 60. * unit;
		p.drawImage(QRectF((w-side)/2., 17.*unit, side, side), Window::LogoNoMargin());
		auto font = header->font();
		font.setPixelSize(int(18*unit));
		font.setBold(true);
		p.setFont(font);
		p.setPen(st::windowBoldFg);
		p.drawText(QRectF(0, 78*unit, w, 26*unit), Qt::AlignCenter, u"LotusGram Desktop"_q);
		font.setBold(false);
		font.setPixelSize(int(12*unit));
		p.setFont(font);
		p.setPen(st::windowSubTextFg);
		p.drawText(QRectF(0, 104*unit, w, 22*unit), Qt::AlignCenter, u"Оформление, музыка и приватность"_q);
	}, header->lifetime());
	Ui::AddSkip(root);
	Ui::AddSubsectionTitle(root, rpl::single(u"Категории"_q));
	using Config = LotusGram::Settings;
	const auto id = controller()->session().userId().bare;
	const auto ghost = [=]() -> Config & { return Config::instance().ghost(id); };
	const auto section = [&](QString title, const style::icon &icon) {
		auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			root, object_ptr<Ui::VerticalLayout>(root));
		const auto panel = wrap.data();
		panel->hide(anim::type::instant);
		const auto button = AddButtonWithLabel(root, rpl::single(std::move(title)),
			panel->toggledValue() | rpl::map([](bool open) {
				return open ? u"Свернуть"_q : u"›"_q;
			}), st::settingsButton, { &icon });
		button->addClickHandler([=] { panel->toggle(!panel->toggled(), anim::type::normal); });
		root->add(std::move(wrap));
		rows = content = panel->entity();
		Ui::AddSkip(content);
	};
	const auto value = [](auto getter) {
		return rpl::single(rpl::empty) | rpl::then(Config::instance().changes())
			| rpl::map(getter);
	};
	const auto toggle = [&](QString label, auto get, auto set) {
		const auto button = rows->add(object_ptr<Ui::SettingsButton>(
			rows, rpl::single(std::move(label)), st::settingsButtonNoIcon));
		button->toggleOn(value(get));
		button->toggledChanges() | rpl::on_next([=](bool on) {
			if (on != get()) set(on);
		}, button->lifetime());
	};
	const auto group = [&](auto get) {
		const auto wrap = content->add(object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			content, object_ptr<Ui::VerticalLayout>(content)));
		wrap->toggleOn(value(get));
		return wrap->entity();
	};
	const auto option = [&](QString title, auto get, auto set) {
		toggle(title, [=] { return (Config::instance().*get)(); },
			[=](bool on) { (Config::instance().*set)(on); });
	};

	section(u"Оформление"_q, st::menuIconChangeColors);
	option(u"Liquid Glass"_q, &Config::liquidGlassEnabled, &Config::setLiquidGlassEnabled);
	option(u"Material 3"_q, &Config::materialEnabled, &Config::setMaterialEnabled);
	Ui::AddDividerText(content, rpl::single(
		u"Сочетайте стекло и скругления или отключите оба эффекта для классического вида."_q));
	Ui::AddSubsectionTitle(content, rpl::single(u"Темы и обои"_q));
	const auto palette = [&](QString title, QString name, int accent, int saturation) {
		AddButtonWithLabel(content, rpl::single(std::move(title)),
			rpl::single(u"Примерить"_q), st::settingsButton,
			{ .icon = &st::menuIconPalette,
				.backgroundBrush = QBrush(QColor::fromHsl(accent, saturation, 119)) }
		)->addClickHandler([=] { PreviewLotusTheme(name); });
	};
	palette(u"Стекло · Мята"_q, u"Mint"_q, 176, 126);
	palette(u"Material 3 · Лотос"_q, u"Lotus"_q, 322, 138);
	palette(u"Дождь · Индиго"_q, u"Indigo"_q, 245, 152);
	palette(u"Закат · Персик"_q, u"Peach"_q, 24, 152);
	palette(u"Графит · Лёд"_q, u"Graphite"_q, 202, 44);
	AddButtonWithIcon(content, rpl::single(u"Создать свою тему"_q),
		st::settingsButton, { &st::menuIconDraw }
	)->addClickHandler([=] {
		const auto window = &controller()->window();
		window->show(Box(Window::Theme::CreateBox, window));
	});
	Ui::AddSkip(content);
	option(u"Числа без округления"_q, &Config::showExactNumbers, &Config::setShowExactNumbers);
	option(u"Секунды в сообщениях"_q, &Config::showSecondsInTime, &Config::setShowSecondsInTime);

	section(u"Музыка"_q, st::menuIconSoundOn);
	toggle(u"Плеер LotusGram"_q, [] { return Config::instance().playerEnabled(); },
		[](bool on) {
			Config::instance().setPlayerEnabled(on);
			if (!on) LotusGram::ModernPlayerWindow::CloseIfOpen();
		});
	rows = group([] { return Config::instance().playerEnabled(); });
	AddButtonWithLabel(rows, rpl::single(u"Полный плеер"_q),
		rpl::single(u"Открыть"_q), st::settingsButtonNoIcon
	)->addClickHandler([=] { LotusGram::ModernPlayerWindow::Show(controller()); });
	AddButtonWithLabel(rows, rpl::single(u"Компактный плеер"_q),
		rpl::single(u"Открыть"_q), st::settingsButtonNoIcon
	)->addClickHandler([=] { LotusGram::ShowMusicPlayerBox(controller()); });
	rows = content;

	section(u"Профиль"_q, st::menuIconProfile);
	option(u"Значки команды"_q, &Config::showServerBadges, &Config::setShowServerBadges);
	option(u"Видеть треки в профилях"_q, &Config::showListeningInProfile, &Config::setShowListeningInProfile);
	option(u"Делиться своим треком"_q, &Config::shareListeningStatus, &Config::setShareListeningStatus);
	Ui::AddDividerText(content, rpl::single(u"Если делиться треком, сервер LotusGram получит ваш ID, исполнителя, название и позицию воспроизведения."_q));

	section(u"Discord"_q, st::menuIconChatBubble);
	option(u"Discord Rich Presence"_q, &Config::discordRpcEnabled, &Config::setDiscordRpcEnabled);
	rows = group([] { return Config::instance().discordRpcEnabled(); });
	option(u"Показывать музыку"_q, &Config::discordRpcShowMusic, &Config::setDiscordRpcShowMusic);
	option(u"Статус без музыки"_q, &Config::discordRpcShowIdle, &Config::setDiscordRpcShowIdle);
	AddButtonWithLabel(rows, rpl::single(u"ID приложения"_q),
		rpl::single(u"Изменить"_q), st::settingsButtonNoIcon
	)->addClickHandler([=] { controller()->show(Box(ShowDiscordClientIdBox)); });
	rows = content;

	section(u"Режим призрака"_q, st::menuIconStealth);
	toggle(u"Отдельно для этого аккаунта"_q, [=] { return Config::instance().customGhost(id); },
		[=](bool on) { Config::instance().setCustomGhost(id, on); });
	toggle(u"Режим призрака"_q, [=] { return ghost().isGhostModeActive(); },
		[=](bool on) { ghost().setGhostModeEnabled(on); });
	toggle(u"Скрыть чтение сообщений"_q, [=] { return !ghost().sendReadMessagesRaw(); },
		[=](bool on) { ghost().setSendReadMessages(!on); });
	toggle(u"Скрыть просмотр историй"_q, [=] { return !ghost().sendReadStories(); },
		[=](bool on) { ghost().setSendReadStories(!on); });
	toggle(u"Скрыть статус «В сети»"_q, [=] { return !ghost().sendOnlinePackets(); },
		[=](bool on) { ghost().setSendOnlinePackets(!on); });
	toggle(u"Скрыть набор текста"_q, [=] { return !ghost().sendUploadProgress(); },
		[=](bool on) { ghost().setSendUploadProgress(!on); });
	toggle(u"Автоофлайн"_q, [=] { return ghost().sendOfflinePacketAfterOnline(); },
		[=](bool on) { ghost().setSendOfflinePacketAfterOnline(on); });
	AddButtonWithLabel(content, rpl::single(u"Исключения"_q),
		rpl::single(u"Настроить"_q), st::settingsButtonNoIcon
	)->addClickHandler([=] {
		controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(rpl::single(u"Исключения режима"_q));
			Ui::AddDividerText(box->verticalLayout(), rpl::single(u"Общий переключатель не изменит отмеченные параметры."_q));
			auto bit = 1;
			for (const auto label : { u"Сообщения"_q, u"Истории"_q, u"Онлайн"_q, u"Набор текста"_q, u"Автоофлайн"_q }) {
				const auto button = box->addRow(object_ptr<Ui::SettingsButton>(
					box, rpl::single(QString(label)), st::settingsButtonNoIcon));
				button->toggleOn(value([=] { return bool(ghost().locks() & bit); }));
				button->toggledChanges() | rpl::on_next([=](bool on) {
					const auto mask = ghost().locks();
					if (on != bool(mask & bit)) ghost().setLocks(on ? mask | bit : mask & ~bit);
				}, button->lifetime());
				bit <<= 1;
			}
			box->addButton(rpl::single(u"Готово"_q), [=] { box->closeBox(); });
		}));
	});

	section(u"При отправке"_q, st::menuIconSend);
	toggle(u"Читать после действия"_q, [=] { return ghost().markReadAfterSend(); },
		[=](bool on) { ghost().setMarkReadAfterSend(on); });
	toggle(u"Отправлять с задержкой"_q, [=] { return ghost().useScheduledMessages(); },
		[=](bool on) { ghost().setUseScheduledMessages(on); });
	Ui::AddDividerText(content, rpl::single(u"Чтение после действия разрешает отметки в этом чате на 10 секунд после ответа, реакции или правки. В режиме призрака задержка для текста — 13 секунд, для файлов — до 10 минут в зависимости от размера."_q));
	AddButtonWithLabel(content, rpl::single(u"Без звука"_q),
		value([=] {
			return ghost().silentMode() == 1 ? u"Всегда"_q
				: ghost().silentMode() == 2 ? u"В группах и каналах"_q : u"Выкл."_q;
		}), st::settingsButtonNoIcon
	)->addClickHandler([=] { ghost().setSilentMode((ghost().silentMode() + 1) % 3); });
	option(u"Скрывать RPC в режиме призрака"_q, &Config::hideListeningInGhost, &Config::setHideListeningInGhost);
	Ui::AddSkip(content);
	Ui::AddSkip(root);
	Ui::ResizeFitChild(this, root);
}

Type LotusGramId() {
	return LotusGramSection::Id();
}

} // namespace Settings
