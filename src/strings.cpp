#include "strings.h"

#include <windows.h>

#include <cwchar>

namespace str {

#define X(name, english, japanese) const wchar_t* name = english;
MILK_TEA_TEXTS(X)
#undef X

void selectLanguage(const wchar_t* language) {
    bool japanese = language ? wcscmp(language, L"ja") == 0
                             : PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE;
#define X(name, english, japaneseText) name = japanese ? japaneseText : english;
    MILK_TEA_TEXTS(X)
#undef X
}

}  // namespace str
