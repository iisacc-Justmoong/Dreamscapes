#include "Dreamscapes/Native/NativeResidentCommand.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>

int main() {
    const auto empty = dreamscapes::native::residentCommand("");
    assert(empty.code == 2 && !empty.text.empty());
    const auto tooLarge = dreamscapes::native::residentCommand(std::string(256 * 1024 + 1, 'x'));
    assert(tooLarge.code == 2 && !tooLarge.text.empty());
}
