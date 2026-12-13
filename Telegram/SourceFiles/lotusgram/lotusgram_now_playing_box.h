/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include "lotusgram/lotusgram_server.h"

#include <QtGui/QImage>

namespace Window {
class SessionController;
} // namespace Window

namespace LotusGram {

void ShowNowPlayingBox(
	not_null<Window::SessionController*> controller,
	const RpcTrackInfo &track,
	QImage localCover = QImage());

} // namespace LotusGram
