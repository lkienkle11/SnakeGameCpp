#include "UI/WindowFocus.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <X11/Xlib.h>
#include <cstring>
#endif

namespace snake::ui {

#ifdef __APPLE__
extern "C" void snakeMacBringAppWindowsToFront();
#endif

void bringAppWindowToFront(sf::RenderWindow& window) {
    window.setVisible(true);

#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(window.getNativeHandle());
    if (hwnd) {
        if (IsIconic(hwnd)) {
            ShowWindow(hwnd, SW_RESTORE);
        } else {
            ShowWindow(hwnd, SW_SHOW);
        }

        HWND fg = GetForegroundWindow();
        DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD curTid = GetCurrentThreadId();
        bool attached = false;
        if (fgTid != 0 && fgTid != curTid) {
            attached = (AttachThreadInput(fgTid, curTid, TRUE) != 0);
        }
        // Toggle TOPMOST briefly so hidden/background windows reliably pop above Explorer
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        BringWindowToTop(hwnd);
        SetForegroundWindow(hwnd);
        SetActiveWindow(hwnd);
        if (attached) {
            AttachThreadInput(fgTid, curTid, FALSE);
        }
    }
    window.requestFocus();

#elif defined(__APPLE__)
    snakeMacBringAppWindowsToFront();
    window.requestFocus();

#elif defined(__linux__)
    auto handle = window.getNativeHandle();
    if (handle) {
        Display* dpy = XOpenDisplay(nullptr);
        if (dpy) {
            Window xwin = static_cast<Window>(handle);
            XMapRaised(dpy, xwin);

            Atom netActive = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
            if (netActive != None) {
                XEvent ev{};
                ev.type = ClientMessage;
                ev.xclient.window = xwin;
                ev.xclient.message_type = netActive;
                ev.xclient.format = 32;
                ev.xclient.data.l[0] = 2; // source indication: pager/direct user request
                ev.xclient.data.l[1] = CurrentTime;
                ev.xclient.data.l[2] = 0;
                XSendEvent(dpy, DefaultRootWindow(dpy), False,
                           SubstructureRedirectMask | SubstructureNotifyMask, &ev);
            }
            XFlush(dpy);
            XCloseDisplay(dpy);
        }
    }
    window.requestFocus();
#else
    window.requestFocus();
#endif
}

} // namespace snake::ui
