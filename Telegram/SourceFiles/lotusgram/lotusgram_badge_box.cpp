/*
This file is part of LotusGram Desktop.
*/
#include "lotusgram/lotusgram_badge_box.h"

#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "window/window_session_controller.h"

#include "styles/style_layers.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>

namespace LotusGram {
namespace {

struct RoleTheme {
	QColor accentStart;
	QColor accentEnd;
	QColor titleAccent;
	QString pillLabel;
	QString defaultSubtitle;
	QString roleDetails;
};

[[nodiscard]] RoleTheme ThemeForRole(const QString &iconName) {
	const auto key = iconName.trimmed().toLower();
	if (key == u"dev"_q) {
		return {
			.accentStart = QColor(0xF4, 0x72, 0xB6),
			.accentEnd = QColor(0x9C, 0x5B, 0xFF),
			.titleAccent = QColor(0xF4, 0x72, 0xB6),
			.pillLabel = QStringLiteral("✦  РАЗРАБОТЧИК"),
			.defaultSubtitle = QStringLiteral("Разработчик LotusGram"),
			.roleDetails = QStringLiteral(
				"Официальный участник команды разработки LotusGram. "
				"Эта серверная метка подтверждает подлинность профиля на всех клиентах LotusGram."),
		};
	}
	if (key == u"test"_q) {
		return {
			.accentStart = QColor(0x2D, 0xD4, 0xBF),
			.accentEnd = QColor(0x2F, 0xA8, 0xE0),
			.titleAccent = QColor(0x34, 0xD3, 0x99),
			.pillLabel = QStringLiteral("✦  БЕТА-ТЕСТЕР"),
			.defaultSubtitle = QStringLiteral("Участник тестирования LotusGram"),
			.roleDetails = QStringLiteral(
				"Участник закрытого бета-тестирования LotusGram. "
				"Помогает проверять новые функции, искать ошибки и улучшать стабильность сборок."),
		};
	}
	if (key == u"sup"_q) {
		return {
			.accentStart = QColor(0xF9, 0xA8, 0xD4),
			.accentEnd = QColor(0xEC, 0x48, 0x99),
			.titleAccent = QColor(0xF4, 0x72, 0xB6),
			.pillLabel = QStringLiteral("✦  САППОРТЕР"),
			.defaultSubtitle = QStringLiteral("Поддерживает развитие LotusGram"),
			.roleDetails = QStringLiteral(
				"Пользователь, поддержавший развитие и команду LotusGram. "
				"Спасибо за вклад в развитие проекта!"),
		};
	}
	return {
		.accentStart = QColor(0xE9, 0x74, 0xB4),
		.accentEnd = QColor(0x9C, 0x5B, 0xFF),
		.titleAccent = QColor(0xE9, 0x74, 0xB4),
		.pillLabel = QStringLiteral("✦  LOTUSGRAM"),
		.defaultSubtitle = QStringLiteral("Серверная метка LotusGram"),
		.roleDetails = QStringLiteral(
			"Специальная серверная метка сообщества LotusGram, синхронизированная между мобильной и десктопной версиями."),
	};
}

class BadgeCardWidget final : public Ui::RpWidget {
public:
	BadgeCardWidget(
		QWidget *parent,
		BadgeInfo badge,
		Fn<void()> onClose)
	: RpWidget(parent)
	, _badge(std::move(badge))
	, _theme(ThemeForRole(_badge.iconName))
	, _onClose(std::move(onClose)) {
		_icon = ServerClient::instance().badgeIcon(_badge.iconUrl);
		ServerClient::instance().badgesUpdated(
		) | rpl::on_next([=] {
			const auto img = ServerClient::instance().badgeIcon(_badge.iconUrl);
			if (!img.isNull()) {
				_icon = img;
				update();
			}
		}, lifetime());
		setMouseTracking(true);
		setFixedHeight(416);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		QPainter p(this);
		PainterHighQualityEnabler hq(p);

		const auto w = width();
		const auto h = height();
		const auto bg = st::boxBg->c;
		const auto isDark = (bg.lightnessF() < 0.45);
		const auto primaryFg = st::boxTitleFg->c;
		const auto secondaryFg = st::windowSubTextFg->c;
		const auto accentText = isDark
			? _theme.titleAccent
			: QColor::fromRgbF(
				_theme.accentEnd.redF() * 0.88,
				_theme.accentEnd.greenF() * 0.88,
				_theme.accentEnd.blueF() * 0.88);

		// 1. Squircle Hero Medallion (96x96, radius 24)
		const auto medSize = 96;
		const QRectF medRect((w - medSize) / 2.0, 22.0, medSize, medSize);
		{
			QLinearGradient grad(medRect.topLeft(), medRect.bottomRight());
			auto c1 = _theme.accentStart;
			auto c2 = _theme.accentEnd;
			c1.setAlpha(isDark ? 68 : 44);
			c2.setAlpha(isDark ? 48 : 28);
			grad.setColorAt(0.0, c1);
			grad.setColorAt(1.0, c2);
			p.setBrush(grad);
			auto border = _theme.accentStart;
			border.setAlpha(isDark ? 150 : 110);
			p.setPen(QPen(border, 1.3));
			p.drawRoundedRect(medRect, 24.0, 24.0);

			if (!_icon.isNull()) {
				const auto iconSz = 58.0;
				const QRectF iconRect(
					medRect.center().x() - iconSz / 2.0,
					medRect.center().y() - iconSz / 2.0,
					iconSz,
					iconSz);
				p.drawImage(iconRect, _icon);
			}
		}

		// 2. Role Pill Chip
		auto y = 134.0;
		{
			auto pillFont = font();
			pillFont.setPixelSize(11);
			pillFont.setBold(true);
			pillFont.setLetterSpacing(QFont::PercentageSpacing, 107.0);
			p.setFont(pillFont);
			const auto fm = QFontMetricsF(pillFont);
			const auto tw = fm.horizontalAdvance(_theme.pillLabel);
			const auto pw = tw + 28.0;
			const auto ph = 24.0;
			const QRectF pillRect((w - pw) / 2.0, y, pw, ph);
			auto fill = _theme.accentStart;
			fill.setAlpha(isDark ? 36 : 26);
			auto stroke = _theme.accentStart;
			stroke.setAlpha(isDark ? 120 : 85);
			p.setBrush(fill);
			p.setPen(QPen(stroke, 1.0));
			p.drawRoundedRect(pillRect, ph / 2.0, ph / 2.0);
			p.setPen(accentText);
			p.drawText(pillRect, Qt::AlignCenter, _theme.pillLabel);
			y += ph + 14.0;
		}

		// 3. Two-Tone Bold Title
		{
			const auto title = _badge.title.isEmpty()
				? QStringLiteral("LotusGram")
				: _badge.title;
			QString part1;
			QString part2;
			if (title.startsWith(QStringLiteral("LotusGram "))) {
				part1 = QStringLiteral("LotusGram ");
				part2 = title.mid(10);
			} else if (const auto sp = title.lastIndexOf(QLatin1Char(' ')); sp > 0) {
				part1 = title.left(sp + 1);
				part2 = title.mid(sp + 1);
			} else {
				part2 = title;
			}
			auto titleFont = font();
			titleFont.setPixelSize(21);
			titleFont.setBold(true);
			p.setFont(titleFont);
			const auto fm = QFontMetricsF(titleFont);
			const auto w1 = fm.horizontalAdvance(part1);
			const auto w2 = fm.horizontalAdvance(part2);
			const auto startX = (w - (w1 + w2)) / 2.0;
			const auto baseY = y + fm.ascent();
			if (!part1.isEmpty()) {
				p.setPen(primaryFg);
				p.drawText(QPointF(startX, baseY), part1);
			}
			p.setPen(accentText);
			p.drawText(QPointF(startX + w1, baseY), part2);
			y += fm.height() + 6.0;
		}

		// 4. Subtitle
		{
			const auto sub = _badge.description.isEmpty()
				? _theme.defaultSubtitle
				: _badge.description;
			auto subFont = font();
			subFont.setPixelSize(13);
			p.setFont(subFont);
			p.setPen(secondaryFg);
			const QRectF subRect(22.0, y, w - 44.0, 34.0);
			p.drawText(
				subRect,
				Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
				sub);
			y += 38.0;
		}

		// 5. Role Details Card with Watermark
		{
			const QRectF cardRect(20.0, y, w - 40.0, 102.0);
			auto fill = _theme.accentStart;
			fill.setAlpha(isDark ? 20 : 15);
			auto stroke = _theme.accentStart;
			stroke.setAlpha(isDark ? 82 : 55);
			p.setBrush(fill);
			p.setPen(QPen(stroke, 1.0));
			p.drawRoundedRect(cardRect, 18.0, 18.0);

			if (!_icon.isNull()) {
				p.save();
				QPainterPath clip;
				clip.addRoundedRect(cardRect, 18.0, 18.0);
				p.setClipPath(clip);
				p.setOpacity(isDark ? 0.11 : 0.13);
				const QRectF wmRect(
					cardRect.right() - 78.0,
					cardRect.bottom() - 74.0,
					92.0,
					92.0);
				p.drawImage(wmRect, _icon);
				p.restore();
			}

			auto bodyFont = font();
			bodyFont.setPixelSize(13);
			p.setFont(bodyFont);
			p.setPen(primaryFg);
			p.drawText(
				cardRect.adjusted(16.0, 14.0, -16.0, -14.0),
				Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
				_theme.roleDetails);
			y += cardRect.height() + 18.0;
		}

		// 6. Full-Width Gradient Pill CTA Button
		{
			_buttonRect = QRectF(20.0, std::min(y, double(h - 62)), w - 40.0, 44.0);
			QLinearGradient grad(_buttonRect.topLeft(), _buttonRect.topRight());
			grad.setColorAt(0.0, _hoverButton ? _theme.accentStart.lighter(108) : _theme.accentStart);
			grad.setColorAt(1.0, _hoverButton ? _theme.accentEnd.lighter(108) : _theme.accentEnd);
			p.setPen(Qt::NoPen);
			p.setBrush(grad);
			p.drawRoundedRect(_buttonRect, 22.0, 22.0);

			auto btnFont = font();
			btnFont.setPixelSize(14);
			btnFont.setBold(true);
			p.setFont(btnFont);
			p.setPen(Qt::white);
			p.drawText(_buttonRect, Qt::AlignCenter, QStringLiteral("Понятно"));
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto over = _buttonRect.contains(e->position());
		if (_hoverButton != over) {
			_hoverButton = over;
			setCursor(over ? Qt::PointingHandCursor : Qt::ArrowCursor);
			update();
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (e->button() == Qt::LeftButton && _buttonRect.contains(e->position())) {
			if (_onClose) {
				_onClose();
			}
		}
	}

private:
	BadgeInfo _badge;
	RoleTheme _theme;
	QImage _icon;
	QRectF _buttonRect;
	bool _hoverButton = false;
	Fn<void()> _onClose;
};

} // namespace

void ShowBadgeBox(
		not_null<Window::SessionController*> controller,
		const BadgeInfo &badge) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(364);
		box->setNoContentMargin(true);
		box->addRow(
			object_ptr<BadgeCardWidget>(
				box,
				badge,
				[=] { box->closeBox(); }),
			style::margins(0, 0, 0, 0));
	}));
}

} // namespace LotusGram
