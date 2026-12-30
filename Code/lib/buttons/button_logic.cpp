#include "button_logic.h"

void ButtonLogic::read(Key& k, bool raw, uint32_t now) {
    if (raw == k.raw) return;
    k.raw = raw;
    k.rawSince = now;
}

// True if the button has just gone down or up for real. Subtracting times also works when the
// clock wraps around after 49 days.
bool ButtonLogic::settle(Key& k, uint32_t now) {
    if (k.raw == k.down || now - k.rawSince < kDebounceMs) return false;
    k.down = k.raw;
    if (k.down) k.downSince = k.rawSince;
    return true;
}

Btn ButtonLogic::update(bool next, bool prev, bool menu, uint32_t now) {
    read(next_, next, now);
    read(prev_, prev, now);
    read(menu_, menu, now);
    if (settle(next_, now) && next_.down) return Btn::Next;
    if (settle(prev_, now) && prev_.down) return Btn::Prev;
    if (settle(menu_, now) && !menu_.down) {
        return menu_.rawSince - menu_.downSince >= kLongMs ? Btn::MenuLong : Btn::Menu;
    }
    return Btn::None;
}
