#ifndef FALLOUT_PLATFORM_PS4_PS4_IME_H_
#define FALLOUT_PLATFORM_PS4_PS4_IME_H_

#ifdef __PS4__

namespace fallout {

// Opens the PS4 system keyboard for a GNW text-entry field.
bool ps4ImeBegin(const char* initialText, const char* title, int maxLength);

// Polls the native dialog and yields the equivalent GNW key stream one key at a time.
int ps4ImeGetInput();
void ps4ImeEnd();
bool ps4ImeIsActive();

} // namespace fallout

#endif // __PS4__

#endif // FALLOUT_PLATFORM_PS4_PS4_IME_H_
