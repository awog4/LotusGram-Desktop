/*
This file is part of LotusGram Desktop.
*/
#pragma once

#include "settings/settings_common_session.h"

namespace Settings {

class LotusGramSection : public Section<LotusGramSection> {
public:
	LotusGramSection(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent();
};

[[nodiscard]] Type LotusGramId();

} // namespace Settings
