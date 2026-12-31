#pragma once
#include <cstddef>
#include <cstdint>

enum class Btn : uint8_t { None, Next, Prev, Menu, MenuLong };

// Turns the raw state of the three buttons into presses. It knows nothing about pins or clocks, so
// it can be tested on the PC.
//
// Next and Prev count when they go down. Menu counts when it's let go, because only then is it
// clear whether the press was a long one.
class ButtonLogic {
public:
    static constexpr uint32_t kDebounceMs = 30;
    static constexpr uint32_t kLongMs = 1000;

    // Starts over. A button that is already down does nothing until it's pressed again, so the press
    // that woke the reader doesn't also turn a page.
    void begin(bool next, bool prev, bool menu);

    // Call often, with true for each button that is down. Gives one press at a time; if two
    // buttons change together, the second comes from the next call.
    Btn update(bool next, bool prev, bool menu, uint32_t now);

private:
    struct Key {
        bool raw = false;        // as last seen, with the contact's bouncing
        bool down = false;       // after debouncing
        uint32_t rawSince = 0;   // when raw last changed
        uint32_t downSince = 0;  // when the current press started
    };
    static void read(Key& k, bool raw, uint32_t now);
    static bool settle(Key& k, uint32_t now);

    Key next_, prev_, menu_;
    bool skipMenu_ = false;  // menu_ was down in begin() and hasn't been let go
};

// Turns keys typed on the PC into the same presses. A PC repeats a key that is held down, so
// without this one long hold is dozens of presses.
class KeyLogic {
public:
    static constexpr uint32_t kRepeatMs = 250;     // the same key again within this is still held
    static constexpr uint32_t kMenuWaitMs = 700;   // PCs start repeating after about 500 ms
    static constexpr uint32_t kLateMs = 100;

    // Call often, with everything typed since the last call: n, p, m or l, in either case. MENU
    // waits kMenuWaitMs to see if the key is held, which makes it a long press.
    //
    // Keys that came in while the screen was refreshing are dropped.
    Btn update(const char* typed, size_t len, uint32_t now);

private:
    Btn last_ = Btn::None;  // the last key seen, and when
    uint32_t lastAt_ = 0;
    bool menuWaiting_ = false;
    uint32_t menuAt_ = 0;
    uint32_t calledAt_ = 0;
};
