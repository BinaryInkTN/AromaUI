Material You (Material 3) styling is built into AromaUI's existing widget
library rather than maintained as a parallel widget set. Older widgets now
carry the Material behaviors directly: buttons include a FAB mode, textboxes
support filled and outlined variants, sliders support range mode, progress
bars support a circular mode, segmented controls cover single and multi
selection, and tooltips support rich anchored content. The remaining
Material patterns (app bars, navigation surfaces, sheets, search, and
pull-to-refresh) live alongside them in the same library. Widgets are
theme-aware, animated, and available from C and Incense.

Include the widgets through the normal umbrella header (or individual headers
under `<widgets/aroma_<widget>.h>`):

```c
#include <aroma.h>          /* everything */
#include <aroma_widgets.h>  /* widget library */
```

The old M3-specific header names (`aroma_fab.h`, `aroma_text_field.h`,
`aroma_segmented_button.h`, `aroma_range_slider.h`,
`aroma_circular_progress.h`, and `aroma_rich_tooltip.h`) remain as thin
inline compatibility wrappers over the canonical widgets. New code should
use `aroma_button`, `aroma_textbox`, `aroma_segmented`, `aroma_slider`,
`aroma_progressbar`, and `aroma_tooltip` directly.

Every widget pulls its default colors from the active `AromaTheme`, including
per-subtree theme overrides. Sizes are dp on Android and logical pixels on
desktop/web, like the rest of AromaUI. Explicit color setters are available
for the cases where an app intentionally leaves the theme.

## Common behavior

Interactive widgets need their event handlers installed once:

```c
aroma_navigation_bar_setup_events(bar, on_redraw, user_data);
```

`on_redraw` is optional. It is invoked when the widget needs the host to
present another frame (hover, press, selection, drawer/sheet animation).
When it is `NULL`, the widget still calls `aroma_node_invalidate()`; a normal
AromaUI render loop will present the frame on its next pass.

Pointer actions fire on **release**, while pressed/hovered state starts on
press. This matches Material's interaction model and prevents accidental
actions when a drag leaves the widget. Animation timers are driven by
`aroma_ui_process_events()` and stop automatically when a widget settles or
is destroyed.

On Android, `aroma_textbox_setup_events_ex()` and
`aroma_search_view_setup_events()` also subscribe to the platform IME's
committed UTF-8 text (`AROMA_TEXT_INPUT_EVENT`), so soft-keyboard input,
backspace, and the Done action reach the widget without extra Java or JNI
code. Set up events once and focus normally.

| Pointer behavior | Result |
| --- | --- |
| Press inside | State layer grows, pressed feedback |
| Release inside | Selection/click callback fires |
| Release outside | Action cancels, pressed state clears |
| Hover | M3 hover state layer, where supported |

## Motion and performance

The suite uses short, interruptible transitions rather than hard state
changes:

- Hover and press state layers fade in and out, and release fades them back
  to the resting color.
- Navigation indicators slide between destinations while their icons and
  labels cross-fade; drawers and sheets use the same eased reveal.
- FAB elevation, textbox focus/label, search elevation, range-slider
  thumbs, sheet/tooltip action layers, and badge count changes animate on
  the same frame clock.
- Transitions are frame-rate independent and settle exactly on their target.
  A widget's timer is cancelled as soon as it settles.

Long scrolling galleries are handled cooperatively with the container
system. The scroll container already clips and culls its children; the M3
draw callbacks also exit early if their node is outside every clipping
ancestor. Tickers for animated widgets that scroll out of view are paused
and re-armed by the next draw when the widget becomes visible again, so an
offscreen indeterminate spinner does not keep waking the CPU at 60 Hz.
Finally, text ellipsizing uses a binary search over valid UTF-8 prefixes
instead of measuring every prefix, which reduces per-frame text work for
long labels and card copy.

## Floating action button (button FAB mode)

Floating action buttons are the compact FAB mode of the regular
`AromaButton` widget:

```c
AromaNode *fab = aroma_button_create_fab(root, 24, 500,
                                         AROMA_BUTTON_FAB_REGULAR,
                                         AROMA_BUTTON_FAB_PRIMARY);
aroma_button_set_icon(fab, AROMA_ICON_ADD, icon_font);
aroma_button_set_label(fab, "Compose");
aroma_button_set_fab_on_click(fab, on_compose, app);
aroma_button_setup_events(fab, NULL, NULL);
```

| Property | Values | Default |
| --- | --- | --- |
| Size | `AROMA_BUTTON_FAB_SMALL` 40dp, `AROMA_BUTTON_FAB_REGULAR` 56dp, `AROMA_BUTTON_FAB_LARGE` 96dp | regular |
| Variant | `AROMA_BUTTON_FAB_PRIMARY`, `AROMA_BUTTON_FAB_TONAL`, `AROMA_BUTTON_FAB_SURFACE` | primary |
| Content | Icon, optional label, optional font | icon only |
| State | `aroma_button_set_disabled()` | enabled |

A labeled FAB expands horizontally: 16dp padding, 24dp icon, 8dp gap,
label, 16dp trailing padding, with an 80dp minimum width. The large FAB
uses a 36dp icon. `aroma_button_set_fab_size()` and
`aroma_button_set_fab_variant()` update the mode, and
`aroma_button_set_fab_colors()` overrides the background and foreground for
branded actions. Icons, labels, fonts, events, and destruction use the
shared button APIs. The old `aroma_fab_*` names are compatibility wrappers.

```aroma
FAB {
    x: 24
    y: 500
    icon: "add"
    label: "Compose"
    size: regular
    variant: primary
    on_click: "compose"
}
```

Incense keys: `size: small|regular|large`,
`variant: primary|tonal|surface`, `icon`, `label`, `disabled`, `color`,
`text_color`, `on_click`.

## Badge

```c
AromaNode *badge = aroma_badge_create(root, 240, 18, 12);
aroma_badge_set_max(badge, 99);       /* 12, but "99+" above the cap */
aroma_badge_set_dot(badge, false);    /* true = small unlabeled dot */
```

Badges are independent widgets, so position one over the icon it annotates.
Numeric badges are 16dp high with 8dp horizontal padding; the dot is 6dp.
`aroma_badge_set_count()` and `aroma_badge_set_max()` update the label
immediately. Use the navigation widgets' built-in `set_badge` /
`set_badge_dot` helpers when the badge belongs to a navigation item.

```aroma
Badge { x: 24 y: 16 count: 12 max_count: 99 }
Badge { x: 24 y: 48 dot: 1 }
```

Incense keys: `count` (or `value`), `max_count`, `dot`, `color`,
`text_color`.

## Top app bar

```c
AromaNode *bar = aroma_top_app_bar_create(root, 0, 0, width, 64,
                                          "Inbox", AROMA_TOP_APP_BAR_SMALL);
aroma_top_app_bar_set_leading_icon(bar, "menu", icon_font);
aroma_top_app_bar_set_on_leading_click(bar, on_open_drawer, app);
aroma_top_app_bar_add_action(bar, "search", icon_font, on_search, app);
aroma_top_app_bar_add_action(bar, "more_vert", icon_font, on_more, app);
aroma_top_app_bar_setup_events(bar, NULL, NULL);
```

| Variant | Expanded height | Behavior |
| --- | --- | --- |
| `AROMA_TOP_APP_BAR_SMALL` | 64dp | Inline title |
| `AROMA_TOP_APP_BAR_CENTER` | 64dp | Centered title |
| `AROMA_TOP_APP_BAR_MEDIUM` | 112dp | Two-line title, collapses to 64dp |
| `AROMA_TOP_APP_BAR_LARGE` | 152dp | Large title, collapses to 64dp |

Pass the scroll offset and range to collapse medium/large bars:

```c
aroma_top_app_bar_set_scroll(bar, scroll_y, max_scroll);
```

Negative offsets clamp to zero; a zero/negative range leaves the bar
expanded. Up to four 48dp actions fit on the right. Leading and action
targets use the standard 48dp minimum touch target and fire on release.
`aroma_top_app_bar_clear_actions()` removes all actions.

```aroma
TopAppBar {
    x: 0
    y: 0
    width: 360
    height: 64
    title: "Inbox"
    subtitle: "3 unread"
    icon: "menu"
    variant: center
    on_click: "open_drawer"
}
```

Incense keys: `title`, `subtitle`, `variant:
small|center|medium|large`, `icon` (leading), `color`, `text_color`,
`on_click` (leading action). Add actions from C with
`aroma_top_app_bar_add_action()`.

## Navigation bar

A bottom navigation bar for three to five destinations:

```c
const char *labels[] = {"Home", "Search", "Library", "Profile"};
AromaNode *nav = aroma_navigation_bar_create(root, 0, height - 80,
                                             width, 80, labels, 4);
aroma_navigation_bar_set_icon(nav, 0, "home", icon_font);
aroma_navigation_bar_set_icon(nav, 1, "search", icon_font);
aroma_navigation_bar_set_badge(nav, 1, 3);
aroma_navigation_bar_set_badge_dot(nav, 3, true);
aroma_navigation_bar_set_selected(nav, 0);
aroma_navigation_bar_set_on_select(nav, on_nav_select, app);
aroma_navigation_bar_setup_events(nav, NULL, NULL);
```

- Maximum five items (`AROMA_NAVIGATION_BAR_MAX`).
- 80dp tall, 64x32dp active pill, 24dp icon, 12sp label.
- Labels and icons are independent; set icons after creation.
- Selection callback signature is
  `void (*)(AromaNode *node, int index, void *user_data)`.
- Programmatic selection is animated; tapping the already-selected item
  keeps the selection and still reports the tap.

```aroma
NavigationBar {
    x: 0
    y: 720
    width: 360
    height: 80
    selected: 0
    on_select: "nav_select"
    Item { text: "Home" icon: "home" }
    Item { text: "Search" icon: "search" badge: 3 }
    Item { text: "Library" icon: "book" }
    Item { text: "Profile" icon: "person" }
}
```

Incense keys: `selected`, `on_select`, `Item { text icon badge }`.

## Navigation rail

A vertical, tablet/desktop navigation surface:

```c
AromaNode *rail = aroma_navigation_rail_create(root, 0, 0, 80, height,
                                               labels, 4);
aroma_navigation_rail_set_icon(rail, 0, "home", icon_font);
aroma_navigation_rail_set_menu_icon(rail, "menu", icon_font);
aroma_navigation_rail_set_on_menu_click(rail, on_open_drawer, app);
aroma_navigation_rail_set_expanded(rail, true);  /* 80dp -> 256dp */
aroma_navigation_rail_set_on_select(rail, on_nav_select, app);
aroma_navigation_rail_setup_events(rail, NULL, NULL);
```

- Maximum seven items (`AROMA_NAVIGATION_RAIL_MAX`).
- 80dp collapsed, 256dp expanded; 64dp item rhythm (56dp expanded).
- Expanded items show a 56dp-high active indicator and a text label.
- The optional menu button sits above the items and has its own callback.
- Item badges use `set_badge` or `set_badge_dot`.

```aroma
NavigationRail {
    x: 0
    y: 64
    width: 80
    height: 656
    selected: 1
    menu_icon: "menu"
    expanded: 0
    on_click: "open_drawer"
    on_select: "nav_select"
    Item { text: "Home" icon: "home" }
    Item { text: "Search" icon: "search" badge: 2 }
    Item { text: "Settings" icon: "settings" }
}
```

Incense keys: `selected`, `menu_icon`, `expanded`, `on_click` (menu),
`on_select`, `Item { text icon badge }`.

## Navigation drawer

```c
AromaNode *drawer = aroma_navigation_drawer_create(
    root, 0, 0, 360, height, AROMA_NAVIGATION_DRAWER_MODAL, labels, 4);
aroma_navigation_drawer_set_header(drawer, "Mail", "user@example.com");
aroma_navigation_drawer_set_icon(drawer, 0, "inbox", icon_font);
aroma_navigation_drawer_set_selected(drawer, 0);
aroma_navigation_drawer_set_on_select(drawer, on_nav_select, app);
aroma_navigation_drawer_set_on_dismiss(drawer, on_drawer_closed, app);
aroma_navigation_drawer_setup_events(drawer, NULL, NULL);
aroma_navigation_drawer_show(drawer);
```

| Variant | Behavior |
| --- | --- |
| `AROMA_NAVIGATION_DRAWER_STANDARD` | Always visible; no scrim |
| `AROMA_NAVIGATION_DRAWER_MODAL` | Hidden until shown; scrim, tap-outside and back dismiss |

- Maximum twelve items (`AROMA_NAVIGATION_DRAWER_MAX`).
- 360dp default width, 56dp items, 96dp header when title/subtitle are set.
- Modal drawers animate in from the left over 220ms and expose
  `aroma_navigation_drawer_is_open()` / `aroma_navigation_drawer_hide()`.
- `on_dismiss` fires after the close animation when a modal drawer is
  dismissed by the scrim or back gesture, not when a destination is chosen.

```aroma
NavigationDrawer {
    x: 0
    y: 0
    width: 360
    height: 800
    variant: modal
    open: 0
    title: "Mail"
    subtitle: "user@example.com"
    selected: 0
    on_select: "nav_select"
    on_dismiss: "drawer_closed"
    Item { text: "Inbox" icon: "inbox" }
    Item { text: "Drafts" icon: "drafts" }
    Item { text: "Sent" icon: "send" }
}
```

Incense keys: `variant: standard|modal`, `open`, `title` (or `header`),
`subtitle`, `selected`, `on_select`, `on_dismiss`,
`Item { text icon }`.

## Bottom sheet

```c
AromaNode *sheet = aroma_bottom_sheet_create(root, 320,
                                             AROMA_BOTTOM_SHEET_MODAL);
aroma_bottom_sheet_set_title(sheet, "Share");
aroma_bottom_sheet_set_message(sheet, "Choose how to share this item.");
aroma_bottom_sheet_add_action(sheet, "Copy", on_copy, app);
aroma_bottom_sheet_add_action(sheet, "Save", on_save, app);
AromaNode *content = aroma_bottom_sheet_get_content_area(sheet);
aroma_ui_label(content, "Recent people", 16, 16, /* ... */);
aroma_bottom_sheet_set_dismiss_on_scrim(sheet, true);
aroma_bottom_sheet_set_on_dismiss(sheet, on_sheet_closed, app);
aroma_bottom_sheet_setup_events(sheet, NULL, NULL);
aroma_bottom_sheet_show(sheet);
```

- Sheets open and close with a critically damped spring that can be
  reversed mid-flight, and only the top corners are rounded (28dp).
  Modal sheets fade a scrim in sync with the sheet's progress.
- Default height is 320dp. A drag handle is drawn when `draggable` is
  enabled; it widens and darkens while dragging or pressing to drag.
- With `draggable` enabled, dragging anywhere on the sheet surface moves
  it, except on actions and scrollable content that has overflow. Release
  past halfway (or fling faster than 125dp/s in the closing direction)
  dismisses; releasing before halfway settles back open.
- Up to three text actions fit on the trailing row; the last action is
  styled as primary (`aroma_bottom_sheet_add_action()` returns false when
  full). Actions animate hover and press states.
- Child widgets created inside the content area are clipped to it.
- For modal sheets, a clean tap on the scrim dismisses when
  `dismiss_on_scrim` is enabled; dragging the scrim does not.
- Dismissing via scrim, drag, back, or Escape calls `on_dismiss` after
  the close animation completes. Activating an action closes the sheet
  without calling `on_dismiss`, and programmatic `hide()` does not notify.

```aroma
BottomSheet {
    height: 320
    variant: modal
    open: 1
    title: "Share"
    message: "Choose how to share this item."
    draggable: 1
    dismiss_on_scrim: 1
    on_dismiss: "sheet_closed"
    Action { text: "Copy" on_click: "copy" }
    Action { text: "Save" on_click: "save" }
    Label { text: "Recent people" x: 16 y: 120 }
}
```

Incense keys: `height`, `variant: standard|modal`, `open`, `title`,
`message`, `draggable`, `dismiss_on_scrim`, `on_dismiss`,
`Action { text|label on_click }`, plus regular child widgets for content.

## Segmented control

`aroma_segmented` is the single segmented widget, covering both single- and
multi-select modes:

```c
const char *labels[] = {"Day", "Week", "Month"};
AromaNode *segments = aroma_segmented_create_ex(
    root, 24, 120, 312, 40, labels, 3, false);
aroma_segmented_set_icon(segments, 0, "calendar_today", icon_font);
aroma_segmented_set_item_selected(segments, 1, true); /* false = no callback */
aroma_segmented_set_on_change(segments, on_range_change, app);
aroma_segmented_setup_events(segments, NULL, NULL);
```

- Up to eight segments (`AROMA_SEGMENTED_MAX`), 40dp default height.
- Single-select starts on segment 0; multi-select starts with none selected.
- The selected segment uses the M3 secondary-container fill; optional leading
  icons are 18dp and labels are 14sp.
- In multi-select mode, tapping toggles independently and the callback
  reports the tapped index.
- `aroma_segmented_is_item_selected()` reads a specific segment;
  `aroma_segmented_get_selected()` returns the active index for
  single-select and `-1` for multi-select/no selection.
- The old `aroma_segmented_button_*` API in `aroma_segmented_button.h` is a
  compatibility wrapper around this widget.

```aroma
SegmentedButton {
    x: 24
    y: 120
    width: 312
    height: 40
    selected: 1
    multi_select: 0
    on_change: "range_change"
    Segment { text: "Day" icon: "calendar_today" }
    Segment { text: "Week" icon: "date_range" }
    Segment { text: "Month" icon: "calendar_month" }
}
```

Incense keys: `selected`, `multi_select`, `on_change`,
`Segment { text icon }`.

## Slider (single and range modes)

`aroma_slider` is the single slider widget. Use `aroma_slider_create_range()`
for the two-thumb range mode:

```c
AromaNode *range = aroma_slider_create_range(root, 24, 200, 312, 48,
                                             0.0f, 100.0f, 20.0f, 80.0f);
aroma_slider_set_step(range, 5.0f);
aroma_slider_set_ticks(range, 5);
aroma_slider_set_on_range_change(range, on_range_change, app);
aroma_slider_setup_events(range, NULL, NULL);
```

- Two 16-24dp thumbs connected by a 4dp active track; the active segment
  uses the primary role and the inactive track uses surface variant.
- Pressing anywhere on the track moves the nearest thumb; dragging moves
  that thumb, preserving the other endpoint.
- The widget keeps `start <= end`, clamps both to `[min, max]`, and snaps
  to `step` when a positive step is set.
- `aroma_slider_set_ticks(n)` draws evenly spaced dots; it does not change
  the value.
- Callback signature:
  `void (*)(AromaNode *node, float start, float end, void *user_data)`.
- The old `aroma_range_slider_*` API is a compatibility wrapper over this
  slider mode.

```aroma
RangeSlider {
    x: 24
    y: 200
    width: 312
    height: 48
    min: 0
    max: 100
    start: 20
    value: 80
    step: 5
    ticks: 5
    on_change: "range_change"
}
```

Incense uses `value` for the end endpoint and `start` for the start
endpoint. Keys: `min`, `max`, `start`, `value`, `step`, `ticks`,
`on_change` (register with
`INCENSE_CALLBACK_NODE_FLOAT_FLOAT_PTR`).

## Circular progress indicator (progressbar mode)

`aroma_progressbar` is the single progress widget. Its circular mode uses
`aroma_progressbar_create_circular()`:

```c
AromaNode *progress = aroma_progressbar_create_circular(root, 24, 280, 48, 4);
aroma_progressbar_set_progress(progress, 0.65f);
/* ... or, for an indeterminate spinner: */
aroma_progressbar_set_indeterminate(progress, true);
```

- Default diameter 48dp, stroke 4dp.
- Determinate progress is clamped to `[0, 1]` and rendered from 12 o'clock
  clockwise with rounded caps.
- Indeterminate mode continuously rotates an arc with an animated sweep;
  its ticker stops when the widget is destroyed.
- `aroma_progressbar_set_colors(track, indicator)` overrides the theme's
  surface-variant/primary roles.
- The old `aroma_circular_progress_*` API is a compatibility wrapper over
  this progress mode.

```aroma
CircularProgress {
    x: 24
    y: 280
    size: 48
    thickness: 4
    type: determinate
    value: 0.65
}
```

Incense keys: `size`, `thickness`, `type:
determinate|indeterminate`, `value`, `track_color`, `indicator_color`.

## Search bar

```c
AromaNode *search = aroma_search_bar_create(root, 24, 360, 312, 56,
                                            "Search mail");
aroma_search_bar_set_leading_icon(search, "search", icon_font);
aroma_search_bar_set_trailing_icon(search, "close", icon_font);
aroma_search_bar_set_on_change(search, on_search_change, app);
aroma_search_bar_set_on_submit(search, on_search_submit, app);
aroma_search_bar_set_on_trailing_click(search, on_clear_search, app);
aroma_search_bar_setup_events(search, NULL, NULL);
```

- 56dp-tall Material 3 search bar with a fully rounded (28dp) surface.
- Shows a placeholder until text is entered, a blinking caret while
  focused, and clips long queries with an ellipsis.
- Click/tap focuses the bar and raises the keyboard on platforms that
  support it. Backspace, arrows, Home/End, and Enter are handled by the
  built-in editor.
- `on_change` and `on_submit` return `bool`; returning `true` consumes the
  event. The submit callback runs on Enter.
- When no trailing callback is installed, tapping the trailing area clears
  the text and reports the change.

```aroma
SearchBar {
    x: 24
    y: 360
    width: 312
    height: 56
    placeholder: "Search mail"
    text: ""
    on_change: "search_change"
    on_submit: "search_submit"
    on_click: "clear_search"
}
```

Incense keys: `placeholder`, `text`, `on_change` and `on_submit`
(`INCENSE_CALLBACK_NODE_STRING_PTR`), `on_click` (trailing action,
`INCENSE_CALLBACK_VOID_PTR`).

## Bottom app bar

```c
AromaNode *bar = aroma_bottom_app_bar_create(root, 0, height - 80, width, 80);
aroma_bottom_app_bar_add_action(bar, "check_box", icon_font, on_check, app);
aroma_bottom_app_bar_add_action(bar, "brush", icon_font, on_draw, app);
aroma_bottom_app_bar_set_fab(bar, "add", icon_font, on_create, app);
aroma_bottom_app_bar_setup_events(bar, NULL, NULL);
```

- 80dp M3 `surfaceContainer` bar with a top hairline divider.
- Up to four 48dp left-aligned action targets (`AROMA_BOTTOM_APP_BAR_ACTION_MAX`).
- Optional trailing 56dp 16dp-rounded FAB (`aroma_bottom_app_bar_set_fab()`,
  toggleable via `aroma_bottom_app_bar_set_fab_visible()`).

```aroma
BottomAppBar {
    x: 0
    y: 740
    width: 360
    height: 80
    fab_icon: "add"
    fab_visible: 1
    on_click: "create_item"
    Action { icon: "search" on_click: "open_search" }
    Action { icon: "delete" on_click: "delete_item" }
}
```

Incense keys: `fab_icon`, `fab_visible`, `on_click` (FAB), `color`,
`text_color`, `Action { icon on_click }`.

## Side sheet

```c
AromaNode *sheet = aroma_side_sheet_create(root, 320, AROMA_SIDE_SHEET_MODAL);
aroma_side_sheet_set_title(sheet, "Filters");
aroma_side_sheet_set_show_back(sheet, true);
aroma_side_sheet_add_action(sheet, "Apply", on_apply, app);
aroma_side_sheet_add_action(sheet, "Reset", on_reset, app);
AromaNode *content = aroma_side_sheet_get_content_area(sheet);
aroma_ui_label(content, "Sort order", 0, 0, /* ... */);
aroma_side_sheet_set_on_dismiss(sheet, on_sheet_closed, app);
aroma_side_sheet_setup_events(sheet, NULL, NULL);
aroma_side_sheet_show(sheet);
```

- `AROMA_SIDE_SHEET_STANDARD` docks visibly on the right with a 1dp divider;
  `AROMA_SIDE_SHEET_MODAL` slides in over a scrim with Escape/back/scrim
  dismissal.
- Optional header back/close buttons, clipped child `content` container, and
  up to two footer actions (primary filled pill + secondary outlined pill).

```aroma
SideSheet {
    width: 320
    variant: modal
    open: 1
    title: "Filters"
    show_back: 1
    show_close: 1
    dismiss_on_scrim: 1
    on_back: "sheet_back"
    on_dismiss: "sheet_closed"
    Action { text: "Apply" on_click: "apply_filters" }
    Action { text: "Reset" on_click: "reset_filters" }
    Label { text: "Sort order" x: 0 y: 0 }
}
```

Incense keys: `width`, `variant: standard|modal`, `open`, `title`,
`show_back`, `show_close`, `dismiss_on_scrim`, `on_back`, `on_dismiss`,
`Action { text|label on_click }`, plus child widgets for content.

## Textbox (filled and outlined)

`aroma_textbox` is the single text input widget. Its extended constructor
creates the Material 3 filled or outlined variant:

```c
AromaNode *field = aroma_textbox_create_ex(
    root, 24, 100, 312, 56, "Email", AROMA_TEXTBOX_OUTLINED);
aroma_textbox_set_supporting_text(field, "Work or personal email");
aroma_textbox_set_leading_icon(field, "mail", icon_font);
aroma_textbox_set_trailing_icon(field, "close", icon_font);
aroma_textbox_set_on_change(field, on_email_change, app);
aroma_textbox_set_on_submit(field, on_email_submit, app);
aroma_textbox_setup_events_ex(field, NULL, NULL);
```

- Supports `AROMA_TEXTBOX_FILLED` and `AROMA_TEXTBOX_OUTLINED` (with a
  notched top border behind the floated label).
- Animated floating label, prefix/suffix affixes, placeholder, supporting text,
  error state/text, `max_length` counter, password masking, disabled state,
  cursor editing (arrows/Home/End/Backspace/Delete/Enter/Escape), and trailing
  icon action.
- `aroma_textbox_set_text()` keeps the legacy behavior of ignoring `NULL`
  (leave the existing text unchanged); use `aroma_textbox_set_text_ex()` to
  set or clear the value explicitly.
- The old `aroma_text_field_*` API is a compatibility wrapper over this
  textbox.

```aroma
TextField {
    x: 24
    y: 100
    width: 312
    height: 56
    variant: outlined
    label: "Handle"
    text: ""
    placeholder: "username"
    supporting_text: "Lowercase letters and digits"
    prefix: "@"
    suffix: ".dev"
    max_length: 24
    icon: "person"
    trailing_icon: "clear"
    error: 0
    error_text: ""
    on_change: "handle_change"
    on_submit: "handle_submit"
    on_click: "clear_handle"
}
```

The rich markup form is available under the legacy `TextField` tag.
Incense keys: `variant: filled|outlined`, `label`, `text`, `placeholder`,
`supporting_text`, `prefix`, `suffix`, `max_length`, `password`, `disabled`,
`error`, `error_text`, `icon`, `trailing_icon`, `on_change`, `on_submit`,
`on_click` (trailing action).

## Tooltip (rich anchored mode)

`aroma_tooltip` is the single tooltip widget. The legacy
`aroma_tooltip_create()` form shows a short text tooltip, while
`aroma_tooltip_create_ex()` adds a title, width, actions, and anchored
placement:

```c
AromaNode *tip = aroma_tooltip_create_ex(
    root, 24, 160, 280, "Saved searches", "Your recent queries sync automatically.");
aroma_tooltip_set_anchor(tip, 24, 100, 48, 48, AROMA_TOOLTIP_BOTTOM);
aroma_tooltip_add_action(tip, "Learn more", on_learn_more, app);
aroma_tooltip_set_on_dismiss(tip, on_tip_closed, app);
aroma_tooltip_setup_events(tip, NULL, NULL);
aroma_tooltip_show_now(tip);
```

- Elevated 12dp-rounded tooltip with optional title, multi-line body text, up
  to two action buttons, anchor placement (`AROMA_TOOLTIP_TOP/BOTTOM/LEFT/RIGHT`),
  viewport clamping, and fade-in/out animation.
- `aroma_tooltip_show(node, delay_ms)` remains the legacy entry point and
  shows the tooltip immediately; `aroma_tooltip_show_now(node)` is the
  explicit rich-tooltip show call.
- The old `aroma_rich_tooltip_*` API in `aroma_rich_tooltip.h` is a
  compatibility wrapper over this tooltip.

```aroma
RichTooltip {
    x: 24
    y: 160
    width: 280
    title: "Saved searches"
    text: "Your recent queries sync automatically."
    anchor_x: 24
    anchor_y: 100
    anchor_width: 48
    anchor_height: 48
    position: bottom
    dismiss_on_outside: 1
    open: 1
    on_dismiss: "tip_closed"
    Action { text: "Got it" on_click: "tip_ack" }
}
```

Incense keys: `width`, `title`, `text`, `anchor_x`, `anchor_y`,
`anchor_width`, `anchor_height`, `position: top|bottom|left|right`,
`dismiss_on_outside`, `open`, `on_dismiss`, `Action { text|label on_click }`.

## Pull to refresh

```c
AromaNode *ptr = aroma_pull_to_refresh_create(root, 0, 64, width, height - 144);
AromaNode *content = aroma_pull_to_refresh_get_content_area(ptr);
/* Populate content ... */
aroma_pull_to_refresh_set_threshold(ptr, 80);
aroma_pull_to_refresh_set_on_refresh(ptr, on_feed_refresh, app);
aroma_pull_to_refresh_setup_events(ptr, NULL, NULL);
/* Later, when async work finishes: */
aroma_pull_to_refresh_set_refreshing(ptr, false);
```

- Clipped pull-down container with rubber-band drag resistance past the
  threshold (default 80dp).
- Elevated 40dp circular indicator showing a progressive pull arc + arrowhead
  during drag, snapping into a spinning indeterminate indicator when refresh
  triggers.

```aroma
PullToRefresh {
    x: 0
    y: 64
    width: 360
    height: 520
    threshold: 80
    refreshing: 0
    on_refresh: "feed_refresh"
    Label { text: "Latest messages" x: 16 y: 16 }
}
```

Incense keys: `threshold`, `refreshing`, `on_refresh`, plus child widgets for
content.

## Search view

```c
AromaNode *view = aroma_search_view_create(root, "Search docs");
aroma_search_view_add_suggestion(view, "Buttons", "Components", "smart_button", icon_font);
aroma_search_view_add_suggestion(view, "Text field", "Input", "edit", icon_font);
aroma_search_view_set_on_change(view, on_search_change, app);
aroma_search_view_set_on_submit(view, on_search_submit, app);
aroma_search_view_set_on_select(view, on_suggestion_select, app);
aroma_search_view_set_on_dismiss(view, on_search_closed, app);
aroma_search_view_setup_events(view, NULL, NULL);
aroma_search_view_show(view);
```

- Full-surface Material 3 expanding search overlay with back button, editable
  query input + blinking caret, clear button, divider, and up to 16 suggestion
  rows (`AROMA_SEARCH_VIEW_MAX_ITEMS`) with optional icon & subtitle.
- Supports Up/Down/Enter/Escape keyboard navigation and `on_select` with
  signature `void (*)(AromaNode *view, int index, const char *text, void *ud)`.

```aroma
SearchView {
    placeholder: "Search docs"
    text: ""
    open: 0
    on_change: "search_change"
    on_submit: "search_submit"
    on_select: "search_select"
    on_dismiss: "search_closed"
    Item { text: "Buttons" subtitle: "Components" icon: "smart_button" }
    Item { text: "Text field" subtitle: "Input" icon: "edit" }
}
```

Incense keys: `placeholder`, `text`, `open`, `on_change`, `on_submit`,
`on_select` (`INCENSE_CALLBACK_NODE_INT_STRING_PTR` / `NODE_INT_PTR`),
`on_dismiss`, `Item { text subtitle icon }`.

## Complete Incense example

```aroma
Window {
    width: 400
    height: 820
    title: "Material You"

    TopAppBar {
        x: 0
        y: 0
        width: 400
        height: 64
        title: "Home"
        icon: "menu"
        on_click: "open_drawer"
    }

    SearchBar {
        x: 16
        y: 80
        width: 368
        height: 56
        placeholder: "Search"
        on_change: "search_change"
    }

    SegmentedButton {
        x: 16
        y: 152
        width: 368
        height: 40
        selected: 0
        Segment { text: "All" }
        Segment { text: "Unread" }
        Segment { text: "Flagged" }
    }

    RangeSlider {
        x: 16
        y: 208
        width: 368
        height: 48
        min: 0
        max: 100
        start: 20
        value: 80
        step: 5
        on_change: "range_change"
    }

    CircularProgress {
        x: 176
        y: 272
        size: 48
        thickness: 4
        type: indeterminate
    }

    FAB {
        x: 328
        y: 720
        icon: "add"
        on_click: "compose"
    }

    NavigationBar {
        x: 0
        y: 740
        width: 400
        height: 80
        selected: 0
        on_select: "nav_select"
        Item { text: "Home" icon: "home" }
        Item { text: "Search" icon: "search" badge: 2 }
        Item { text: "Profile" icon: "person" }
    }
}
```

## Testing notes

The Material 3 suite is covered by `tests/widgets/test_aroma_material3.c`
and the Incense bridge by `tests/markup/test_aroma_incense.c`. Both exercise
pointer release behavior, programmatic selection, range dragging, search
typing/focus, bottom-sheet actions, and all Incense builders. The suite is
also available in the `20_material_you` example.
