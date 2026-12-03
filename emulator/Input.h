#ifndef UKNCBTL_EMULATOR_INPUT_H_INCLUDED
#define UKNCBTL_EMULATOR_INPUT_H_INCLUDED
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
namespace input
{
class KeyQueue
{
public:
    bool Push(uint16_t event);
    uint16_t Pop();
private:
    std::array<uint16_t, 32> events{};
    std::size_t head = 0, count = 0;
};
// The legacy frontend supplies Windows virtual-key values; SDL input mapping
// will use its own adapter before sending UKNC scancodes to the core.
uint8_t MapKey(uint8_t key, bool latin);
uint16_t KeyTransition(uint8_t key, uint8_t current, uint8_t& previous, bool latin);
void NormalizeEnter(std::span<uint8_t, 256> keys, bool& enter, bool& numpad, bool& wasPressed);
uint8_t HitTest(std::span<const uint16_t> rectangles, int x, int y, int originX, int originY);
int16_t MouseAxis(int position, int previous, int low, int high, int displayedSize, int nativeSize);
bool MouseButton(int16_t state, bool focused);
}

#endif // UKNCBTL_EMULATOR_INPUT_H_INCLUDED
