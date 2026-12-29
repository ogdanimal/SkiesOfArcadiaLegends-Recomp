// The fonts of the sharp letters (sharp_text.cpp), cut down to Western letters, TTF files in memory.
// letter_font.cpp is made by tools/make-ui-font.py -l
#pragma once
#include <cstdint>

namespace host
{
// [Skies] TextFont: 1 BIZ UDGothic, 2 BIZ UDMincho, 3 M PLUS 1 Code, 4 Yomogi; null for any other
const unsigned char* LetterFont(int font);
}
