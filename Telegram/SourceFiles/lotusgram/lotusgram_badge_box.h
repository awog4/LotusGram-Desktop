/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include "lotusgram/lotusgram_server.h"

namespace Window {
class SessionController;
} // namespace Window

namespace LotusGram {

void ShowBadgeBox(
	not_null<Window::SessionController*> controller,
	const BadgeInfo &badge);

} // namespace LotusGram
