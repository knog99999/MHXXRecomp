#include <assert.h>
#include <stdio.h>
#include "platform/ipad_touch.h"

static IpadTouch touch;
static bool menu, paused;
static IpadAction send_touch(SDL_EventType type, int id, float x, float y) {
    static Uint64 time;
    SDL_TouchFingerEvent e = {.type=type, .fingerID=id, .x=x, .y=y, .timestamp=(time += 30000000)};
    return ipad_touch_action(&touch, &e, menu, paused);
}
#define down(x,y) send_touch(SDL_EVENT_FINGER_DOWN, 1, x, y)
#define move(x,y) send_touch(SDL_EVENT_FINGER_MOTION, 1, x, y)
#define up(x,y) send_touch(SDL_EVENT_FINGER_UP, 1, x, y)
static IpadAction tap(float x, float y) {
    assert(down(x,y) == IPAD_NONE);
    return up(x,y);
}

int main(void) {
    assert(tap(.04f,.05f) == IPAD_MENU);
    assert(tap(.96f,.05f) == IPAD_CLOUD);
    assert(tap(.3f,.5f) == IPAD_NONE);
    assert(up(.04f,.04f) == IPAD_NONE);
    down(.04f,.04f);
    move(.04f,.4f);
    assert(up(.04f,.04f) == IPAD_NONE);
    down(.94f,.03f);
    send_touch(SDL_EVENT_FINGER_DOWN, 2, .03f, .03f);
    send_touch(SDL_EVENT_FINGER_DOWN, 3, .04f, .04f);
    assert(send_touch(SDL_EVENT_FINGER_UP, 3, .04f, .04f) == IPAD_NONE);
    assert(up(.94f,.03f) == IPAD_NONE);
    assert(send_touch(SDL_EVENT_FINGER_UP, 2, .03f, .03f) == IPAD_NONE);
    menu = true;
    assert(tap(.04f,.05f) == IPAD_MENU);
    assert(tap(.35f,.5f) == IPAD_CLICK);
    down(.5f,.6f);
    assert(move(.5f,.5f) == IPAD_SCROLL && touch.scroll < 0);
    assert(move(.5f,.65f) == IPAD_SCROLL && touch.scroll > 0);
    assert(up(.5f,.65f) == IPAD_NONE);
    down(.5f,.5f);
    assert(send_touch(SDL_EVENT_FINGER_CANCELED, 1, .5f, .5f) == IPAD_NONE);
    assert(up(.5f,.5f) == IPAD_NONE);
    down(.4f,.3f);
    menu = false;
    assert(up(.4f,.3f) == IPAD_NONE);
    assert(tap(.03f,.04f) == IPAD_MENU);
    // A pause never reuses a touch that started during play or a system gesture.
    down(.5f,.5f);
    paused = true;
    assert(up(.5f,.5f) == IPAD_NONE);
    assert(tap(.5f,.5f) == IPAD_RESUME);
    assert(tap(.04f,.04f) == IPAD_MENU);
    assert(tap(.95f,.04f) == IPAD_CLOUD);
    down(.5f,.5f);
    move(.5f,.2f);
    assert(up(.5f,.2f) == IPAD_NONE);
    down(.5f,.5f);
    send_touch(SDL_EVENT_FINGER_DOWN, 2, .6f, .6f);
    assert(up(.5f,.5f) == IPAD_NONE);
    assert(send_touch(SDL_EVENT_FINGER_UP, 2, .6f, .6f) == IPAD_NONE);
    menu = true;
    assert(tap(.5f,.5f) == IPAD_CLICK);
    puts("iPad shortcuts, touch clicks, scrolling, cancellation and swipe rejection: OK");
}
