#include "input_rgds.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#ifdef __linux__
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace inotia3 {

#ifdef __linux__
namespace {

bool testBit(const uint8_t* bits, int bit) {
    return ((bits[bit / 8] >> (bit % 8)) & 1u) != 0;
}

bool probeTouchscreenFd(int fd, bool& outUsesMt, int& minX, int& maxX, int& minY, int& maxY, std::string& outName) {
    uint8_t evBits[(EV_MAX + 7) / 8]{};
    uint8_t absBits[(ABS_MAX + 7) / 8]{};
    uint8_t keyBits[(KEY_MAX + 7) / 8]{};
    if (ioctl(fd, EVIOCGBIT(0, sizeof(evBits)), evBits) < 0) return false;
    if (!testBit(evBits, EV_ABS) || !testBit(evBits, EV_KEY)) return false;
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits) < 0) return false;
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) < 0) return false;
    if (!testBit(keyBits, BTN_TOUCH)) return false;

    bool hasMt = testBit(absBits, ABS_MT_POSITION_X) && testBit(absBits, ABS_MT_POSITION_Y);
    bool hasSt = testBit(absBits, ABS_X) && testBit(absBits, ABS_Y);
    if (!hasMt && !hasSt) return false;

    struct input_absinfo absX{}, absY{};
    if (hasMt) {
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &absX);
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &absY);
        outUsesMt = true;
    } else {
        ioctl(fd, EVIOCGABS(ABS_X), &absX);
        ioctl(fd, EVIOCGABS(ABS_Y), &absY);
        outUsesMt = false;
    }

    minX = absX.minimum;
    maxX = (absX.maximum > absX.minimum) ? absX.maximum : 1023;
    minY = absY.minimum;
    maxY = (absY.maximum > absY.minimum) ? absY.maximum : 767;

    char nameBuf[128]{};
    if (ioctl(fd, EVIOCGNAME(sizeof(nameBuf)), nameBuf) >= 0) {
        outName = nameBuf;
    }
    return true;
}

} // namespace

void InputRgds::openEvdevTouchscreen() {
    auto tryOpen = [](const char* path, EvTouchDev& dev, bool isTop) -> bool {
        if (dev.fd >= 0 || !path || path[0] == '\0' || std::strncmp(path, "/dev/input/", 11) != 0) return false;
        int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return false;
        std::string devName;
        if (probeTouchscreenFd(fd, dev.usesMt, dev.minX, dev.maxX, dev.minY, dev.maxY, devName)) {
            dev.fd = fd;
            dev.isPhysicalTop = isTop;
            std::cout << "[Input] Evdev touch opened (" << (isTop ? "TOP" : "BOT") << "): " << path
                      << " (" << devName << ") X=[" << dev.minX << ".." << dev.maxX
                      << "] Y=[" << dev.minY << ".." << dev.maxY << "]\n";
            return true;
        }
        close(fd);
        return false;
    };

    std::string botPath;
    std::string topPath;
    if (const char* envTouch = std::getenv("BANANA_TOUCH")) {
        if (tryOpen(envTouch, evBot_, false)) botPath = envTouch;
    }
    if (const char* envTop = std::getenv("BANANA_TOP_TOUCH")) {
        if (botPath != envTop && tryOpen(envTop, evTop_, true)) topPath = envTop;
    }

    for (int i = 0; i < 16 && (evBot_.fd < 0 || evTop_.fd < 0); ++i) {
        std::string path = "/dev/input/event" + std::to_string(i);
        if (path == botPath || path == topPath) continue;
        if (evBot_.fd < 0) {
            if (tryOpen(path.c_str(), evBot_, false)) { botPath = path; continue; }
        }
        if (evTop_.fd < 0) {
            if (tryOpen(path.c_str(), evTop_, true)) { topPath = path; }
        }
    }
    if (evBot_.fd < 0 && evTop_.fd < 0) {
        std::cout << "[Input] Warning: no evdev touchscreen found under /dev/input/event*\n";
    }
}

void InputRgds::pollEvdevDev(EvTouchDev& dev, InputState& state) {
    if (dev.fd < 0) return;

    struct input_event ev{};
    bool changed = false;
    bool sawDown = false;
    bool sawUp = false;
    for (int evCount = 0; evCount < 64; ++evCount) {
        ssize_t n = read(dev.fd, &ev, sizeof(ev));
        if (n < static_cast<ssize_t>(sizeof(ev))) break;

        if (ev.type == EV_ABS) {
            if (dev.usesMt) {
                if (ev.code == ABS_MT_SLOT) {
                    dev.slot = ev.value;
                } else if (ev.code == ABS_MT_TRACKING_ID) {
                    if (ev.value != -1 && dev.activeSlot < 0) {
                        dev.activeSlot = dev.slot;
                        if (!dev.touchDown) sawDown = true;
                        dev.touchDown = true;
                        changed = true;
                    } else if (ev.value == -1 && dev.slot == dev.activeSlot) {
                        dev.activeSlot = -1;
                        if (dev.touchDown) sawUp = true;
                        dev.touchDown = false;
                        changed = true;
                    }
                } else if (dev.slot == dev.activeSlot || (dev.activeSlot < 0 && dev.slot == 0)) {
                    if (ev.code == ABS_MT_POSITION_X) {
                        dev.rawX = ev.value;
                        dev.hasPos = true;
                        changed = true;
                    } else if (ev.code == ABS_MT_POSITION_Y) {
                        dev.rawY = ev.value;
                        dev.hasPos = true;
                        changed = true;
                    }
                }
            } else {
                if (ev.code == ABS_X) {
                    dev.rawX = ev.value;
                    dev.hasPos = true;
                    changed = true;
                } else if (ev.code == ABS_Y) {
                    dev.rawY = ev.value;
                    dev.hasPos = true;
                    changed = true;
                }
            }
        } else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
            bool down = (ev.value != 0);
            if (down && !dev.touchDown) sawDown = true;
            if (!down && dev.touchDown) sawUp = true;
            dev.touchDown = down;
            changed = true;
        }
    }

    // Populate held touch coordinates even when no new events arrived this frame (fixes dropped hold!)
    if (changed || dev.touchDown) {
        if (dev.hasPos) {
            int spanX = std::max(1, dev.maxX - dev.minX);
            int spanY = std::max(1, dev.maxY - dev.minY);
            state.touchX = std::clamp(((dev.rawX - dev.minX) * (DualScreen::kScreenW - 1)) / spanX,
                                      0, DualScreen::kScreenW - 1);
            state.touchY = std::clamp(((dev.rawY - dev.minY) * (DualScreen::kScreenH - 1)) / spanY,
                                      0, DualScreen::kScreenH - 1);
        }
        state.touchDown = dev.touchDown;
        state.touchFromPhysicalTop = dev.isPhysicalTop;
        if (sawDown) state.touchJustPressed = true;
        if (sawUp && (dev.prevTouchDown || sawDown)) state.touchJustReleased = true;
        dev.prevTouchDown = dev.touchDown;
    }
}

void InputRgds::pollEvdevTouch(InputState& state) {
    pollEvdevDev(evBot_, state);
    if (!state.touchDown && !state.touchJustPressed && !state.touchJustReleased) {
        pollEvdevDev(evTop_, state);
    } else {
        InputState drain{};
        pollEvdevDev(evTop_, drain);
    }
}
#endif

void InputRgds::init(bool useEvdevTouch) {
    if (const char* dbFile = std::getenv("SDL_GAMECONTROLLERCONFIG_FILE")) {
        if (dbFile[0] != '\0') {
            int added = SDL_GameControllerAddMappingsFromFile(dbFile);
            std::cout << "[Input] Loaded controller DB " << dbFile << " (" << added << " mappings)\n";
        }
    }

    int nJoy = SDL_NumJoysticks();
    std::cout << "[Input] Detected joysticks=" << nJoy << "\n";
    for (int i = 0; i < nJoy; ++i) {
        const char* jName = SDL_JoystickNameForIndex(i);
        bool isGc = (SDL_IsGameController(i) == SDL_TRUE);
        char guidStr[64]{};
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guidStr, sizeof(guidStr));
        std::cout << "  Joystick[" << i << "] name=\"" << (jName ? jName : "?")
                  << "\" guid=" << guidStr << " isGameController=" << (isGc ? 1 : 0) << "\n";
        if (!controller_ && isGc) {
            controller_ = SDL_GameControllerOpen(i);
            if (controller_) {
                std::cout << "[Input] Opened SDL_GameController[" << i << "]\n";
            }
        }
    }

    if (!controller_ && nJoy > 0) {
        rawJoy_ = SDL_JoystickOpen(0);
        if (rawJoy_) {
            std::cout << "[Input] Fallback to raw SDL_Joystick[0]: axes=" << SDL_JoystickNumAxes(rawJoy_)
                      << " buttons=" << SDL_JoystickNumButtons(rawJoy_)
                      << " hats=" << SDL_JoystickNumHats(rawJoy_) << "\n";
        }
    }

#ifdef __linux__
    if (useEvdevTouch) {
        openEvdevTouchscreen();
    }
#else
    (void)useEvdevTouch;
#endif
}

void InputRgds::shutdown() {
    if (controller_) {
        SDL_GameControllerClose(controller_);
        controller_ = nullptr;
    }
    if (rawJoy_) {
        SDL_JoystickClose(rawJoy_);
        rawJoy_ = nullptr;
    }
#ifdef __linux__
    if (evBot_.fd >= 0) {
        close(evBot_.fd);
        evBot_.fd = -1;
    }
    if (evTop_.fd >= 0) {
        close(evTop_.fd);
        evTop_.fd = -1;
    }
#endif
}

void InputRgds::poll(const DualScreen& screen, InputState& state) {
    state.touchJustPressed = false;
    state.touchJustReleased = false;
    state.audioWake = false;
    state.audioOutputRemoved = false;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_APP_DIDENTERFOREGROUND:
                state.audioWake = true;
                break;
            case SDL_WINDOWEVENT:
                if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ||
                    ev.window.event == SDL_WINDOWEVENT_RESTORED) state.audioWake = true;
                break;
            case SDL_AUDIODEVICEREMOVED:
                if (!ev.adevice.iscapture) state.audioOutputRemoved = true;
                break;
            case SDL_AUDIODEVICEADDED:
                if (!ev.adevice.iscapture) state.audioWake = true;
                break;
            case SDL_QUIT:
                state.quitRequested = true;
                break;

            case SDL_CONTROLLERDEVICEADDED:
                if (!controller_ && SDL_IsGameController(ev.cdevice.which)) {
                    controller_ = SDL_GameControllerOpen(ev.cdevice.which);
                    if (controller_ && rawJoy_) {
                        SDL_JoystickClose(rawJoy_);
                        rawJoy_ = nullptr;
                    }
                }
                break;

            case SDL_CONTROLLERDEVICEREMOVED:
                if (controller_ &&
                    ev.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_))) {
                    SDL_GameControllerClose(controller_);
                    controller_ = nullptr;
                }
                break;

            case SDL_JOYDEVICEADDED:
                if (!controller_ && !rawJoy_) {
                    if (SDL_IsGameController(ev.jdevice.which)) {
                        controller_ = SDL_GameControllerOpen(ev.jdevice.which);
                    } else {
                        rawJoy_ = SDL_JoystickOpen(ev.jdevice.which);
                    }
                }
                break;

            case SDL_JOYDEVICEREMOVED:
                if (rawJoy_ && ev.jdevice.which == SDL_JoystickInstanceID(rawJoy_)) {
                    SDL_JoystickClose(rawJoy_);
                    rawJoy_ = nullptr;
                }
                break;

            case SDL_KEYDOWN:
                if (!ev.key.repeat) {
                    if (ev.key.keysym.sym == SDLK_ESCAPE) state.quitRequested = true;
                }
                break;

            case SDL_FINGERDOWN:
                if (!hasActiveFinger_) {
                    int bx = 0, by = 0;
                    if (screen.mapToBottomScreen(ev.tfinger.windowID, ev.tfinger.x, ev.tfinger.y, bx, by)) {
                        hasActiveFinger_ = true;
                        activeFingerId_ = ev.tfinger.fingerId;
                        state.touchJustPressed = true;
                        state.touchDown = true;
                        state.touchX = bx;
                        state.touchY = by;
                    }
                }
                break;

            case SDL_FINGERMOTION:
                if (hasActiveFinger_ && ev.tfinger.fingerId == activeFingerId_) {
                    int bx = 0, by = 0;
                    if (screen.mapToBottomScreen(ev.tfinger.windowID, ev.tfinger.x, ev.tfinger.y, bx, by)) {
                        state.touchDown = true;
                        state.touchX = bx;
                        state.touchY = by;
                    }
                }
                break;

            case SDL_FINGERUP:
                if (hasActiveFinger_ && ev.tfinger.fingerId == activeFingerId_) {
                    hasActiveFinger_ = false;
                    state.touchDown = false;
                    state.touchJustReleased = true;
                }
                break;

            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.which != SDL_TOUCH_MOUSEID && ev.button.button == SDL_BUTTON_LEFT) {
                    int bx = 0, by = 0;
                    if (screen.mapMouseToBottomScreen(ev.button.windowID, ev.button.x, ev.button.y, bx, by)) {
                        state.touchJustPressed = true;
                        state.touchDown = true;
                        state.touchX = bx;
                        state.touchY = by;
                    }
                }
                break;

            case SDL_MOUSEBUTTONUP:
                if (ev.button.which != SDL_TOUCH_MOUSEID && ev.button.button == SDL_BUTTON_LEFT) {
                    state.touchDown = false;
                    state.touchJustReleased = true;
                }
                break;

            case SDL_MOUSEMOTION:
                if (ev.motion.which != SDL_TOUCH_MOUSEID && state.touchDown) {
                    int bx = 0, by = 0;
                    if (screen.mapMouseToBottomScreen(ev.motion.windowID, ev.motion.x, ev.motion.y, bx, by)) {
                        state.touchX = bx;
                        state.touchY = by;
                    }
                }
                break;

            default:
                break;
        }
    }

#ifdef __linux__
    pollEvdevTouch(state);
#endif

    int mx = 0, my = 0;
    float ax = 0.0f, ay = 0.0f;

    const Uint8* kb = SDL_GetKeyboardState(nullptr);
    if (kb[SDL_SCANCODE_LEFT] || kb[SDL_SCANCODE_A]) mx -= 1;
    if (kb[SDL_SCANCODE_RIGHT] || kb[SDL_SCANCODE_D]) mx += 1;
    if (kb[SDL_SCANCODE_UP] || kb[SDL_SCANCODE_W]) my -= 1;
    if (kb[SDL_SCANCODE_DOWN] || kb[SDL_SCANCODE_S]) my += 1;

    bool a = kb[SDL_SCANCODE_SPACE] || kb[SDL_SCANCODE_J];
    bool b = kb[SDL_SCANCODE_K] || kb[SDL_SCANCODE_BACKSPACE];
    bool x = kb[SDL_SCANCODE_U];
    bool y = kb[SDL_SCANCODE_I];
    bool l1 = kb[SDL_SCANCODE_LSHIFT] != 0;
    bool r1 = kb[SDL_SCANCODE_RSHIFT] != 0;
    bool l2 = kb[SDL_SCANCODE_C] != 0;
    bool r2 = kb[SDL_SCANCODE_V] != 0;
    bool start = kb[SDL_SCANCODE_RETURN] != 0;
    bool select = kb[SDL_SCANCODE_TAB] != 0;

    if (controller_) {
        if (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) mx = -1;
        if (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) mx = 1;
        if (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_DPAD_UP)) my = -1;
        if (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) my = 1;

        Sint16 rawX = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX);
        Sint16 rawY = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY);
        float nx = static_cast<float>(rawX) / 32767.0f;
        float ny = static_cast<float>(rawY) / 32767.0f;
        if (std::hypot(nx, ny) >= 0.20f) {
            ax = std::clamp(nx, -1.0f, 1.0f);
            ay = std::clamp(ny, -1.0f, 1.0f);
            if (std::abs(ax) > 0.30f) mx = (ax > 0.0f) ? 1 : -1;
            if (std::abs(ay) > 0.30f) my = (ay > 0.0f) ? 1 : -1;
        }

        a = a || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_A) != 0);
        b = b || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_B) != 0);
        x = x || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_X) != 0);
        y = y || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_Y) != 0);
        l1 = l1 || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0);
        r1 = r1 || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0);
        // Trigger hysteresis (press > 12000, release < 6000) + unbound raw-button fallback for BananaOS
        const auto bindL2 = SDL_GameControllerGetBindForAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        const auto bindR2 = SDL_GameControllerGetBindForAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        if (bindL2.bindType != SDL_CONTROLLER_BINDTYPE_NONE) {
            const int lv = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
            l2 = l2 || (prevL2_ ? (lv > 6000) : (lv > 12000));
        } else if (SDL_Joystick* j = SDL_GameControllerGetJoystick(controller_)) {
            if (SDL_JoystickNumButtons(j) > 6) l2 = l2 || (SDL_JoystickGetButton(j, 6) != 0);
        }
        if (bindR2.bindType != SDL_CONTROLLER_BINDTYPE_NONE) {
            const int rv = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
            r2 = r2 || (prevR2_ ? (rv > 6000) : (rv > 12000));
        } else if (SDL_Joystick* j = SDL_GameControllerGetJoystick(controller_)) {
            if (SDL_JoystickNumButtons(j) > 7) r2 = r2 || (SDL_JoystickGetButton(j, 7) != 0);
        }
        start = start || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_START) != 0);
        select = select || (SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_BACK) != 0);
    } else if (rawJoy_) {
        if (SDL_JoystickNumHats(rawJoy_) > 0) {
            Uint8 hat = SDL_JoystickGetHat(rawJoy_, 0);
            if (hat & SDL_HAT_LEFT) mx = -1;
            if (hat & SDL_HAT_RIGHT) mx = 1;
            if (hat & SDL_HAT_UP) my = -1;
            if (hat & SDL_HAT_DOWN) my = 1;
        }
        int numAxes = SDL_JoystickNumAxes(rawJoy_);
        if (numAxes >= 2) {
            float nx = static_cast<float>(SDL_JoystickGetAxis(rawJoy_, 0)) / 32767.0f;
            float ny = static_cast<float>(SDL_JoystickGetAxis(rawJoy_, 1)) / 32767.0f;
            if (std::hypot(nx, ny) >= 0.20f) {
                ax = std::clamp(nx, -1.0f, 1.0f);
                ay = std::clamp(ny, -1.0f, 1.0f);
                if (std::abs(ax) > 0.30f) mx = (ax > 0.0f) ? 1 : -1;
                if (std::abs(ay) > 0.30f) my = (ay > 0.0f) ? 1 : -1;
            }
        }
        auto jBtn = [&](int idx) -> bool {
            return idx < SDL_JoystickNumButtons(rawJoy_) && SDL_JoystickGetButton(rawJoy_, idx) != 0;
        };
        a = a || jBtn(0);
        b = b || jBtn(1);
        x = x || jBtn(2);
        y = y || jBtn(3);
        l1 = l1 || jBtn(4);
        r1 = r1 || jBtn(5);
        // Only treat axes 4 & 5 as analog triggers on 6+ axis pads (avoids Right Stick X axis-2 collision!)
        const int trigL = (numAxes >= 6) ? SDL_JoystickGetAxis(rawJoy_, 4) : -32768;
        const int trigR = (numAxes >= 6) ? SDL_JoystickGetAxis(rawJoy_, 5) : -32768;
        l2 = l2 || jBtn(6) || (numAxes >= 6 && (prevL2_ ? (trigL > 6000) : (trigL > 12000)));
        r2 = r2 || jBtn(7) || (numAxes >= 6 && (prevR2_ ? (trigR > 6000) : (trigR > 12000)));
        select = select || jBtn(8);
        start = start || jBtn(9);
    }

    // Fallback analog vector from D-Pad/WASD when stick is neutral
    if (ax == 0.0f && ay == 0.0f && (mx != 0 || my != 0)) {
        float len = std::hypot(static_cast<float>(mx), static_cast<float>(my));
        ax = static_cast<float>(mx) / len;
        ay = static_cast<float>(my) / len;
    }

    state.moveX = mx;
    state.moveY = my;
    state.analogX = ax;
    state.analogY = ay;

    state.btnA = a;
    state.btnB = b;
    state.btnX = x;
    state.btnY = y;
    state.btnL1 = l1;
    state.btnR1 = r1;
    state.btnL2 = l2;
    state.btnR2 = r2;
    state.btnStart = start;
    state.btnSelect = select;

    state.btnAPressed = a && !prevA_;
    state.btnBPressed = b && !prevB_;
    state.btnXPressed = x && !prevX_;
    state.btnYPressed = y && !prevY_;
    state.btnL1JustPressed = l1 && !prevL1_;
    state.btnL1JustReleased = !l1 && prevL1_;
    state.btnR1Pressed = r1 && !prevR1_;
    state.btnL2Pressed = l2 && !prevL2_;
    state.btnR2Pressed = r2 && !prevR2_;
    state.btnStartPressed = start && !prevStart_;
    state.btnSelectPressed = select && !prevSelect_;

    prevA_ = a;
    prevB_ = b;
    prevX_ = x;
    prevY_ = y;
    prevL1_ = l1;
    prevR1_ = r1;
    prevL2_ = l2;
    prevR2_ = r2;
    prevStart_ = start;
    prevSelect_ = select;

    if (state.btnStart && state.btnSelect) {
        state.quitRequested = true;
    }
}

} // namespace inotia3
