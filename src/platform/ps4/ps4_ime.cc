#include "platform/ps4/ps4_ime.h"

#ifdef __PS4__

#include <algorithm>
#include <cstdint>
#include <cstring>

#include <orbis/CommonDialog.h>
#include <orbis/ImeDialog.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>

#include "platform/ps4/ps4.h"
#include "plib/gnw/kb.h"

namespace fallout {

namespace {

constexpr size_t kTextCapacity = 256;
constexpr size_t kKeyCapacity = kTextCapacity * 2;

// These buffers must outlive sceImeDialogInit. The Orbis ABI uses UTF-16 here
// even though the toolchain's wchar_t is 32-bit.
char16_t g_text[kTextCapacity] = {};
char16_t g_title[kTextCapacity] = {};
char16_t g_placeholder[kTextCapacity] = {};
char16_t g_initialText[kTextCapacity] = {};
int g_keys[kKeyCapacity] = {};
size_t g_keyCount = 0;
size_t g_keyIndex = 0;
uint32_t g_userId = ORBIS_USER_SERVICE_USER_ID_SYSTEM;
bool g_ready = false;
bool g_panelOpen = false;
bool g_textInputActive = false;
unsigned g_nonePolls = 0;

size_t copyAsciiToUtf16(const char* source, char16_t* destination, size_t capacity)
{
    size_t count = 0;
    if (source != nullptr) {
        while (source[count] != '\0' && count + 1 < capacity) {
            unsigned char value = static_cast<unsigned char>(source[count]);
            // The game's text input is byte based. Keep representable text and
            // avoid passing malformed UTF-8 through the PS4 dialog ABI.
            destination[count] = value < 0x80 ? static_cast<char16_t>(value) : u'?';
            count++;
        }
    }
    destination[count] = 0;
    return count;
}

bool initializeIme()
{
    if (g_ready) {
        return true;
    }

    int32_t userId = ORBIS_USER_SERVICE_USER_ID_INVALID;
    int32_t userResult = sceUserServiceGetInitialUser(&userId);
    if (userResult == 0 && userId != ORBIS_USER_SERVICE_USER_ID_INVALID) {
        g_userId = static_cast<uint32_t>(userId);
    }

    int32_t imeModuleResult = sceSysmoduleLoadModule(ORBIS_SYSMODULE_LIBIME);
    int32_t dialogModuleResult = sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);
    int32_t commonDialogResult = sceCommonDialogInitialize();
    g_ready = dialogModuleResult == 0;
    ps4Log("[ps4] IME init initialUser=%d userRc=0x%08x libime=0x%08x dialog=0x%08x common=0x%08x ready=%d\n",
        static_cast<int>(g_userId), static_cast<uint32_t>(userResult),
        static_cast<uint32_t>(imeModuleResult), static_cast<uint32_t>(dialogModuleResult),
        static_cast<uint32_t>(commonDialogResult), g_ready ? 1 : 0);
    return g_ready;
}

void appendAcceptedText()
{
    // Existing GNW fields retain their current text and edit using Backspace.
    // Replace it with the complete value returned by the PS4 system keyboard.
    size_t existingLength = 0;
    while (existingLength + 1 < kTextCapacity && g_initialText[existingLength] != 0) {
        existingLength++;
    }
    for (size_t index = 0; index < existingLength && g_keyCount < kKeyCapacity; index++) {
        g_keys[g_keyCount++] = KEY_BACKSPACE;
    }

    for (size_t index = 0; index + 1 < kTextCapacity && g_text[index] != 0; index++) {
        uint16_t value = static_cast<uint16_t>(g_text[index]);
        if (value >= 32 && value <= 126 && g_keyCount < kKeyCapacity) {
            g_keys[g_keyCount++] = value;
        }
    }
    if (g_keyCount < kKeyCapacity) {
        g_keys[g_keyCount++] = KEY_RETURN;
    }
}

void closePanel()
{
    if (g_panelOpen) {
        sceImeDialogTerm();
        g_panelOpen = false;
    }
}

} // namespace

bool ps4ImeBegin(const char* initialText, const char* title, int maxLength)
{
    g_keyCount = 0;
    g_keyIndex = 0;
    g_nonePolls = 0;
    g_textInputActive = false;
    if (!initializeIme()) {
        return false;
    }

    size_t initialLength = copyAsciiToUtf16(initialText, g_text, kTextCapacity);
    copyAsciiToUtf16(title != nullptr ? title : "Enter text", g_title, kTextCapacity);
    // The placeholder is also used as bounded scratch for the old value, so it
    // stays available after the dialog overwrites g_text with the result.
    g_placeholder[0] = 0;
    copyAsciiToUtf16(initialText, g_initialText, kTextCapacity);

    uint32_t limit = static_cast<uint32_t>(std::max(1, std::min(maxLength, 255)));
    if (initialLength > limit) {
        initialLength = limit;
        g_text[initialLength] = 0;
        g_initialText[initialLength] = 0;
    }

    OrbisImeDialogSetting setting = {};
    setting.userId = g_userId;
    setting.type = ORBIS_TYPE_BASIC_LATIN;
    setting.supportedLanguages = 0;
    setting.enterLabel = ORBIS_BUTTON_LABEL_DEFAULT;
    setting.inputMethod = ORBIS__DEFAULT;
    setting.maxTextLength = limit;
    setting.inputTextBuffer = reinterpret_cast<wchar_t*>(g_text);
    setting.posx = 0.0f;
    setting.posy = 0.0f;
    setting.horizontalAlignment = ORBIS_H_LEFT;
    setting.verticalAlignment = ORBIS_V_TOP;
    setting.placeholder = reinterpret_cast<const wchar_t*>(g_placeholder);
    setting.title = reinterpret_cast<const wchar_t*>(g_title);

    int32_t result = sceImeDialogInit(&setting, nullptr);
    ps4Log("[ps4] IME open rc=0x%08x limit=%u initial=%u\n",
        static_cast<uint32_t>(result), limit, static_cast<unsigned>(initialLength));
    if (result != 0) {
        return false;
    }

    g_panelOpen = true;
    g_textInputActive = true;
    return true;
}

int ps4ImeGetInput()
{
    if (g_keyIndex < g_keyCount) {
        return g_keys[g_keyIndex++];
    }
    if (!g_panelOpen) {
        return -1;
    }

    OrbisDialogStatus status = sceImeDialogGetStatus();
    if (status == ORBIS_DIALOG_STATUS_RUNNING) {
        g_nonePolls = 0;
        return -1;
    }
    if (status != ORBIS_DIALOG_STATUS_STOPPED) {
        // NONE can be an initial transient. Bound it so a failed system dialog
        // never traps the player in a text field forever.
        if (++g_nonePolls < 360) {
            return -1;
        }
        ps4Log("[ps4] IME status stayed NONE; treating as cancel\n");
        closePanel();
        g_keys[0] = KEY_ESCAPE;
        g_keyCount = 1;
        g_keyIndex = 0;
        return g_keys[g_keyIndex++];
    }

    OrbisDialogResult dialogResult = {};
    int32_t result = sceImeDialogGetResult(&dialogResult);
    closePanel();
    if (result == 0 && dialogResult.endstatus == ORBIS_DIALOG_OK) {
        appendAcceptedText();
    } else {
        g_keys[g_keyCount++] = KEY_ESCAPE;
    }
    return g_keyIndex < g_keyCount ? g_keys[g_keyIndex++] : -1;
}

void ps4ImeEnd()
{
    closePanel();
    g_textInputActive = false;
    g_keyCount = 0;
    g_keyIndex = 0;
}

bool ps4ImeIsActive()
{
    return g_textInputActive && (g_panelOpen || g_keyIndex < g_keyCount);
}

} // namespace fallout

#endif // __PS4__
