#include "ui/menu_screen.h"

#include <stddef.h>

#include "ui/header.h"
#include "ui/list_navigation.h"

static bool is_shown(const MenuItem *item)
{
    return item->shown == NULL || item->shown(item->shown_context);
}

static int item_count(const void *context)
{
    const MenuScreen *menu = context;
    int count = 0;
    for (int index = 0; index < menu->config.item_count; index++) {
        count += is_shown(&menu->config.items[index]) ? 1 : 0;
    }
    return count;
}

static const MenuItem *shown_item(const MenuScreen *menu, int position)
{
    int remaining = position;
    for (int index = 0; index < menu->config.item_count; index++) {
        const MenuItem *item = &menu->config.items[index];
        if (!is_shown(item)) {
            continue;
        }
        if (remaining == 0) {
            return item;
        }
        remaining--;
    }
    return &menu->config.items[menu->config.item_count - 1];
}

static const char *item_label(const void *context, int index)
{
    return shown_item(context, index)->label;
}

static const char *item_value(const void *context, int index)
{
    const MenuItem *item = shown_item(context, index);
    return item->value != NULL ? item->value(item->context) : NULL;
}

static bool item_opens(const void *context, int index)
{
    return shown_item(context, index)->opens;
}

static ScreenAction select_item(void *context, int index)
{
    const MenuItem *item = shown_item(context, index);
    return item->select != NULL ? item->select(item->context) : screen_action_none();
}

static bool panel_shown(const MenuScreen *menu)
{
    const MenuPanel *panel = &menu->config.panel;
    return !menu->config.theme->ipod && panel->width > 0 &&
           (panel->shown == NULL || panel->shown(panel->shown_context));
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    MenuScreen *menu = context;
    ListSelection selection = {.select = select_item, .hold = NULL, .context = menu};
    return list_navigation_handle(&menu->list, event, now_ms, selection);
}

static void enter(void *context, uint32_t now_ms)
{
    MenuScreen *menu = context;
    menu->now_ms = now_ms;
    int count = item_count(menu);
    if (count > 0 && menu->list.selected >= count) {
        list_view_select(&menu->list, count - 1, now_ms);
    }
    list_view_restart_marquee(&menu->list, now_ms);
}

static void update(void *context, uint32_t now_ms)
{
    MenuScreen *menu = context;
    menu->now_ms = now_ms;
    const MenuPanel *panel = &menu->config.panel;
    const Theme *theme = menu->config.theme;
    int height = theme_content_area(theme).height;
    if (panel_shown(menu) && theme->metrics.screen_height > theme->metrics.screen_width) {
        height -= 180;
    }
    int rows = height / theme->metrics.row_height;
    if (rows != menu->list.visible_rows) {
        menu->list.visible_rows = rows;
        list_view_select(&menu->list, menu->list.selected, now_ms);
    }
    if (panel->width > 0 && panel->update != NULL &&
        (panel->shown == NULL || panel->shown(panel->shown_context))) {
        panel->update(panel->context, now_ms);
    }
}

static inline bool theme_is_portrait(const Theme *theme)
{
    return theme->metrics.screen_height > theme->metrics.screen_width;
}

static void draw(void *context, Canvas *canvas)
{
    const MenuScreen *menu = context;
    const Theme *theme = menu->config.theme;
    const MenuPanel *panel = &menu->config.panel;
    Rect content = theme_content_area(theme);
    header_draw(canvas, theme, menu->config.title);
    if (!panel_shown(menu) || panel->draw == NULL) {
        list_view_draw(&menu->list, canvas, content, menu->now_ms);
        return;
    }
    if (theme_is_portrait(theme)) {
        int panel_height = 180;
        Rect top = {content.x, content.y, content.width, panel_height};
        Rect list = {content.x, content.y + panel_height, content.width, content.height - panel_height};
        panel->draw(panel->context, canvas, top);
        list_view_draw(&menu->list, canvas, list, menu->now_ms);
    } else {
        Rect list = {content.x, content.y, content.width - panel->width, content.height};
        Rect side = {list.x + list.width, content.y, panel->width, content.height};
        list_view_draw(&menu->list, canvas, list, menu->now_ms);
        panel->draw(panel->context, canvas, side);
    }
}

Screen *menu_screen_init(MenuScreen *menu, MenuConfig config)
{
    *menu = (MenuScreen){.config = config};
    menu->model = (ListModel){.context = menu,
                              .count = item_count,
                              .label = item_label,
                              .detail = item_value,
                              .opens = item_opens};
    list_view_init(&menu->list, &menu->model, config.theme, 0);
    if (theme_is_portrait(config.theme) && config.panel.width > 0) {
        int panel_height = 180;
        int list_height = theme_content_area(config.theme).height - panel_height;
        menu->list.visible_rows = list_height / config.theme->metrics.row_height;
    }
    menu->screen = (Screen){
        .title = config.title,
        .context = menu,
        .enter = enter,
        .handle_key = handle_key,
        .update = update,
        .draw = draw,
    };
    return &menu->screen;
}

ScreenAction menu_open_screen(void *screen)
{
    return screen_action_push(screen);
}
