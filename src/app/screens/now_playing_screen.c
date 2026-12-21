#include "now_playing_screen.h"

#include <stddef.h>

#include "core/format.h"
#include "core/string_builder.h"
#include "gfx/image.h"
#include "settings/settings.h"
#include "ui/header.h"
#include "ui/icons.h"
#include "ui/label.h"
#include "ui/marquee.h"

enum {
    COVER_TOP = 30,
    COVER_GAP = 12,
    TITLE_TOP = 28,
    ARTIST_TOP = 50,
    ALBUM_TOP = 70,
    TEXT_LINE_HEIGHT = 22,
    FORMAT_TOP = 97,
    DETAIL_TOP = 116,
    MODES_TOP = 131,
    SMALL_LINE_HEIGHT = 16,
    CODEC_PADDING = 4,
    CODEC_GAP = 7,
    OUTLINE = 1,
    PROGRESS_TOP = 148,
    PROGRESS_HEIGHT = 3,
    TIMES_TOP = 153,
    TIME_CAPACITY = 16,
    BADGE_SIZE = 40,
    BADGE_ICON_SIZE = 18,
    STATUS_CAPACITY = 64,
    BITRATE_CAPACITY = 24,
    RATE_CAPACITY = 16,
    PORTRAIT_COVER_SIZE = 112,
    PORTRAIT_COVER_TOP = 28,
    PORTRAIT_TITLE_TOP = 146,
    PORTRAIT_ARTIST_TOP = 170,
    PORTRAIT_ALBUM_TOP = 192,
    PORTRAIT_FORMAT_TOP = 216,
    PORTRAIT_DETAIL_TOP = 236,
    PORTRAIT_MODES_TOP = 258,
    PORTRAIT_PROGRESS_TOP = 288,
    PORTRAIT_TIMES_TOP = 296,
    PORTRAIT_SONGS_TOP = 152,
    MODE_CONTROL = 4,
    SEEK_CONTROL = 5,
    CONTROL_COUNT = 6
};

static inline bool theme_is_portrait(const Theme *theme)
{
#if defined(ECHO_BOARD_NEO) || defined(ECHO_NEO_SIM)
    (void)theme;
    return true;
#else
    return theme->metrics.screen_height > theme->metrics.screen_width;
#endif
}

static void draw_outline(Canvas *canvas, Rect area, Color color);

static const char SEPARATOR[] = " \xC2\xB7 ";

static const char NOTHING_PLAYING[] = "Nothing playing";
static const char *const SHUFFLE_TEXT[SHUFFLE_MODE_COUNT] = {"", "Shuffle Songs", "Shuffle Albums"};
static const char *const REPEAT_TEXT[REPEAT_MODE_COUNT] = {"", "Repeat One", "Repeat All"};

const char *now_playing_codec_name(HalAudioCodec codec)
{
    switch (codec) {
    case HAL_AUDIO_CODEC_FLAC:
        return "FLAC";
    case HAL_AUDIO_CODEC_MP3:
        return "MP3";
    case HAL_AUDIO_CODEC_AAC:
        return "AAC";
    case HAL_AUDIO_CODEC_OPUS:
        return "OPUS";
    case HAL_AUDIO_CODEC_WAV:
        return "WAV";
    case HAL_AUDIO_CODEC_UNKNOWN:
        return "";
    }
    return "";
}

void now_playing_stream_text(HalAudioFormat format, char *buffer, size_t capacity)
{
    StringBuilder builder = string_builder_make(buffer, capacity);
    if (format.codec == HAL_AUDIO_CODEC_UNKNOWN || format.sample_rate == 0) {
        return;
    }
    if (format.bits_per_sample > 0) {
        string_builder_append_unsigned(&builder, format.bits_per_sample);
        string_builder_append(&builder, "-bit");
        string_builder_append(&builder, SEPARATOR);
    }
    char rate[RATE_CAPACITY];
    format_sample_rate(format.sample_rate, rate, sizeof rate);
    string_builder_append(&builder, rate);
}

void now_playing_detail_text(const PlayerStatus *status, char *buffer, size_t capacity)
{
    StringBuilder builder = string_builder_make(buffer, capacity);
    bool has_bitrate =
        status->format.codec != HAL_AUDIO_CODEC_UNKNOWN && status->format.bitrate_kbps > 0;
    if (has_bitrate) {
        char bitrate[BITRATE_CAPACITY];
        format_bitrate(status->format.bitrate_kbps, bitrate, sizeof bitrate);
        string_builder_append(&builder, bitrate);
    }
    if (status->place.total == 0) {
        return;
    }
    if (has_bitrate) {
        string_builder_append(&builder, SEPARATOR);
    }
    string_builder_append_unsigned(&builder, status->place.number);
    string_builder_append(&builder, " of ");
    string_builder_append_unsigned(&builder, status->place.total);
}

static NowPlayingCommand by_gesture(KeyGesture gesture, NowPlayingCommand press,
                                    NowPlayingCommand hold)
{
    switch (gesture) {
    case KEY_GESTURE_PRESS:
        return press;
    case KEY_GESTURE_LONG_PRESS:
        return hold;
    case KEY_GESTURE_REPEAT:
        return NOW_PLAYING_NONE;
    }
    return NOW_PLAYING_NONE;
}

uint32_t now_playing_scrub_target(uint32_t position_ms, uint32_t duration_ms, int32_t delta_ms)
{
    int64_t target = (int64_t)position_ms + delta_ms;
    if (target < 0) {
        return 0;
    }
    return target > duration_ms ? duration_ms : (uint32_t)target;
}

static NowPlayingCommand scrub_command_for(KeyEvent event)
{
    bool held = event.gesture != KEY_GESTURE_PRESS;
    switch (event.key) {
    case KEY_WHEEL_DOWN:
    case KEY_VOLUME_UP:
        return held ? NOW_PLAYING_SCRUB_FORWARD_FAST : NOW_PLAYING_SCRUB_FORWARD;
    case KEY_WHEEL_UP:
    case KEY_VOLUME_DOWN:
        return held ? NOW_PLAYING_SCRUB_BACK_FAST : NOW_PLAYING_SCRUB_BACK;
    case KEY_PLAY:
        return by_gesture(event.gesture, NOW_PLAYING_SCRUB_COMMIT, NOW_PLAYING_NONE);
    case KEY_BACK:
        return by_gesture(event.gesture, NOW_PLAYING_SCRUB_CANCEL, NOW_PLAYING_HOME);
    case KEY_MENU:
    case KEY_POWER:
        return NOW_PLAYING_NONE;
    }
    return NOW_PLAYING_NONE;
}

NowPlayingCommand now_playing_command_for(KeyEvent event, bool scrubbing)
{
    if (scrubbing) {
        return scrub_command_for(event);
    }
    switch (event.key) {
    case KEY_WHEEL_DOWN:
    case KEY_VOLUME_UP:
        return by_gesture(event.gesture, NOW_PLAYING_VOLUME_UP, NOW_PLAYING_NEXT);
    case KEY_WHEEL_UP:
    case KEY_VOLUME_DOWN:
        return by_gesture(event.gesture, NOW_PLAYING_VOLUME_DOWN, NOW_PLAYING_PREVIOUS);
    case KEY_PLAY:
        return by_gesture(event.gesture, NOW_PLAYING_TOGGLE_PAUSE, NOW_PLAYING_SCRUB_START);
    case KEY_BACK:
        return by_gesture(event.gesture, NOW_PLAYING_LEAVE, NOW_PLAYING_HOME);
    case KEY_MENU:
        return by_gesture(event.gesture, NOW_PLAYING_UP_NEXT, NOW_PLAYING_NONE);
    case KEY_POWER:
        return NOW_PLAYING_NONE;
    }
    return NOW_PLAYING_NONE;
}

int now_playing_progress_width(uint32_t position_ms, uint32_t duration_ms, int width)
{
    if (duration_ms == 0) {
        return 0;
    }
    if (position_ms >= duration_ms) {
        return width;
    }
    return (int)((uint64_t)position_ms * (uint64_t)width / duration_ms);
}

NowPlayingFeedback now_playing_feedback_for(NowPlayingCommand command, PlayerState after)
{
    switch (command) {
    case NOW_PLAYING_VOLUME_UP:
    case NOW_PLAYING_VOLUME_DOWN:
        return NOW_PLAYING_FEEDBACK_VOLUME;
    case NOW_PLAYING_NEXT:
        return NOW_PLAYING_FEEDBACK_NEXT;
    case NOW_PLAYING_PREVIOUS:
        return NOW_PLAYING_FEEDBACK_PREVIOUS;
    case NOW_PLAYING_TOGGLE_PAUSE:
        return after == PLAYER_PAUSED ? NOW_PLAYING_FEEDBACK_PAUSE : NOW_PLAYING_FEEDBACK_PLAY;
    default:
        return NOW_PLAYING_FEEDBACK_NONE;
    }
}

bool now_playing_feedback_visible(NowPlayingFeedback feedback, uint32_t started_ms, uint32_t now_ms)
{
    if (feedback == NOW_PLAYING_FEEDBACK_NONE) {
        return false;
    }
    uint32_t duration = feedback == NOW_PLAYING_FEEDBACK_VOLUME ? NOW_PLAYING_VOLUME_FEEDBACK_MS
                                                                : NOW_PLAYING_BADGE_MS;
    return now_ms - started_ms < duration;
}

int now_playing_volume_width(uint8_t volume, int width)
{
    uint8_t level = volume < SETTINGS_VOLUME_MAX ? volume : SETTINGS_VOLUME_MAX;
    return level * width / SETTINGS_VOLUME_MAX;
}

static void move_scrub(NowPlayingScreen *now_playing, int32_t delta_ms)
{
    now_playing->scrub_position_ms = now_playing_scrub_target(
        now_playing->scrub_position_ms, now_playing->status.duration_ms, delta_ms);
}

static void start_scrub(NowPlayingScreen *now_playing)
{
    now_playing->scrubbing = now_playing->status.has_track && now_playing->status.duration_ms > 0;
    now_playing->feedback = NOW_PLAYING_FEEDBACK_NONE;
    now_playing->volume_mode = false;
    now_playing->scrub_position_ms = now_playing->status.position_ms;
}

static void commit_scrub(NowPlayingScreen *now_playing)
{
    player_seek(now_playing->config.player, now_playing->scrub_position_ms);
    now_playing->scrubbing = false;
}

static ScreenAction run_scrub_command(NowPlayingScreen *now_playing, NowPlayingCommand command)
{
    switch (command) {
    case NOW_PLAYING_SCRUB_START:
        start_scrub(now_playing);
        break;
    case NOW_PLAYING_SCRUB_FORWARD:
        move_scrub(now_playing, NOW_PLAYING_SCRUB_STEP_MS);
        break;
    case NOW_PLAYING_SCRUB_FORWARD_FAST:
        move_scrub(now_playing, NOW_PLAYING_SCRUB_FAST_STEP_MS);
        break;
    case NOW_PLAYING_SCRUB_BACK:
        move_scrub(now_playing, -NOW_PLAYING_SCRUB_STEP_MS);
        break;
    case NOW_PLAYING_SCRUB_BACK_FAST:
        move_scrub(now_playing, -NOW_PLAYING_SCRUB_FAST_STEP_MS);
        break;
    case NOW_PLAYING_SCRUB_COMMIT:
        commit_scrub(now_playing);
        break;
    default:
        now_playing->scrubbing = false;
        break;
    }
    return screen_action_none();
}

static ScreenAction run_command(NowPlayingScreen *now_playing, NowPlayingCommand command)
{
    Player *player = now_playing->config.player;
    switch (command) {
    case NOW_PLAYING_TOGGLE_PAUSE:
        player_toggle_pause(player);
        break;
    case NOW_PLAYING_NEXT:
        player_skip(player, 1);
        break;
    case NOW_PLAYING_PREVIOUS:
        player_skip(player, -1);
        break;
    case NOW_PLAYING_VOLUME_UP:
        player_change_volume(player, 1);
        break;
    case NOW_PLAYING_VOLUME_DOWN:
        player_change_volume(player, -1);
        break;
    case NOW_PLAYING_LEAVE:
        return screen_action_pop();
    case NOW_PLAYING_UP_NEXT:
        return now_playing->config.up_next != NULL ? screen_action_push(now_playing->config.up_next)
                                                   : screen_action_none();
    case NOW_PLAYING_HOME:
        now_playing->scrubbing = false;
        return screen_action_pop_to_root();
    case NOW_PLAYING_SCRUB_START:
    case NOW_PLAYING_SCRUB_FORWARD:
    case NOW_PLAYING_SCRUB_FORWARD_FAST:
    case NOW_PLAYING_SCRUB_BACK:
    case NOW_PLAYING_SCRUB_BACK_FAST:
    case NOW_PLAYING_SCRUB_COMMIT:
    case NOW_PLAYING_SCRUB_CANCEL:
        return run_scrub_command(now_playing, command);
    case NOW_PLAYING_NONE:
        break;
    }
    return screen_action_none();
}

static void load_texts(NowPlayingScreen *now_playing, uint16_t track_index)
{
    const Library *library = now_playing->config.library;
    LibraryTrack track;
    LibraryAlbum album;
    LibraryGroup artist;
    now_playing->title[0] = '\0';
    now_playing->artist[0] = '\0';
    now_playing->album[0] = '\0';
    if (!library_read_track(library, track_index, &track)) {
        return;
    }
    library_read_string(library, track.title, now_playing->title, NOW_PLAYING_TEXT_CAPACITY);
    if (library_read_group(library, LIBRARY_ARTISTS, track.artist, &artist)) {
        library_read_string(library, artist.name, now_playing->artist, NOW_PLAYING_TEXT_CAPACITY);
    }
    now_playing->album_index = track.album;
    if (library_read_album(library, track.album, &album)) {
        library_read_string(library, album.title, now_playing->album, NOW_PLAYING_TEXT_CAPACITY);
    }
}

static void refresh(NowPlayingScreen *now_playing, uint32_t now_ms)
{
    now_playing->now_ms = now_ms;
    now_playing->status = player_status(now_playing->config.player);
    bool changed = !now_playing->has_text || now_playing->text_track != now_playing->status.track;
    if (now_playing->scrubbing && (!now_playing->status.has_track || changed)) {
        now_playing->scrubbing = false;
    }
    if (now_playing->status.has_track && changed) {
        load_texts(now_playing, now_playing->status.track);
        now_playing->has_text = true;
        now_playing->text_track = now_playing->status.track;
        now_playing->text_changed_ms = now_ms;
    }
}

static bool wheel_shows_songs(const NowPlayingScreen *now_playing)
{
    const Settings *settings = now_playing->config.settings;
    return settings != NULL && settings->now_playing_wheel == NOW_PLAYING_WHEEL_SONGS &&
           !now_playing->status.spoken;
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    NowPlayingScreen *now_playing = context;
    refresh(now_playing, now_ms);
    const Theme *theme = now_playing->config.theme;
    bool is_portrait = theme_is_portrait(theme);

    if (is_portrait && !now_playing->scrubbing && wheel_shows_songs(now_playing)) {
        bool handled = song_list_handle_key(&now_playing->songs, event, now_ms);
        if (handled) {
            refresh(now_playing, now_ms);
            return screen_action_none();
        }
    } else if (is_portrait && !now_playing->scrubbing) {
        bool controls_visible = now_playing->controls_active && (now_ms < now_playing->controls_active_until_ms);

        if (now_playing->volume_mode) {
            if (event.key == KEY_WHEEL_DOWN || event.key == KEY_VOLUME_UP) {
                player_change_volume(now_playing->config.player, 1);
                now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
                now_playing->feedback = NOW_PLAYING_FEEDBACK_VOLUME;
                now_playing->feedback_started_ms = now_ms;
                refresh(now_playing, now_ms);
                return screen_action_none();
            }
            if (event.key == KEY_WHEEL_UP || event.key == KEY_VOLUME_DOWN) {
                player_change_volume(now_playing->config.player, -1);
                now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
                now_playing->feedback = NOW_PLAYING_FEEDBACK_VOLUME;
                now_playing->feedback_started_ms = now_ms;
                refresh(now_playing, now_ms);
                return screen_action_none();
            }
            if (event.key == KEY_PLAY) {
                now_playing->volume_mode = false;
                now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
                refresh(now_playing, now_ms);
                return screen_action_none();
            }
            if (event.key == KEY_BACK) {
                now_playing->volume_mode = false;
                now_playing->controls_active = false;
                refresh(now_playing, now_ms);
                return screen_action_none();
            }
        }

        if (event.key == KEY_WHEEL_DOWN || event.key == KEY_VOLUME_UP) {
            if (!controls_visible) {
                now_playing->controls_active = true;
            } else {
                now_playing->selected_button = (uint8_t)((now_playing->selected_button + 1) % CONTROL_COUNT);
            }
            now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
            refresh(now_playing, now_ms);
            return screen_action_none();
        }
        if (event.key == KEY_WHEEL_UP || event.key == KEY_VOLUME_DOWN) {
            if (!controls_visible) {
                now_playing->controls_active = true;
            } else {
                now_playing->selected_button = (uint8_t)((now_playing->selected_button + CONTROL_COUNT - 1) % CONTROL_COUNT);
            }
            now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
            refresh(now_playing, now_ms);
            return screen_action_none();
        }

        if (event.key == KEY_PLAY) {
            if (event.gesture == KEY_GESTURE_LONG_PRESS) {
                start_scrub(now_playing);
                refresh(now_playing, now_ms);
                return screen_action_none();
            }
            if (controls_visible) {
                switch (now_playing->selected_button) {
                case 0:
                    player_skip(now_playing->config.player, -1);
                    now_playing->feedback = NOW_PLAYING_FEEDBACK_PREVIOUS;
                    now_playing->feedback_started_ms = now_ms;
                    break;
                case 1:
                    player_toggle_pause(now_playing->config.player);
                    break;
                case 2:
                    player_skip(now_playing->config.player, 1);
                    now_playing->feedback = NOW_PLAYING_FEEDBACK_NEXT;
                    now_playing->feedback_started_ms = now_ms;
                    break;
                case MODE_CONTROL: {
                    RepeatMode repeat = now_playing->status.repeat == REPEAT_ALL ? REPEAT_ONE
                        : now_playing->status.repeat == REPEAT_OFF &&
                          now_playing->status.shuffle != SHUFFLE_OFF ? REPEAT_ALL : REPEAT_OFF;
                    bool shuffle = now_playing->status.shuffle == SHUFFLE_OFF &&
                                   now_playing->status.repeat == REPEAT_OFF;
                    player_set_shuffle(now_playing->config.player,
                                       shuffle ? SHUFFLE_SONGS : SHUFFLE_OFF, now_ms);
                    player_set_repeat(now_playing->config.player, repeat);
                    break;
                }
                case SEEK_CONTROL:
                    start_scrub(now_playing);
                    break;
                case 3:
                    now_playing->volume_mode = true;
                    now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
                    now_playing->feedback = NOW_PLAYING_FEEDBACK_VOLUME;
                    now_playing->feedback_started_ms = now_ms;
                    break;
                default:
                    break;
                }
                now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
                refresh(now_playing, now_ms);
                return screen_action_none();
            } else {
                player_toggle_pause(now_playing->config.player);
                refresh(now_playing, now_ms);
                return screen_action_none();
            }
        }
    }

    NowPlayingCommand command = now_playing_command_for(event, now_playing->scrubbing);
    ScreenAction action = run_command(now_playing, command);
    if (command == NOW_PLAYING_SCRUB_COMMIT || command == NOW_PLAYING_SCRUB_CANCEL) {
        now_playing->controls_active_until_ms = now_ms + NOW_PLAYING_CONTROLS_MS;
    }
    refresh(now_playing, now_ms);
    NowPlayingFeedback feedback = now_playing_feedback_for(command, now_playing->status.state);
    if (feedback != NOW_PLAYING_FEEDBACK_NONE) {
        now_playing->feedback = feedback;
        now_playing->feedback_started_ms = now_ms;
    }
    return action;
}

static void enter(void *context, uint32_t now_ms)
{
    NowPlayingScreen *now_playing = context;
    now_playing->has_text = false;
    now_playing->scrubbing = false;
    now_playing->controls_active = false;
    now_playing->volume_mode = false;
    now_playing->controls_active_until_ms = 0;
    song_list_close(&now_playing->songs);
    now_playing->feedback = NOW_PLAYING_FEEDBACK_NONE;
    refresh(now_playing, now_ms);
}

static bool showing(const NowPlayingScreen *now_playing, NowPlayingFeedback feedback)
{
    return now_playing->feedback == feedback &&
           now_playing_feedback_visible(feedback, now_playing->feedback_started_ms,
                                        now_playing->now_ms);
}

static void update(void *context, uint32_t now_ms)
{
    NowPlayingScreen *now_playing = context;
    refresh(now_playing, now_ms);
    song_list_update(&now_playing->songs, now_ms);
    if ((now_playing->controls_active || now_playing->volume_mode) &&
        now_ms >= now_playing->controls_active_until_ms) {
        now_playing->controls_active = false;
        now_playing->volume_mode = false;
    }
    if (now_playing->config.covers != NULL && now_playing->status.has_track) {
        cover_cache_load_full(now_playing->config.covers, now_playing->album_index);
    }
}

static bool current_cover(const NowPlayingScreen *now_playing, Image *image)
{
    const CoverCache *covers = now_playing->config.covers;
    return covers != NULL && now_playing->has_text &&
           cover_cache_full(covers, now_playing->album_index, image) == COVER_LOADED;
}

static int text_left(const NowPlayingScreen *now_playing)
{
    Image ignored;
    int padding = now_playing->config.theme->metrics.padding;
    return current_cover(now_playing, &ignored) ? padding + COVER_FULL_SIZE + COVER_GAP : padding;
}

static Rect column_area(const NowPlayingScreen *now_playing, int top, int height)
{
    const Theme *theme = now_playing->config.theme;
    int left = text_left(now_playing);
    return (Rect){left, top, theme->metrics.screen_width - left - theme->metrics.padding, height};
}

static void draw_cover(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    bool is_portrait = theme_is_portrait(theme);
    int size = is_portrait ? (theme->ipod ? 184 : PORTRAIT_COVER_SIZE) : COVER_FULL_SIZE;
    int left = is_portrait ? (theme->metrics.screen_width - size) / 2
                           : theme->metrics.padding;
    int top = is_portrait ? PORTRAIT_COVER_TOP : COVER_TOP;
    Image cover;
    if (!current_cover(now_playing, &cover)) {
        if (is_portrait) {
            Rect box = {left, top, size, size};
            canvas_fill_rect(canvas, box, theme->colors.header_background);
            draw_outline(canvas, box, theme->colors.divider);
        }
        return;
    }
    image_draw_quad(
        canvas, cover,
        (Quad){left, size, top, size, top, size});
}

static Rect line_area(const Theme *theme, int top, int height)
{
    int padding = theme->metrics.padding;
    return (Rect){padding, top, theme->metrics.screen_width - 2 * padding, height};
}

static void draw_text_line(const NowPlayingScreen *now_playing, Canvas *canvas, Label label,
                           TextStyle style, bool center)
{
    int width = text_width(style.font, label.text);
    if (width <= label.area.width) {
        if (center) {
            label.area.x += (label.area.width - width) / 2;
            label.area.width = width;
        }
        label_draw(canvas, style, label);
        return;
    }
    MarqueeTiming timing = now_playing->config.theme->marquee;
    uint32_t elapsed = now_playing->now_ms - now_playing->text_changed_ms;
    int offset = marquee_offset(timing, width, label.area.width, elapsed);
    label_draw_scrolling(canvas, style, label, (Marquee){.offset = offset, .gap = timing.gap_px});
}

static void draw_track_text(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    bool is_portrait = theme_is_portrait(theme);
    TextStyle title = {.font = theme->fonts.title, .color = theme->colors.text};
    TextStyle artist = {.font = theme->fonts.body, .color = theme->colors.text_secondary};
    TextStyle album = {.font = theme->fonts.body, .color = theme->colors.text_tertiary};
    if (is_portrait && theme->ipod) {
        draw_text_line(now_playing, canvas,
                       (Label){line_area(theme, 214, TEXT_LINE_HEIGHT), now_playing->title},
                       title, true);
        draw_text_line(now_playing, canvas,
                       (Label){line_area(theme, 236, TEXT_LINE_HEIGHT), now_playing->artist},
                       artist, true);
        return;
    }
    if (is_portrait) {
        draw_text_line(
            now_playing, canvas,
            (Label){line_area(theme, PORTRAIT_TITLE_TOP, TEXT_LINE_HEIGHT), now_playing->title},
            title, true);
        draw_text_line(
            now_playing, canvas,
            (Label){line_area(theme, PORTRAIT_ARTIST_TOP, TEXT_LINE_HEIGHT), now_playing->artist},
            artist, true);
        draw_text_line(
            now_playing, canvas,
            (Label){line_area(theme, PORTRAIT_ALBUM_TOP, TEXT_LINE_HEIGHT), now_playing->album},
            album, true);
    } else {
        draw_text_line(
            now_playing, canvas,
            (Label){column_area(now_playing, TITLE_TOP, TEXT_LINE_HEIGHT), now_playing->title},
            title, false);
        draw_text_line(
            now_playing, canvas,
            (Label){column_area(now_playing, ARTIST_TOP, TEXT_LINE_HEIGHT), now_playing->artist},
            artist, false);
        draw_text_line(
            now_playing, canvas,
            (Label){column_area(now_playing, ALBUM_TOP, TEXT_LINE_HEIGHT), now_playing->album},
            album, false);
    }
}

static uint32_t shown_position(const NowPlayingScreen *now_playing)
{
    return now_playing->scrubbing ? now_playing->scrub_position_ms
                                  : now_playing->status.position_ms;
}

static void draw_progress(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    bool is_portrait = theme_is_portrait(theme);
    int top = is_portrait ? PORTRAIT_PROGRESS_TOP : PROGRESS_TOP;
    Rect bar = line_area(theme, top, theme->ipod ? 5 : PROGRESS_HEIGHT);
    bool focused = is_portrait && now_playing->controls_active &&
                   now_playing->now_ms < now_playing->controls_active_until_ms &&
                   now_playing->selected_button == SEEK_CONTROL;
    bool volume = !now_playing->scrubbing && !focused &&
                  (now_playing->volume_mode || showing(now_playing, NOW_PLAYING_FEEDBACK_VOLUME));
    int filled = volume ? now_playing_volume_width(now_playing->status.volume, bar.width)
                        : now_playing_progress_width(shown_position(now_playing),
                                                     now_playing->status.duration_ms, bar.width);
    Color fill =
        now_playing->scrubbing || volume ? theme->colors.selection_background : theme->colors.text;
    if (theme->ipod) fill = theme->colors.selection_background;
    if (focused || now_playing->scrubbing) {
        draw_outline(canvas, (Rect){bar.x - 3, bar.y - 3, bar.width + 6, bar.height + 6},
                     theme->colors.selection_background);
    }
    canvas_fill_rect(canvas, bar, theme->colors.divider);
    canvas_fill_rect(canvas, (Rect){bar.x, bar.y, filled, bar.height}, fill);
}

static void draw_right_aligned(Canvas *canvas, TextStyle style, Rect area, const char *text)
{
    int width = text_width(style.font, text);
    Rect right = {area.x + area.width - width, area.y, width, area.height};
    label_draw(canvas, style, (Label){.area = right, .text = text});
}

static void draw_times(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    uint32_t position_ms = shown_position(now_playing);
    uint32_t duration_ms = now_playing->status.duration_ms;
    uint32_t remaining_ms = duration_ms > position_ms ? duration_ms - position_ms : 0;
    char elapsed[TIME_CAPACITY];
    char remaining[TIME_CAPACITY] = "-";
    format_duration(position_ms, elapsed, sizeof elapsed);
    format_duration(remaining_ms, remaining + 1, sizeof remaining - 1);
    if (!now_playing->scrubbing &&
        !(theme_is_portrait(theme) && now_playing->controls_active &&
          now_playing->selected_button == SEEK_CONTROL) &&
        (now_playing->volume_mode || showing(now_playing, NOW_PLAYING_FEEDBACK_VOLUME))) {
        StringBuilder label = string_builder_make(elapsed, sizeof elapsed);
        string_builder_append(&label, "Volume");
        StringBuilder level = string_builder_make(remaining, sizeof remaining);
        string_builder_append_unsigned(&level, now_playing->status.volume);
    }
    bool is_portrait = theme_is_portrait(theme);
    int top = is_portrait ? PORTRAIT_TIMES_TOP : TIMES_TOP;
    Rect area = line_area(theme, top, SMALL_LINE_HEIGHT);
    TextStyle style = {.font = theme->fonts.small, .color = theme->colors.text_secondary};
    label_draw(canvas, style, (Label){.area = area, .text = elapsed});
    draw_right_aligned(canvas, style, area, remaining);
}

static void modes_text(const PlayerStatus *status, char *buffer, size_t capacity)
{
    StringBuilder builder = string_builder_make(buffer, capacity);
    string_builder_append(&builder, SHUFFLE_TEXT[status->shuffle]);
    if (status->shuffle != SHUFFLE_OFF && status->repeat != REPEAT_OFF) {
        string_builder_append(&builder, SEPARATOR);
    }
    string_builder_append(&builder, REPEAT_TEXT[status->repeat]);
}

static void draw_outline(Canvas *canvas, Rect area, Color color)
{
    canvas_fill_rect(canvas, (Rect){area.x, area.y, area.width, OUTLINE}, color);
    canvas_fill_rect(canvas, (Rect){area.x, area.y + area.height - OUTLINE, area.width, OUTLINE},
                     color);
    canvas_fill_rect(canvas, (Rect){area.x, area.y, OUTLINE, area.height}, color);
    canvas_fill_rect(canvas, (Rect){area.x + area.width - OUTLINE, area.y, OUTLINE, area.height},
                     color);
}

static void draw_format(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    if (theme->ipod) return;
    HalAudioFormat format = now_playing->status.format;
    const char *codec = now_playing_codec_name(format.codec);
    if (codec[0] == '\0') {
        return;
    }
    bool is_portrait = theme_is_portrait(theme);
    TextStyle style = {.font = theme->fonts.small, .color = theme->colors.text_secondary};
    Rect row = is_portrait ? line_area(theme, PORTRAIT_FORMAT_TOP, SMALL_LINE_HEIGHT)
                           : column_area(now_playing, FORMAT_TOP, SMALL_LINE_HEIGHT);
    int codec_width = text_width(style.font, codec) + 2 * CODEC_PADDING;
    char stream[STATUS_CAPACITY];
    now_playing_stream_text(format, stream, sizeof stream);

    int start_x = row.x;
    if (is_portrait) {
        int stream_width = stream[0] != '\0' ? CODEC_GAP + text_width(style.font, stream) : 0;
        int total_width = codec_width + stream_width;
        if (total_width < row.width) {
            start_x = row.x + (row.width - total_width) / 2;
        }
    }

    Rect badge = {start_x, row.y, codec_width, row.height};
    draw_outline(canvas, badge, theme->colors.text_secondary);
    Rect codec_text = label_centered_area(style.font, badge, codec);
    label_draw(canvas, style, (Label){.area = codec_text, .text = codec});
    if (stream[0] != '\0') {
        int stream_left = badge.x + badge.width + CODEC_GAP;
        Rect stream_area = {stream_left, row.y, row.x + row.width - stream_left, row.height};
        label_draw(canvas, style, (Label){.area = stream_area, .text = stream});
    }
}

static void draw_details(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    if (theme->ipod) {
        bool seeking = now_playing->scrubbing ||
            (now_playing->controls_active && now_playing->now_ms < now_playing->controls_active_until_ms &&
             now_playing->selected_button == SEEK_CONTROL);
        if (seeking) {
            TextStyle hint = {.font = theme->fonts.small, .color = theme->colors.text_secondary};
            const char *text = now_playing->scrubbing ? "Wheel: Seek | OK: Jump" : "OK: Seek track";
            Rect area = label_centered_area(hint.font, line_area(theme, 262, 18), text);
            label_draw(canvas, hint, (Label){area, text});
        }
        return;
    }
    bool is_portrait = theme_is_portrait(theme);
    TextStyle style = {.font = theme->fonts.small, .color = theme->colors.text_tertiary};
    char detail[STATUS_CAPACITY];
    now_playing_detail_text(&now_playing->status, detail, sizeof detail);
    if (is_portrait && now_playing->controls_active && !now_playing->scrubbing &&
        now_playing->now_ms < now_playing->controls_active_until_ms &&
        now_playing->selected_button == MODE_CONTROL) {
        StringBuilder b = string_builder_make(detail, sizeof detail);
        string_builder_append(&b, now_playing->status.repeat != REPEAT_OFF
            ? REPEAT_TEXT[now_playing->status.repeat]
            : now_playing->status.shuffle != SHUFFLE_OFF
                ? SHUFFLE_TEXT[now_playing->status.shuffle] : "Normal");
    }
    if (detail[0] != '\0') {
        Rect area = is_portrait ? line_area(theme, PORTRAIT_DETAIL_TOP, SMALL_LINE_HEIGHT)
                                : column_area(now_playing, DETAIL_TOP, SMALL_LINE_HEIGHT);
        if (is_portrait) {
            area = label_centered_area(style.font, area, detail);
        }
        label_draw(canvas, style, (Label){area, detail});
    }
    char modes[STATUS_CAPACITY];
    modes_text(&now_playing->status, modes, sizeof modes);
    if (now_playing->scrubbing) {
        StringBuilder seeking = string_builder_make(modes, sizeof modes);
        string_builder_append(&seeking, "Wheel: Seek | OK: Jump");
    }
    if (!now_playing->scrubbing && is_portrait && now_playing->controls_active &&
        now_playing->now_ms < now_playing->controls_active_until_ms &&
        now_playing->selected_button == SEEK_CONTROL) {
        StringBuilder hint = string_builder_make(modes, sizeof modes);
        string_builder_append(&hint, "OK: Seek track");
    }
    if (modes[0] != '\0') {
        Rect modes_area = is_portrait ? line_area(theme, PORTRAIT_MODES_TOP, SMALL_LINE_HEIGHT)
                                      : column_area(now_playing, MODES_TOP, SMALL_LINE_HEIGHT);
        if (is_portrait) {
            modes_area = label_centered_area(style.font, modes_area, modes);
        }
        label_draw(canvas, style, (Label){modes_area, modes});
    }
}

static void draw_badge_icon(Canvas *canvas, NowPlayingFeedback feedback, Rect area, Color color)
{
    switch (feedback) {
    case NOW_PLAYING_FEEDBACK_NEXT:
        icon_draw_next(canvas, area, color);
        return;
    case NOW_PLAYING_FEEDBACK_PREVIOUS:
        icon_draw_previous(canvas, area, color);
        return;
    case NOW_PLAYING_FEEDBACK_PAUSE:
        icon_draw_pause(canvas, area, color);
        return;
    case NOW_PLAYING_FEEDBACK_PLAY:
        icon_draw_play(canvas, area, color);
        return;
    default:
        return;
    }
}

static void draw_badge(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    Image cover;
    NowPlayingFeedback feedback = now_playing->feedback;
    if (feedback == NOW_PLAYING_FEEDBACK_VOLUME || !showing(now_playing, feedback)) {
        return;
    }
    const Theme *theme = now_playing->config.theme;
    bool is_portrait = theme_is_portrait(theme);
    if (!is_portrait && !current_cover(now_playing, &cover)) {
        return;
    }
    int cover_size = is_portrait ? (theme->ipod ? 184 : PORTRAIT_COVER_SIZE) : COVER_FULL_SIZE;
    int center_x = is_portrait ? theme->metrics.screen_width / 2
                               : theme->metrics.padding + cover_size / 2;
    int center_y = (is_portrait ? PORTRAIT_COVER_TOP : COVER_TOP) + cover_size / 2;
    Rect badge = {center_x - BADGE_SIZE / 2, center_y - BADGE_SIZE / 2, BADGE_SIZE, BADGE_SIZE};
    Rect icon = {center_x - BADGE_ICON_SIZE / 2, center_y - BADGE_ICON_SIZE / 2, BADGE_ICON_SIZE,
                 BADGE_ICON_SIZE};
    canvas_fill_rect(canvas, badge, theme->colors.background);
    draw_badge_icon(canvas, feedback, icon, theme->colors.text);
}

static void draw_nothing_playing(const Theme *theme, Canvas *canvas)
{
    TextStyle style = {.font = theme->fonts.body, .color = theme->colors.text_secondary};
    Rect content = theme_content_area(theme);
    Rect area = label_centered_area(style.font, content, NOTHING_PLAYING);
    label_draw(canvas, style, (Label){.area = area, .text = NOTHING_PLAYING});
}

static void draw_rounded_pill(Canvas *canvas, Rect r, Color fill, Color border, Color top_shine)
{
    static const int8_t PARTS[][5] = {
        {3, 0, -6, 0, 0}, {0, 3, 3, -6, 0}, {-3, 3, 3, -6, 0},
        {2, 1, -4, 1, 0}, {1, 2, -2, 1, 0}, {1, -3, -2, 1, 0}, {2, -2, -4, 1, 0},
        {2, 0, -4, 1, 2}, {1, 1, 1, 1, 2}, {-2, 1, 1, 1, 2},
        {2, -1, -4, 1, 1}, {1, -2, 1, 1, 1}, {-2, -2, 1, 1, 1},
        {0, 3, 1, -6, 1}, {-1, 3, 1, -6, 1},
    };
    Color colors[] = {fill, border, top_shine};
    for (unsigned i = 0; i < sizeof PARTS / sizeof PARTS[0]; i++) {
        const int8_t *part = PARTS[i];
        Rect area = {r.x + part[0] + (part[0] < 0 ? r.width : 0),
                     r.y + part[1] + (part[1] < 0 ? r.height : 0),
                     part[2] + (part[2] <= 0 ? r.width : 0),
                     part[3] + (part[3] <= 0 ? r.height : 0)};
        canvas_fill_rect(canvas, area, colors[(unsigned)part[4]]);
    }
}

static void draw_mode_icon(Canvas *canvas, int x, int y, int mode, Color color)
{
    static const uint16_t PIXELS[5][12] = {
    {0x0000u, 0x0000u, 0x0200u, 0x0400u, 0x0800u, 0x1FFFu, 0x0800u, 0x0400u, 0x0200u, 0x0000u, 0x0000u, 0x0000u},
    {0x0400u, 0x0800u, 0x1E0Fu, 0x0910u, 0x04A0u, 0x0240u, 0x0240u, 0x04A0u, 0x0910u, 0x1E0Fu, 0x0800u, 0x0400u},
    {0x0400u, 0x0800u, 0x1FFCu, 0x0802u, 0x0401u, 0x1201u, 0x1009u, 0x1004u, 0x0802u, 0x07FFu, 0x0002u, 0x0004u},
    {0x0400u, 0x0800u, 0x1FFCu, 0x0802u, 0x0441u, 0x1261u, 0x1049u, 0x1044u, 0x08E2u, 0x07FFu, 0x0002u, 0x0004u},
    {0x0430u, 0x0838u, 0x08BFu, 0x093Fu, 0x093Fu, 0x093Fu, 0x093Fu, 0x08BFu, 0x0838u, 0x0430u, 0x0000u, 0x0000u}
    };
    for (int row = 0; row < 12; row++) {
        for (int col = 0; col < 14; col++) {
            if ((PIXELS[mode][row] & (1u << col)) != 0)
                canvas_fill_rect(canvas, (Rect){x + col, y + row, 1, 1}, color);
        }
    }
}

static void draw_controls(const NowPlayingScreen *now_playing, Canvas *canvas)
{
    const Theme *theme = now_playing->config.theme;
    if (!theme_is_portrait(theme)) {
        return;
    }
    bool active = now_playing->controls_active && (now_playing->now_ms < now_playing->controls_active_until_ms);
    if (now_playing->scrubbing || (active && now_playing->selected_button == SEEK_CONTROL) ||
        (!active && !now_playing->volume_mode)) {
        return;
    }

    enum {
        BTN_TOP = 258,
        BTN_HEIGHT = 22,
        BTN_SMALL_W = 34,
        BTN_GAP = 10,
        BTN_START_X = 15,
        BTN_COUNT = 5
    };

    canvas_fill_rect(canvas, (Rect){0, BTN_TOP, theme->metrics.screen_width, BTN_HEIGHT},
                     theme->colors.background);
    int x = BTN_START_X;
    for (int i = 0; i < BTN_COUNT; i++) {
        int w = BTN_SMALL_W;
        int control = i;
        Rect btn = {x, BTN_TOP, w, BTN_HEIGHT};
        x += w + BTN_GAP;

        bool is_sel = (now_playing->selected_button == control);
        Color fill = is_sel ? theme->colors.selection_background : COLOR_RGB(24, 25, 31);
        Color border = is_sel ? theme->colors.selection_top : COLOR_RGB(42, 44, 52);
        Color shine = is_sel ? theme->colors.selection_shine : COLOR_RGB(58, 62, 74);
        Color icon_color = is_sel ? COLOR_RGB(255, 255, 255) : COLOR_RGB(175, 180, 192);

        draw_rounded_pill(canvas, btn, fill, border, shine);

        switch (control) {
        case MODE_CONTROL: {
            int mode = now_playing->status.repeat == REPEAT_ONE ? 3
                       : now_playing->status.repeat == REPEAT_ALL ? 2
                       : now_playing->status.shuffle != SHUFFLE_OFF ? 1 : 0;
            Color color = !is_sel && mode != 0 ? theme->colors.selection_background : icon_color;
            draw_mode_icon(canvas, btn.x + (btn.width - 14) / 2, btn.y + 5, mode, color);
            break;
        }
        case 0: {
            Rect icon_area = {btn.x + (btn.width - 12) / 2, btn.y + (btn.height - 10) / 2, 12, 10};
            icon_draw_previous(canvas, icon_area, icon_color);
            break;
        }
        case 1: {
            if (now_playing->status.state == PLAYER_PLAYING) {
                Rect icon_area = {btn.x + (btn.width - 10) / 2, btn.y + (btn.height - 10) / 2, 10, 10};
                icon_draw_pause(canvas, icon_area, icon_color);
            } else {
                Rect icon_area = {btn.x + (btn.width - 10) / 2, btn.y + (btn.height - 10) / 2, 10, 10};
                icon_draw_play(canvas, icon_area, icon_color);
            }
            break;
        }
        case 2: {
            Rect icon_area = {btn.x + (btn.width - 12) / 2, btn.y + (btn.height - 10) / 2, 12, 10};
            icon_draw_next(canvas, icon_area, icon_color);
            break;
        }
        case 3: {
            draw_mode_icon(canvas, btn.x + (btn.width - 13) / 2,
                           btn.y + (btn.height - 10) / 2, 4, icon_color);
            break;
        }
        }
    }
}

static void draw(void *context, Canvas *canvas)
{
    const NowPlayingScreen *now_playing = context;
    const Theme *theme = now_playing->config.theme;
    /* Keep the classic dark playback face local to this screen. Menus and
       the shared status bar retain the silver theme, and input is unchanged. */
    Theme playback_theme;
    NowPlayingScreen playback;
    if (theme->ipod) {
        playback_theme = *theme;
        playback_theme.colors.background = COLOR_RGB(16, 20, 27);
        playback_theme.colors.text = COLOR_RGB(255, 255, 255);
        playback_theme.colors.text_secondary = COLOR_RGB(193, 202, 214);
        playback_theme.colors.text_tertiary = COLOR_RGB(153, 166, 183);
        playback_theme.colors.divider = COLOR_RGB(75, 87, 104);
        playback = *now_playing;
        playback.config.theme = &playback_theme;
        now_playing = &playback;
        theme = &playback_theme;
    }
    canvas_fill_rect(canvas, theme_content_area(theme), theme->colors.background);
    header_draw(canvas, theme, now_playing->screen.title);
    if (!now_playing->status.has_track) {
        draw_nothing_playing(theme, canvas);
        return;
    }
    draw_cover(now_playing, canvas);
    draw_badge(now_playing, canvas);
    if (now_playing->songs.open) {
        int width = theme->metrics.screen_width;
        canvas_fill_rect(canvas, (Rect){0, PORTRAIT_COVER_TOP + PORTRAIT_COVER_SIZE, width,
                                        PORTRAIT_SONGS_TOP - PORTRAIT_COVER_TOP - PORTRAIT_COVER_SIZE},
                         theme->colors.background);
        song_list_draw(&now_playing->songs, canvas,
                       (Rect){0, PORTRAIT_SONGS_TOP, width,
                              theme->metrics.screen_height - PORTRAIT_SONGS_TOP},
                       now_playing->now_ms);
        return;
    }
    draw_track_text(now_playing, canvas);
    draw_progress(now_playing, canvas);
    draw_format(now_playing, canvas);
    draw_details(now_playing, canvas);
    draw_controls(now_playing, canvas);
    draw_times(now_playing, canvas);
}

Screen *now_playing_screen_init(NowPlayingScreen *now_playing, NowPlayingConfig config)
{
    now_playing->config = config;
    now_playing->has_text = false;
    now_playing->scrubbing = false;
    now_playing->scrub_position_ms = 0;
    now_playing->feedback = NOW_PLAYING_FEEDBACK_NONE;
    now_playing->feedback_started_ms = 0;
    now_playing->selected_button = 1;
    now_playing->controls_active = false;
    now_playing->volume_mode = false;
    now_playing->controls_active_until_ms = 0;
    now_playing->status = (PlayerStatus){.state = PLAYER_IDLE};
    song_list_init(&now_playing->songs, config.library, config.player, config.theme);
    now_playing->screen = (Screen){
        .title = "Now Playing",
        .context = now_playing,
        .hold_volume_keys = true,
        .enter = enter,
        .handle_key = handle_key,
        .update = update,
        .draw = draw,
    };
    return &now_playing->screen;
}
