#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/key_tracker.h"
#include "gfx/canvas.h"
#include "library/library.h"
#include "player.h"
#include "ui/list_view.h"
#include "ui/theme.h"

enum {
    SONG_LIST_ROWS = 7,
    SONG_LIST_LABEL_CAPACITY = 96,
    SONG_LIST_SHOWN_MS = 5000
};

typedef struct SongList {
    const Library *library;
    Player *player;
    bool open;
    BrowseQuery source;
    int count;
    ListModel model;
    ListView view;
    uint32_t hide_at_ms;
    int rows_first;
    uint16_t tracks[SONG_LIST_ROWS];
    char labels[SONG_LIST_ROWS][SONG_LIST_LABEL_CAPACITY];
} SongList;

void song_list_init(SongList *list, const Library *library, Player *player, const Theme *theme);
bool song_list_handle_key(SongList *list, KeyEvent event, uint32_t now_ms);
void song_list_close(SongList *list);
void song_list_update(SongList *list, uint32_t now_ms);
void song_list_draw(const SongList *list, Canvas *canvas, Rect area, uint32_t now_ms);
