#include "song_list.h"

#include <stddef.h>

#include "hal/clock.h"
#include "ui/navigation.h"

enum {
    NO_ROWS = -1,
    SEARCH_LIMIT = 256
};

static int row_count(const void *context)
{
    const SongList *list = context;
    return list->count;
}

static bool row_cached(const SongList *list, int index)
{
    return list->rows_first != NO_ROWS && index >= list->rows_first &&
           index < list->rows_first + SONG_LIST_ROWS && index < list->count;
}

static const char *row_label(const void *context, int index)
{
    const SongList *list = context;
    return row_cached(list, index) ? list->labels[index - list->rows_first] : "";
}

static const char *row_detail(const void *context, int index)
{
    const SongList *list = context;
    return row_cached(list, index) && list->tracks[index - list->rows_first] == list->player->track
               ? "\xE2\x9C\x93"
               : NULL;
}

static bool track_at(const SongList *list, int position, uint16_t *track)
{
    BrowseItem item;
    if (!browse_item(list->library, list->source, (uint32_t)position, &item) ||
        item.kind != BROWSE_ITEM_TRACK) {
        return false;
    }
    *track = item.index;
    return true;
}

static void load_rows(SongList *list)
{
    if (list->rows_first == list->view.top) {
        return;
    }
    list->rows_first = list->view.top;
    for (int row = 0; row < SONG_LIST_ROWS && list->rows_first + row < list->count; row++) {
        LibraryTrack track;
        list->labels[row][0] = '\0';
        list->tracks[row] = LIBRARY_NONE;
        if (track_at(list, list->rows_first + row, &list->tracks[row]) &&
            library_read_track(list->library, list->tracks[row], &track)) {
            library_read_string(list->library, track.title, list->labels[row],
                                SONG_LIST_LABEL_CAPACITY);
        }
    }
}

static bool is_playing(const SongList *list, int position)
{
    uint16_t track = 0;
    return track_at(list, position, &track) && track == list->player->track;
}

static int playing_position(const SongList *list)
{
    int cursor = list->player->queue.cursor.position;
    if (is_playing(list, cursor)) {
        return cursor;
    }
    for (int position = 0; position < list->count && position < SEARCH_LIMIT; position++) {
        if (is_playing(list, position)) {
            return position;
        }
    }
    return 0;
}

static BrowseQuery source_of(const SongList *list, uint16_t album)
{
    BrowseQuery source = list->player->queue.plan.source;
    if (source.kind == BROWSE_PLAYLIST_TRACKS ||
        (source.kind == BROWSE_ALBUM_TRACKS && source.subject == album)) {
        return source;
    }
    return (BrowseQuery){.kind = BROWSE_ALBUM_TRACKS,
                         .group = LIBRARY_ARTISTS,
                         .subject = album,
                         .artist = LIBRARY_NONE};
}

static bool open_list(SongList *list, uint32_t now_ms)
{
    LibraryTrack track;
    if (!list->player->has_track ||
        !library_read_track(list->library, list->player->track, &track)) {
        return false;
    }
    list->source = source_of(list, track.album);
    list->count = (int)browse_count(list->library, list->source);
    list->rows_first = NO_ROWS;
    list->view.top = 0;
    list->view.selected = 0;
    list->open = list->count > 0;
    if (list->open) {
        list_view_select(&list->view, playing_position(list), now_ms);
    }
    return list->open;
}

static void play_selected(SongList *list)
{
    if (is_playing(list, list->view.selected)) {
        if (player_status(list->player).state != PLAYER_PLAYING) {
            player_toggle_pause(list->player);
        }
    } else {
        player_play_list(list->player, list->source, (uint32_t)list->view.selected,
                         hal_clock_microseconds());
    }
    song_list_close(list);
}

bool song_list_handle_key(SongList *list, KeyEvent event, uint32_t now_ms)
{
    Navigation navigation = navigation_from_key(event);
    bool turned =
        navigation.intent == NAVIGATION_PREVIOUS || navigation.intent == NAVIGATION_NEXT;
    if (!list->open && (!turned || !open_list(list, now_ms))) {
        return false;
    }
    list->hide_at_ms = now_ms + SONG_LIST_SHOWN_MS;
    if (turned) {
        int direction = navigation.intent == NAVIGATION_NEXT ? 1 : -1;
        list_view_move(&list->view, direction, false, now_ms);
        load_rows(list);
        return true;
    }
    if (navigation.intent == NAVIGATION_SELECT) {
        play_selected(list);
        return true;
    }
    song_list_close(list);
    return navigation.intent == NAVIGATION_BACK;
}

void song_list_close(SongList *list)
{
    list->open = false;
}

void song_list_update(SongList *list, uint32_t now_ms)
{
    if (list->open && (int32_t)(now_ms - list->hide_at_ms) >= 0) {
        song_list_close(list);
    }
}

void song_list_draw(const SongList *list, Canvas *canvas, Rect area, uint32_t now_ms)
{
    canvas_fill_rect(canvas, area, list->view.theme->colors.background);
    list_view_draw(&list->view, canvas, area, now_ms);
}

void song_list_init(SongList *list, const Library *library, Player *player, const Theme *theme)
{
    *list = (SongList){.library = library, .player = player, .rows_first = NO_ROWS};
    list->model = (ListModel){.context = list,
                              .count = row_count,
                              .label = row_label,
                              .detail = row_detail};
    list_view_init(&list->view, &list->model, theme, 0);
    list->view.visible_rows = SONG_LIST_ROWS;
}
