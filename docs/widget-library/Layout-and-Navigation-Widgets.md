
Structural widgets that arrange children, handle scrolling, and provide navigation patterns.

Material 3 navigation bars, rails, drawers, and sheets are covered in
[Material You Widgets](Material-You-Widgets.md).

## Container

```c
AromaNode *container = aroma_container_create(root, 0, 0, 800, 480);
aroma_node_set_layout_mode(container, AROMA_LAYOUT_MODE_FLEX);
aroma_node_set_flex_direction(container, AROMA_FLEX_COLUMN);
```

Containers are the primary structural widget. They support flexbox, grid, and scrolling.

```incense-demo layout
```

Grid mode arranges children into fixed cells (`cols`, `rows`, `gap`):

```incense
Container {
    x: 20 y: 200 width: 280 height: 200
    layout: grid cols: 2 rows: 2 gap: 8
    Label { text: "A" }
    Label { text: "B" }
    Label { text: "C" }
    Label { text: "D" }
}
```

## Scrollable Container

```c
aroma_container_set_scrollable(container, true);
aroma_container_set_scroll_direction(container, AROMA_SCROLL_VERTICAL);
```

Features:
- **Velocity tracking** for fling gestures
- **Overscroll bounce** with spring-back animation
- **Auto content sizing** based on children

```incense-demo scroll
```

## ListView

```c
AromaNode *list = aroma_ui_listview(root, 0, 0, 300, 400, on_item_select, NULL, font);
aroma_listview_add_item(list, "Item 1", "Secondary text", NULL);
aroma_listview_add_header(list, "Section");
aroma_listview_add_separator(list);
```

| Function | Purpose |
|---|---|
| `aroma_listview_add_item` | Add a normal row |
| `aroma_listview_add_item_with_icon` | Add row with icon |
| `aroma_listview_add_header` | Add section header |
| `aroma_listview_add_separator` | Add divider line |
| `aroma_listview_clear` | Remove all items |
| `aroma_listview_get_selected` | Get selected index |
| `aroma_listview_set_font` | Change item font |
| `aroma_listview_set_item_hidden` | Hide/show individual items (useful for filtering) |

ListView is built on a scrollable container. Item heights are calculated dynamically. Use `aroma_listview_set_item_hidden()` to hide items without removing them, then call `aroma_node_invalidate()` to trigger a redraw.

## Table

```c
AromaNode *table = aroma_table_create(parent, 0, 0, 600, 300, 3);
aroma_table_set_font(table, font);
aroma_table_set_header(table, 0, "Name");
aroma_table_set_header(table, 1, "Size");
aroma_table_set_header(table, 2, "Action");
int row = aroma_table_add_row(table);
aroma_table_set_cell_text(table, row, 0, "Snake");
aroma_table_set_cell_text(table, row, 1, "5.8 KB");
AromaNode *btn = aroma_ui_button(table, "Get", 0, 0, 100, 32,
                                 on_get, NULL, font);
aroma_table_set_cell_widget(table, row, 2, btn);
```

Tables render their own grid (headers, zebra rows, selection
highlight, dividers) and position embedded cell widgets. They live
inside a scroll container for long lists (`aroma_ui_table()` builds
that pair for you).

| Function | Purpose |
| --- | --- |
| `aroma_table_add_row` | Append a row, returns its index |
| `aroma_table_clear_rows(table, destroy_widgets)` | Remove all rows (optionally freeing cell widgets) for rebuilds |
| `aroma_table_set_cell_text` | Set a text cell (63 chars max) |
| `aroma_table_set_cell_widget` | Embed a button/icon/progress widget in a cell |
| `aroma_table_set_header` | Set a column header label |
| `aroma_table_set_header_visible` | Hide the header band (e.g. app lists) |
| `aroma_table_set_col_width` | Size a column in pixels |
| `aroma_table_set_row_height` | Row height in pixels (default 40) |
| `aroma_table_set_selected_row` / `aroma_table_get_selected_row` | Control/read selection (`-1` = none) |
| `aroma_table_get_row_count` | Current row count |
| `aroma_table_set_callback` | Row-tap callback with the row index |
| `aroma_table_set_font` | Text font (required - nothing draws without it) |
| `aroma_table_destroy` | Free rows, cell widgets and the table |

## Tabs

```c
const char *labels[] = { "Home", "Settings" };
AromaNode *tabs = aroma_ui_tabs(root, 0, 0, 800, 48, labels, 2, NULL, NULL, font);
aroma_tabs_set_content(tabs, 0, home_content, 1);
```

Supports animated transitions (`AROMA_ANIM_SLIDE_X`, `AROMA_ANIM_FADE`).

## Sidebar

```c
const char *items[] = { "Home", "Search", "Settings" };
AromaNode *sidebar = aroma_ui_sidebar(root, 0, 0, 280, 480, items, 3, NULL, NULL, font);
aroma_sidebar_set_icon(sidebar, 0, AROMA_ICON_HOME, icon_font);
aroma_sidebar_set_content(sidebar, 0, home_content, 1);
```

Responsive: retracts to icon-only mode below a breakpoint.

## Menu

```c
AromaNode *menu = aroma_menu_create(root, x, y);
aroma_menu_add_item(menu, "Edit", on_edit, NULL);
aroma_menu_add_item(menu, "Delete", on_delete, NULL);
aroma_menu_setup_events(menu, NULL, NULL);
aroma_menu_show(menu);
```

Floating context menu with click-away dismiss. In markup it opens on
long-press within its parent and takes an optional `visible` prop:

```incense
Menu {
    x: 20 y: 260
    MenuItem { text: "Reply" }
    MenuItem { text: "Copy" }
    MenuItem { text: "Delete" }
}
```

```incense-demo menu
```

## System Back Button

The hardware/software system back button (Android back key / gesture, `ESC` on desktop/web) is exposed as `EVENT_TYPE_BACK_PRESS` plus a one-shot callback:

```c
static bool on_back(void *ud) {
    (void)ud;
    if (detail_is_open()) { show_list(); return true; }
    return false; // navigation root: let Android exit
}
aroma_ui_set_back_callback(on_back, NULL);
```

Backends invoke `aroma_ui_handle_back_press()` for you. It dispatches `EVENT_TYPE_BACK_PRESS` to the event root first, then runs the callback if unconsumed. Return `true` to stay in the app. Call `aroma_ui_handle_back_press()` yourself from a custom on-screen back button to reuse the same path. See [Android Back Button](../backend-abstraction-layer/android/Back-Button.md).

## Live Demonstration

```incense-demo tabs
```

```incense-demo list
```

## Next Steps

- Learn [Input & Controls](Input-and-Control-Widgets.md) for interactive elements.
- Explore the [Map Widget](Map-Widget.md) for geographic data.
- Try [Incense](Incense-Sandbox.md) for declarative UI.
