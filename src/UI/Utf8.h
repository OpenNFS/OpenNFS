#pragma once

#include <cstdint>
#include <string_view>

namespace OpenNFS {
    // Consume one Unicode scalar. Invalid input consumes one byte so a bad
    // label cannot read past its end or hide the valid text following it.
    inline uint32_t NextUtf8CodePoint(std::string_view &text) {
        constexpr uint32_t replacement = 0xfffd;
        if (text.empty()) return replacement;
        auto const lead = static_cast<unsigned char>(text.front());
        unsigned const length = lead < 0x80 ? 1 : lead >= 0xc2 && lead <= 0xdf ? 2 :
                                lead >= 0xe0 && lead <= 0xef ? 3 : lead >= 0xf0 && lead <= 0xf4 ? 4 : 0;
        uint32_t value = length == 1 ? lead : lead & (0x7f >> length);
        bool valid = length != 0 && text.size() >= length;
        for (unsigned i = 1; valid && i < length; ++i) {
            auto const byte = static_cast<unsigned char>(text[i]);
            valid = (byte & 0xc0) == 0x80;
            value = (value << 6) | (byte & 0x3f);
        }
        constexpr uint32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
        valid = valid && value >= minimum[length] && value <= 0x10ffff && !(value >= 0xd800 && value <= 0xdfff);
        text.remove_prefix(valid ? length : 1);
        return valid ? value : replacement;
    }
}
