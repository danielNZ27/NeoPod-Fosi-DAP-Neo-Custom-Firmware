#include "lock_screen.h"

#include <stddef.h>

#include "ui/header.h"
#include "ui/label.h"

enum {
    LOCK_COVER_SIZE = 150,
    LOCK_COVER_TOP = 34,
    LOCK_TITLE_TOP = 192,
    LOCK_LINE = 22
};

void wheel_lock_begin(WheelLock *lock, uint32_t now_ms)
{
    *lock = (WheelLock){.active = true, .last_scroll_ms = now_ms};
}

void wheel_lock_update(WheelLock *lock, uint32_t now_ms)
{
    if (lock->active && now_ms - lock->last_scroll_ms >= WHEEL_UNLOCK_IDLE_MS) {
        lock->steps = 0;
    }
}

bool wheel_lock_key(WheelLock *lock, KeyEvent event, uint32_t now_ms)
{
    wheel_lock_update(lock, now_ms);
    if (!lock->active || event.gesture != KEY_GESTURE_PRESS ||
        (event.key != KEY_WHEEL_UP && event.key != KEY_WHEEL_DOWN)) {
        return false;
    }
    lock->last_scroll_ms = now_ms;
    lock->steps++;
    if (lock->steps < WHEEL_UNLOCK_STEPS) return false;
    lock->active = false;
    return true;
}

static void centered(Canvas *canvas, TextStyle style, int y, int width, const char *text)
{
    int inset = 10;
    Rect area = {inset, y, width - 2 * inset, 20};
    if (text_width(style.font, text) < area.width) {
        area = label_centered_area(style.font, area, text);
    }
    label_draw(canvas, style, (Label){.area = area, .text = text});
}

static void draw_padlock(Canvas *canvas, const Theme *theme, int cx, int top, Color color)
{
    canvas_fill_rect(canvas, (Rect){cx - 17, top, 34, 7}, color);
    canvas_fill_rect(canvas, (Rect){cx - 20, top + 7, 7, 25}, color);
    canvas_fill_rect(canvas, (Rect){cx + 13, top + 7, 7, 25}, color);
    canvas_fill_rect(canvas, (Rect){cx - 27, top + 27, 54, 42}, color);
    canvas_fill_rect(canvas, (Rect){cx - 3, top + 40, 6, 15}, theme->colors.background);
}

static void draw_track(const LockTrack *track, Canvas *canvas, const Theme *theme, int width)
{
    TextStyle title = {.font = theme->fonts.title, .color = theme->colors.text};
    TextStyle artist = {.font = theme->fonts.body, .color = theme->colors.text_secondary};
    centered(canvas, title, LOCK_TITLE_TOP, width, track->title);
    centered(canvas, artist, LOCK_TITLE_TOP + LOCK_LINE, width, track->artist);
    centered(canvas, artist, LOCK_TITLE_TOP + 2 * LOCK_LINE, width, track->album);
}

void wheel_lock_draw(const WheelLock *lock, const LockTrack *track, Canvas *canvas,
                     const Theme *theme)
{
    int width = theme->metrics.screen_width;
    int height = theme->metrics.screen_height;
    int left = (width - LOCK_COVER_SIZE) / 2;
    canvas_fill_rect(canvas, (Rect){0, 0, width, height}, theme->colors.background);
    header_draw(canvas, theme, "Locked");
    if (track != NULL && track->cover != NULL) {
        image_draw_quad(canvas, *track->cover,
                        (Quad){left, LOCK_COVER_SIZE, LOCK_COVER_TOP, LOCK_COVER_SIZE,
                               LOCK_COVER_TOP, LOCK_COVER_SIZE});
    } else {
        draw_padlock(canvas, theme, width / 2, LOCK_COVER_TOP + 40,
                     lock->steps > 0 ? theme->colors.selection_background
                                     : theme->colors.text_secondary);
    }
    if (track != NULL) {
        draw_track(track, canvas, theme, width);
    }
    Rect bar = {30, height - 48, width - 60, 8};
    canvas_fill_rect(canvas, bar, theme->colors.divider);
    bar.width = bar.width * lock->steps / WHEEL_UNLOCK_STEPS;
    canvas_fill_rect(canvas, bar, theme->colors.selection_background);
    TextStyle hint = {.font = theme->fonts.small, .color = theme->colors.text_secondary};
    centered(canvas, hint, height - 34, width, "Scroll to unlock");
}
