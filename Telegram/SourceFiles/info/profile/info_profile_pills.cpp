/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "info/profile/info_profile_pills.h"

#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_peer_id.h"
#include "data/data_saved_music.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history_item.h"
#include "info/profile/info_profile_balance_pill.h"
#include "info/profile/info_profile_music_button.h"
#include "info/profile/info_profile_top_bar.h"
#include "lotusgram/lotusgram_now_playing_box.h"
#include "lotusgram/lotusgram_server.h"
#include "lotusgram/lotusgram_settings.h"
#include "media/player/media_player_instance.h"
#include "ui/image/image.h"
#include "ui/text/format_song_document_name.h"

#include <QtCore/QPointer>
#include "ui/rect.h"
#include "wallet/wallet_card_view.h"

#include "styles/style_info.h"
#include "styles/style_info_profile_top_bar.h"

namespace Info::Profile {
namespace {

constexpr auto kFadeStart = 0.6;

[[nodiscard]] rpl::producer<DocumentData*> ProfileMusicValue(
		not_null<UserData*> user) {
	const auto savedMusic = &user->owner().savedMusic();
	const auto peerId = user->id;
	return rpl::single(
		peerId
	) | rpl::then(
		savedMusic->changed() | rpl::filter(rpl::mappers::_1 == peerId)
	) | rpl::map([=]() -> DocumentData* {
		const auto &list = savedMusic->list(peerId);
		const auto media = list.empty() ? nullptr : list.front()->media();
		return media ? media->document() : nullptr;
	}) | rpl::distinct_until_changed();
}

} // namespace

PillsRow::PillsRow(
	not_null<Ui::RpWidget*> parent,
	not_null<Window::SessionController*> controller,
	not_null<UserData*> user,
	rpl::producer<std::optional<QColor>> edgeColor,
	Fn<void()> showSavedMusic,
	bool underButtons)
: _parent(parent)
, _balance(std::make_unique<BalancePill>(
	parent,
	user,
	rpl::duplicate(edgeColor)))
, _music(std::make_unique<MusicButton>(parent))
, _listening(std::make_unique<MusicButton>(parent)) {
	const auto balance = _balance.get();
	balance->setClickedCallback([=] {
		if (balance->actionable()) {
			Wallet::ShowCardView(controller, user, balance);
		}
	});
	const auto music = _music.get();
	music->setClickedCallback([=] {
		if (music->actionable() && showSavedMusic) {
			showSavedMusic();
		}
	});

	const auto listening = _listening.get();
	std::move(
		edgeColor
	) | rpl::on_next([=](std::optional<QColor> color) {
		music->setOverrideBg(color);
		listening->setOverrideBg(color);
	}, _lifetime);

	const auto userId = peerToUser(user->id).bare;
	const auto currentLocalCover = [=]() -> QImage {
		if (!user->isSelf()) {
			return QImage();
		}
		if (const auto player = ::Media::Player::instance()) {
			const auto current = player->current(AudioMsgId::Type::Song);
			if (const auto doc = current.audio(); doc && doc->hasThumbnail()) {
				const auto view = doc->createMediaView();
				view->thumbnailWanted(current.contextId());
				if (const auto thumb = view->thumbnail()) {
					return thumb->original();
				}
			}
		}
		return QImage();
	};

	const auto activeRpcTrack = std::make_shared<std::optional<LotusGram::RpcTrackInfo>>();
	const auto activeRpcCover = std::make_shared<QImage>();
	const auto lastCoverKey = std::make_shared<QString>();

	listening->setClickedCallback([=] {
		if (listening->actionable() && *activeRpcTrack) {
			auto cover = *activeRpcCover;
			if (cover.isNull()) {
				cover = currentLocalCover();
			}
			LotusGram::ShowNowPlayingBox(controller, **activeRpcTrack, cover);
		}
	});

	const auto refreshListening = [=] {
		LotusGram::ServerClient::instance().fetchUserTrack(userId, false);
		const auto track = LotusGram::ServerClient::instance().trackForUser(userId);
		if (track && track->isActive()
			&& LotusGram::Settings::instance().showListeningInProfile()) {
			*activeRpcTrack = *track;
			auto formatted = Ui::Text::FormatSongName(
				QString(),
				track->displayLabel(),
				u"Слушает ·"_q);
			formatted.setNoDash(true);
			listening->updateData({ std::move(formatted) });
			listening->setTrack(track->title, track->artist, true);

			auto cover = currentLocalCover();
			if (cover.isNull() && !track->coverUrl.isEmpty()) {
				cover = LotusGram::ServerClient::instance().cachedCoverForUrl(track->coverUrl);
			}
			const auto trackKey = track->artist + QStringLiteral("::") + track->title;
			if (!cover.isNull()) {
				*activeRpcCover = cover;
				*lastCoverKey = trackKey;
				listening->setCover(cover);
			} else if (*lastCoverKey != trackKey) {
				*lastCoverKey = trackKey;
				*activeRpcCover = QImage();
				listening->setCover(QImage());
				const auto guard = QPointer<MusicButton>(listening);
				if (!track->coverUrl.isEmpty()) {
					LotusGram::ServerClient::instance().fetchCoverByUrl(
						track->coverUrl,
						[guard, activeRpcCover, lastCoverKey, trackKey](QImage img) {
							if (guard && !img.isNull() && *lastCoverKey == trackKey) {
								*activeRpcCover = img;
								guard->setCover(img);
							}
						});
				} else {
					LotusGram::ServerClient::instance().fetchTrackCover(
						track->artist,
						track->title,
						[guard, activeRpcCover, lastCoverKey, trackKey](QImage img, QString) {
							if (guard && !img.isNull() && *lastCoverKey == trackKey) {
								*activeRpcCover = img;
								guard->setCover(img);
							}
						});
				}
			}
			listening->show();
		} else {
			*activeRpcTrack = std::nullopt;
			*activeRpcCover = QImage();
			lastCoverKey->clear();
			listening->setCover(QImage());
			listening->hide();
		}
	};

	refreshListening();

	rpl::merge(
		LotusGram::ServerClient::instance().rpcUpdated(
		) | rpl::filter([=](uint64 updated) {
			return updated == userId;
		}) | rpl::to_empty,
		LotusGram::Settings::instance().changes()
	) | rpl::on_next([=] {
		refreshListening();
	}, _lifetime);

	const auto savedMusicMedia = std::make_shared<std::shared_ptr<Data::DocumentMedia>>();
	ProfileMusicValue(
		user
	) | rpl::on_next([=](DocumentData *document) {
		if (document) {
			music->updateData({ Ui::Text::FormatSongNameFor(document) });
			const auto meta = document->song();
			music->setTrack(meta && !meta->title.isEmpty() ? meta->title
				: Ui::Text::FormatSongNameFor(document).string(),
				meta ? meta->performer : QString(), false);
			QImage cover;
			if (document->hasThumbnail()) {
				const auto view = document->createMediaView();
				*savedMusicMedia = view;
				view->thumbnailWanted(Data::FileOrigin());
				if (const auto thumb = view->thumbnail()) {
					cover = thumb->original();
				}
			} else {
				*savedMusicMedia = nullptr;
			}
			music->setCover(cover);
			if (cover.isNull()) {
				QString artist;
				QString title;
				if (const auto song = document->song()) {
					artist = song->performer.trimmed();
					title = song->title.trimmed();
				}
				if (!title.isEmpty()) {
					const auto guard = QPointer<MusicButton>(music);
					LotusGram::ServerClient::instance().fetchTrackCover(
						artist,
						title,
						[guard](QImage img, QString) {
							if (guard && !img.isNull()) {
								guard->setCover(img);
							}
						});
				}
			}
			music->show();
		} else {
			*savedMusicMedia = nullptr;
			music->setCover(QImage());
			music->hide();
		}
	}, _lifetime);

	{
		_reserve = rpl::combine(
			balance->shownValue(),
			music->shownValue(),
			listening->shownValue()
		) | rpl::map([=](bool hasBalance, bool hasMusic, bool hasListening) {
			if (!hasBalance && !hasMusic && !hasListening) return 0;
			const auto row = hasMusic ? MusicButton::kCardHeight
				: hasBalance ? st::infoProfileBalancePillHeight : 0;
			return row + (hasListening ? MusicButton::kCardHeight : 0)
				+ (hasListening && row ? st::infoProfileTopBarPillsGap : 0)
				+ (underButtons ? st::infoProfileTopBarPillsReserve - st::infoProfileBalancePillHeight : 0);
		});
	}

	rpl::merge(
		balance->naturalWidthValue() | rpl::to_empty,
		balance->shownValue() | rpl::to_empty,
		music->naturalWidthValue() | rpl::to_empty,
		music->shownValue() | rpl::to_empty,
		listening->naturalWidthValue() | rpl::to_empty,
		listening->shownValue() | rpl::to_empty
	) | rpl::on_next([=] {
		layout();
	}, _lifetime);
}

PillsRow::~PillsRow() = default;

rpl::producer<int> PillsRow::reserveValue() const {
	return _reserve.value();
}

void PillsRow::place(int top, float64 progress) {
	const auto opacity = std::clamp(
		(progress - kFadeStart) / (1. - kFadeStart),
		0.,
		1.);
	_balance->setOpacity(opacity);
	_music->setOpacity(opacity);
	_listening->setOpacity(opacity);
	_top = top;
	if (_outerWidth != _parent->width()) {
		layout();
	} else {
		const auto hasListening = !_listening->isHidden();
		const auto mainTop = hasListening
			? (_top + _listening->height() + st::infoProfileTopBarPillsGap)
			: _top;
		_listening->move(_listening->x(), _top);
		_balance->move(_balance->x(), mainTop);
		_music->move(_music->x(), mainTop);
	}
}

rpl::lifetime &PillsRow::lifetime() {
	return _lifetime;
}

void PillsRow::layout() {
	_outerWidth = _parent->width();
	const auto &padding = st::infoProfileTopBarActionButtonsPadding;
	const auto available = _outerWidth - rect::m::sum::h(padding);
	if (available <= 0) {
		return;
	}
	const auto hasBalance = !_balance->isHidden();
	const auto hasMusic = !_music->isHidden();
	const auto gap = (hasBalance && hasMusic)
		? st::infoProfileTopBarPillsGap
		: 0;
	auto balanceWidth = 0;
	if (hasBalance) {
		const auto chrome = hasMusic ? _music->minimumWidth() : 0;
		_balance->resizeToNaturalWidth(
			std::max(available - gap - chrome, 0));
		const auto fitted = _balance->fittedWidth();
		if (fitted < _balance->width()) {
			_balance->resizeToWidth(fitted);
		}
		balanceWidth = _balance->width();
	}
	auto musicWidth = 0;
	if (hasMusic) {
		_music->resizeToWidth(
			std::max(available - gap - balanceWidth, 0));
		musicWidth = _music->width();
	}
	const auto hasListening = !_listening->isHidden();
	if (hasListening) {
		_listening->resizeToWidth(available);
		const auto listeningLeft = padding.left()
			+ (available - _listening->width()) / 2;
		_listening->move(listeningLeft, _top);
	}
	const auto mainTop = hasListening
		? (_top + _listening->height() + st::infoProfileTopBarPillsGap)
		: _top;
	const auto left = padding.left()
		+ (available - musicWidth - gap - balanceWidth) / 2;
	_music->move(left, mainTop);
	_balance->move(left + musicWidth + gap, mainTop);
}

void TopBar::setupPills(
		not_null<Window::SessionController*> controller,
		Fn<void()> showSavedMusic) {
	const auto user = _peer->asUser();
	if (!user
		|| _savedMessages
		|| _topic
		|| !(_source == Source::Profile
			|| (_source == Source::Stories && user->isSelf()))) {
		return;
	}
	_pills = std::make_unique<PillsRow>(
		this,
		controller,
		user,
		_edgeColor.value(),
		std::move(showSavedMusic),
		_hasActions);
	_pills->reserveValue(
	) | rpl::on_next([=](int reserve) {
		applyPillsReserve(reserve);
	}, _pills->lifetime());
}

void TopBar::applyPillsReserve(int reserve) {
	const auto applied = _pillsReserve.current();
	if (applied == reserve) {
		return;
	}
	const auto base = QWidget::maximumHeight() - applied;
	QWidget::setMaximumHeight(base + reserve);
	_cachedGradient = QImage();
	_cachedClipPath = QPainterPath();
	_pillsReserve = reserve;
	updateLabelsPosition();
	update();
}

rpl::producer<int> TopBar::desiredHeightValue() const {
	return _pillsReserve.value() | rpl::map([=] {
		return QWidget::maximumHeight();
	});
}

} // namespace Info::Profile
