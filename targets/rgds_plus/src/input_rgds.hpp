#pragma once

#include "dual_screen.hpp"
#include <SDL.h>

namespace inotia3 {

struct InputState {
    int moveX = 0; // -1, 0, +1
    int moveY = 0; // -1, 0, +1
    float analogX = 0.0f; // Normalized [-1.0, 1.0] for Tactical Radial Wheel
    float analogY = 0.0f;

    bool btnA = false;
    bool btnB = false;
    bool btnX = false;
    bool btnY = false;
    bool btnL1 = false;
    bool btnR1 = false;
    bool btnL2 = false;
    bool btnR2 = false;
    bool btnStart = false;
    bool btnSelect = false;

    // Edge-triggered presses for current frame
    bool btnAPressed = false;
    bool btnBPressed = false;
    bool btnXPressed = false;
    bool btnYPressed = false;
    bool btnL1JustPressed = false;
    bool btnL1JustReleased = false;
    bool btnR1Pressed = false;
    bool btnL2Pressed = false;
    bool btnR2Pressed = false;
    bool btnStartPressed = false;
    bool btnSelectPressed = false;

    bool audioWake = false;
    bool audioOutputRemoved = false;
    bool quitRequested = false;

    // Touchscreen / stylus state (1024x768 logical space)
    bool touchDown = false;
    bool touchJustPressed = false;
    bool touchJustReleased = false;
    bool touchFromPhysicalTop = false;
    int touchX = 0;
    int touchY = 0;
};

class InputRgds {
public:
    ~InputRgds() { shutdown(); }
    void init(bool useEvdevTouch = false);
    void shutdown();
    void poll(const DualScreen& screen, InputState& state);

private:
    SDL_GameController* controller_ = nullptr;
    SDL_Joystick* rawJoy_ = nullptr;
    bool hasActiveFinger_ = false;
    SDL_FingerID activeFingerId_ = 0;
    bool prevA_ = false;
    bool prevB_ = false;
    bool prevX_ = false;
    bool prevY_ = false;
    bool prevL1_ = false;
    bool prevR1_ = false;
    bool prevL2_ = false;
    bool prevR2_ = false;
    bool prevStart_ = false;
    bool prevSelect_ = false;

#ifdef __linux__
    struct EvTouchDev {
        int fd = -1;
        int minX = 0, maxX = 1023;
        int minY = 0, maxY = 767;
        int rawX = 0, rawY = 0;
        int slot = 0;
        int activeSlot = -1;
        bool hasPos = false;
        bool touchDown = false;
        bool prevTouchDown = false;
        bool usesMt = false;
        bool isPhysicalTop = false;
    };
    EvTouchDev evBot_{};
    EvTouchDev evTop_{};

    void openEvdevTouchscreen();
    void pollEvdevDev(EvTouchDev& dev, InputState& state);
    void pollEvdevTouch(InputState& state);
#endif
};

} // namespace inotia3
