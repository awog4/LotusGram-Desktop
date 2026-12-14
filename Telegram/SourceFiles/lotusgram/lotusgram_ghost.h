#pragma once

class History;

namespace LotusGram {

bool MayRead(not_null<History*> history);
void OnChatAction(not_null<History*> history, bool readInbox);

} // namespace LotusGram
