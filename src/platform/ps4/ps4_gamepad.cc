#include "platform/ps4/ps4_gamepad.h"

#ifdef __PS4__

#include <algorithm>

#include "plib/gnw/input.h"
#include "plib/gnw/kb.h"
#include "platform/ps4/ps4_boot_menu.h"
#include "platform/ps4/ps4.h"
#include "platform/ps4/ps4_ime.h"

#include <orbis/Pad.h>

namespace fallout {

namespace {

SDL_GameController* g_gamepad;
int g_padHandle = -1;
OrbisPadData g_padState = {};
bool g_padStateValid = false;
bool g_previousButtons[SDL_CONTROLLER_BUTTON_MAX] = {};
Uint32 g_lastPoll = 0;
float g_fractionalX = 0.0f;
float g_fractionalY = 0.0f;

uint32_t nativeButtonMask(SDL_GameControllerButton button)
{
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return ORBIS_PAD_BUTTON_CROSS;
    case SDL_CONTROLLER_BUTTON_B: return ORBIS_PAD_BUTTON_CIRCLE;
    case SDL_CONTROLLER_BUTTON_X: return ORBIS_PAD_BUTTON_SQUARE;
    case SDL_CONTROLLER_BUTTON_Y: return ORBIS_PAD_BUTTON_TRIANGLE;
    case SDL_CONTROLLER_BUTTON_BACK: return 0x0001; // DS4 SHARE
    case SDL_CONTROLLER_BUTTON_START: return ORBIS_PAD_BUTTON_OPTIONS;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return ORBIS_PAD_BUTTON_L3;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return ORBIS_PAD_BUTTON_R3;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return ORBIS_PAD_BUTTON_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return ORBIS_PAD_BUTTON_R1;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return ORBIS_PAD_BUTTON_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return ORBIS_PAD_BUTTON_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return ORBIS_PAD_BUTTON_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return ORBIS_PAD_BUTTON_RIGHT;
    default: return 0;
    }
}

bool controllerButtonDown(SDL_GameControllerButton button)
{
    if (g_padStateValid) {
        uint32_t mask = nativeButtonMask(button);
        if (mask != 0) return (g_padState.buttons & mask) != 0;
    }
    return g_gamepad != nullptr && SDL_GameControllerGetButton(g_gamepad, button) != 0;
}

bool pressedEdge(SDL_GameControllerButton button)
{
    bool down = controllerButtonDown(button);
    bool pressed = down && !g_previousButtons[button];
    g_previousButtons[button] = down;
    return pressed;
}

} // namespace

void ps4GamepadOpen()
{
    g_padHandle = ps4BootMenuTakePadHandle();
    ps4Log("[ps4] gameplay native pad handle=%d\n", g_padHandle);
    if (g_gamepad == nullptr) {
        g_gamepad = ps4BootMenuTakeController();
        if (g_gamepad != nullptr) {
            ps4Log("[ps4] gameplay adopted preinitialized controller: %s\n", SDL_GameControllerName(g_gamepad));
        }
    }

    if ((SDL_WasInit(SDL_INIT_GAMECONTROLLER) & SDL_INIT_GAMECONTROLLER) == 0) {
        SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    }

    if (g_gamepad == nullptr) {
        for (int i = 0; i < SDL_NumJoysticks(); i++) {
            if (SDL_IsGameController(i)) {
                g_gamepad = SDL_GameControllerOpen(i);
                if (g_gamepad != nullptr) {
                    ps4Log("[ps4] gameplay opened controller after startup: %s\n", SDL_GameControllerName(g_gamepad));
                    break;
                }
            }
        }
    }
    ps4Log("[ps4] gameplay controller ready=%d joysticks=%d\n", g_gamepad != nullptr, SDL_NumJoysticks());
    if (g_padHandle >= 0) {
        int padRc = scePadReadState(g_padHandle, &g_padState);
        g_padStateValid = padRc == 0;
        ps4Log("[ps4] initial native pad read=%d connected=%d buttons=0x%08x\n",
            padRc, g_padState.connected, g_padState.buttons);
    }
    g_lastPoll = SDL_GetTicks();
}

void ps4GamepadClose()
{
    if (g_gamepad != nullptr) {
        SDL_GameControllerClose(g_gamepad);
        g_gamepad = nullptr;
    }
    if (g_padHandle >= 0) {
        scePadClose(g_padHandle);
        g_padHandle = -1;
    }
    g_padStateValid = false;
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

bool ps4GamepadIsOpen()
{
    return g_padHandle >= 0 || (g_gamepad != nullptr && SDL_GameControllerGetAttached(g_gamepad));
}

void ps4GamepadPoll(int* wheelX, int* wheelY)
{
    if (wheelX != nullptr) *wheelX = 0;
    if (wheelY != nullptr) *wheelY = 0;
    if (ps4ImeIsActive()) return;
    if (!ps4GamepadIsOpen()) return;

    if (g_gamepad != nullptr) SDL_GameControllerUpdate();
    g_padStateValid = g_padHandle >= 0 && scePadReadState(g_padHandle, &g_padState) == 0;
    Uint32 now = SDL_GetTicks();
    Uint32 elapsed = std::min<Uint32>(now - g_lastPoll, 50);
    g_lastPoll = now;

    // The right stick acts as a relative pointer. Limiting the per-frame delta
    // keeps the cursor controllable at both low and high frame rates.
    int axisX = g_padStateValid
        ? ((int)g_padState.rightStick.x - 128) * 256
        : (g_gamepad != nullptr ? SDL_GameControllerGetAxis(g_gamepad, SDL_CONTROLLER_AXIS_RIGHTX) : 0);
    int axisY = g_padStateValid
        ? ((int)g_padState.rightStick.y - 128) * 256
        : (g_gamepad != nullptr ? SDL_GameControllerGetAxis(g_gamepad, SDL_CONTROLLER_AXIS_RIGHTY) : 0);
    constexpr int deadZone = 5000;
    if (std::abs(axisX) < deadZone) axisX = 0;
    if (std::abs(axisY) < deadZone) axisY = 0;
    g_fractionalX += (float)axisX / 32767.0f * 0.65f * elapsed;
    g_fractionalY += (float)axisY / 32767.0f * 0.65f * elapsed;

    // Simple keyboard shortcuts keep the existing Fallout 1 menus reachable.
    if (pressedEdge(SDL_CONTROLLER_BUTTON_START)) GNW_add_input_buffer(KEY_ESCAPE);
    if (pressedEdge(SDL_CONTROLLER_BUTTON_X)) GNW_add_input_buffer('s'); // Skilldex
    if (pressedEdge(SDL_CONTROLLER_BUTTON_Y)) GNW_add_input_buffer('c'); // Character
    if (pressedEdge(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) GNW_add_input_buffer('i'); // Inventory
    if (pressedEdge(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) GNW_add_input_buffer('n'); // Weapon mode
}

void ps4GamepadFillMouse(MouseData* mouseState)
{
    if (mouseState == nullptr || ps4ImeIsActive() || !ps4GamepadIsOpen()) return;
    mouseState->x += (int)g_fractionalX;
    mouseState->y += (int)g_fractionalY;
    g_fractionalX -= (int)g_fractionalX;
    g_fractionalY -= (int)g_fractionalY;
    mouseState->buttons[0] |= controllerButtonDown(SDL_CONTROLLER_BUTTON_A);
    mouseState->buttons[1] |= controllerButtonDown(SDL_CONTROLLER_BUTTON_B);
}

void ps4GamepadWorldMove()
{
    // Fallout 1 uses cursor based movement; the right-stick pointer is the
    // controller navigation path for this port.
}

} // namespace fallout

#endif // __PS4__
