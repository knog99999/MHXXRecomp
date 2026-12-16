// Only the foreground menu accepts taps as clicks. Wait for release so a
// scroll or a system gesture never clicks a row or activates a shortcut.
#pragma once
#include <SDL3/SDL_events.h>

typedef enum { IPAD_NONE, IPAD_MENU, IPAD_CLOUD, IPAD_CLICK, IPAD_SCROLL, IPAD_RESUME } IpadAction;

typedef struct {
    SDL_FingerID finger;
    Uint64 start;
    float x, y, last_y, scroll;
    int contacts;
    bool cancelled, menu, moved, paused;
} IpadTouch;

static inline IpadAction ipad_corner(float x, float y) {
    if (x < 0 || x > 1 || y < 0 || y >= .09f) return IPAD_NONE;
    if (x < .08f) return IPAD_MENU;
    return x > .91f ? IPAD_CLOUD : IPAD_NONE;
}

static inline IpadAction ipad_touch_action(IpadTouch *t, const SDL_TouchFingerEvent *e, bool menu, bool paused) {
    if (e->type == SDL_EVENT_FINGER_DOWN) {
        if (t->contacts) {
            ++t->contacts;
            t->cancelled = true;
            return IPAD_NONE;
        }
        *t = (IpadTouch){.finger=e->fingerID, .start=e->timestamp, .x=e->x, .y=e->y,
                         .last_y=e->y, .contacts=1, .menu=menu, .paused=paused};
        return IPAD_NONE;
    }
    if (!t->contacts) return IPAD_NONE;
    if (e->type != SDL_EVENT_FINGER_MOTION) --t->contacts;
    if (t->cancelled || e->fingerID != t->finger || e->type == SDL_EVENT_FINGER_CANCELED ||
        menu != t->menu || paused != t->paused) {
        t->cancelled = true;
        return IPAD_NONE;
    }
    float dx = e->x - t->x, dy = e->y - t->y;
    if (dx*dx + dy*dy > .014f*.014f) t->moved = true;
    if (t->moved) {
        t->scroll = (e->y - t->last_y) * 12.f; // ImGui scrolls five font heights per wheel step.
        t->last_y = e->y;
        return menu && t->scroll != 0 && e->type == SDL_EVENT_FINGER_MOTION ? IPAD_SCROLL : IPAD_NONE;
    }
    if (e->type != SDL_EVENT_FINGER_UP || e->timestamp - t->start > 600000000ull) return IPAD_NONE;
    IpadAction corner = ipad_corner(t->x, t->y);
    if (corner != ipad_corner(e->x, e->y)) return IPAD_NONE;
    if (corner == IPAD_MENU) return IPAD_MENU;
    if (menu) return IPAD_CLICK;
    if (paused && corner == IPAD_NONE) return IPAD_RESUME;
    return corner;
}
