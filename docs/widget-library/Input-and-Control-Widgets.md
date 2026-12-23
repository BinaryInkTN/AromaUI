
Interactive widgets: buttons, checkboxes, switches, sliders, textboxes, and chips.

Material 3 variants for buttons, sliders, text fields, and segmented controls
are covered in [Material You Widgets](Material-You-Widgets.md).

## Buttons

```c
static bool on_button_click(AromaNode *node, void *ud) {
    (void)node;
    (void)ud;
    /* handle click */
    return true;
}

AromaNode *btn = aroma_ui_button(root, "Click Me", 20, 20, 160, 48,
                                 on_button_click, NULL, NULL);
```

### Button Types

Text buttons come in five Material-style types with theme-aware colors:

| Type | Look | Use Case |
|---|---|---|
| `BUTTON_TYPE_FILLED` (default) | Solid primary background | Primary call to action |
| `BUTTON_TYPE_TONAL` | Soft primary container background | Secondary action |
| `BUTTON_TYPE_OUTLINED` | Transparent with primary border | Alternative action |
| `BUTTON_TYPE_TEXT` | Borderless text label | Low-emphasis action in dialogs and cards |
| `BUTTON_TYPE_ELEVATED` | Surface background with shadow | Action floating over content |

```c
AromaNode *tonal = aroma_ui_button_with_type(root, "Share", 20, 80, 160, 48,
                                             BUTTON_TYPE_TONAL, on_button_click, NULL, NULL);
aroma_button_set_type(btn, BUTTON_TYPE_OUTLINED);  /* retune later */
```

In Incense, use `type: filled | tonal | outlined | text | elevated`:

```aroma
Button {
    text: "Watch memory"
    x: 20
    y: 340
    width: 280
    height: 48
    type: filled
    icon: "AROMA_ICON_PLAY_ARROW"
}
```

Variants are supported on icon buttons (`ICON_BUTTON_STANDARD`, `ICON_BUTTON_FILLED`, `ICON_BUTTON_TONAL`, `ICON_BUTTON_OUTLINED`).

## Icon Button

```c
AromaNode *ib = aroma_ui_iconbutton(root, AROMA_ICON_SETTINGS, 300, 20, 48,
                                    ICON_BUTTON_STANDARD, on_icon_click, NULL, font);
```

`aroma_iconbutton_set_colors(node, bg_color, icon_color)` overrides the
variant's theme colours. In markup, pass `color` (background) and
`icon_color` to make a toolbar whose buttons melt into a custom-coloured
bar instead of sitting on a `surface` chip:

```aroma
IconButton {
    x: 1008
    y: 76
    size: 48
    icon_size: 20
    icon: "AROMA_ICON_NOTIFICATIONS"
    variant: standard
    color: #0B1220
    icon_color: #94A3B8
    on_click: "on_notifications"
}
```

## Checkbox

```c
static void on_checkbox_toggle(bool checked, void *ud) {
    (void)checked;
    (void)ud;
    /* handle toggle */
}

AromaNode *cb = aroma_ui_checkbox(root, "Enable notifications", 20, 100, 300, 32,
                                  on_checkbox_toggle, NULL, NULL);
```

## Radio Button

```c
#define SETTINGS_GROUP 1

AromaNode *rb1 = aroma_ui_radiobutton(root, "Option A", 20, 140, 200, 32,
                                      SETTINGS_GROUP, NULL, NULL, NULL);
AromaNode *rb2 = aroma_ui_radiobutton(root, "Option B", 20, 180, 200, 32,
                                      SETTINGS_GROUP, NULL, NULL, NULL);
```

Radio buttons in the same group are mutually exclusive.

## Switch

```c
static bool on_switch_toggle(AromaNode *node, void *ud) {
    (void)node;
    (void)ud;
    /* handle toggle */
    return true;
}

AromaNode *sw = aroma_ui_switch(root, 20, 220, 56, 28, true,
                                on_switch_toggle, NULL);
```

## Slider

```c
static bool on_slider_change(AromaNode *node, void *ud) {
    (void)node;
    (void)ud;
    /* handle value change */
    return true;
}

AromaNode *slider = aroma_ui_slider(root, 20, 280, 260, 32, 0, 100, 50,
                                    on_slider_change, NULL);
```

## Textbox

```c
static bool on_text_change(AromaNode *node, const char *text, void *ud) {
    (void)node;
    (void)text;
    (void)ud;
    /* handle text change */
    return true;
}

AromaNode *tb = aroma_ui_textbox(root, 20, 340, 260, 48, "Enter name...",
                                 on_text_change, NULL, NULL);
```

## Chip

```c
AromaNode *chip = aroma_ui_chip(root, "Filter", 20, 400, CHIP_TYPE_FILTER,
                                NULL, NULL, font);
aroma_chip_set_selected(chip, true);
```

| Type | Use Case |
|---|---|
| `CHIP_TYPE_ASSIST` | Single action |
| `CHIP_TYPE_FILTER` | Toggleable filter |
| `CHIP_TYPE_INPUT` | Text input chip |
| `CHIP_TYPE_SUGGESTION` | Selection from options |

## Live Demonstration

```incense-demo inputs
```

```incense-demo buttons
```

```incense-demo slider
```

```incense-demo dropdown
```

```incense-demo toggles
```

## Accessibility and Keyboard Use

Interactive nodes that subscribe to mouse click/release or touch-up events are
automatically included in keyboard focus order. Use Tab and Shift+Tab to move
through visible controls; Enter or Space activates pointer-driven controls
through their regular event handlers. Text-entry widgets retain their normal
key behavior. Focus has a theme-colored outline.

Controls receive a generic `AROMA_ACCESSIBILITY_ROLE_CONTROL` by default.
Built-in buttons, checkboxes, radio buttons, switches, sliders, dropdowns,
chips, progress indicators, search bars, and text fields expose their standard
roles and available labels, values, and states. Other widgets can be given a
specific role and user-facing text when creating or configuring them so
accessibility adapters can expose useful semantics:

```c
aroma_node_set_accessibility_role(button, AROMA_ACCESSIBILITY_ROLE_BUTTON);
aroma_node_set_accessibility_label(button, "Pay now");
aroma_node_set_accessibility_description(button, "Submits the order");
aroma_node_set_accessibility_hint(button, "Confirms the payment");
aroma_node_set_accessibility_value(button, "10.00 USD");
```

Metadata strings are copied into the node (up to each `AROMA_ACCESSIBILITY_*_MAX`
capacity, without splitting UTF-8 characters). `aroma_node_get_accessibility_info()`
returns a snapshot containing the role, label, description, hint, value,
placeholder, window-local bounds adjusted for ancestor scrolling,
focus/hidden/disabled state, orientation, heading level, tab index,
live-region setting, value range, and node-ID relationships
(`labelled_by`, `described_by`, `controls`, and `owns`). Use
`aroma_node_set_accessibility_state()` for states such as disabled, checked,
selected, expanded, busy, invalid, pressed, and mixed; use
`aroma_node_set_accessibility_flags()` for required, read-only, multiline,
password, and modal semantics. The value-range setter rejects non-finite,
out-of-bounds, or negative-step values.

Controls with pointer event handlers are automatically focusable and receive
the generic control role unless explicitly configured otherwise. Use
`aroma_node_set_accessibility_focusable()` to override focusability, and set
`tab_index` to control traversal order. Focus transitions are centralized:
the previous node receives focus-lost before the next receives focus-gained,
and textboxes synchronize their editing and virtual-keyboard state with those
transitions. Actions can be handled with
`aroma_node_set_accessibility_action_handler()`; the built-in actions include
focus and activation, while controls may implement value changes, expansion,
selection, dismissal, or scrolling. Applications can deliver polite or
assertive messages through `aroma_accessibility_announce()`.

This shared semantics and action API is adapter-ready, but does not itself
provide TalkBack or other native screen-reader integration.

## Next Steps

- Learn [Layout & Navigation](Layout-and-Navigation-Widgets.md) for containers and scrolling.
- Explore the [Map Widget](Map-Widget.md) for interactive maps.
- Try [Incense](Incense-Sandbox.md) for rapid prototyping.
