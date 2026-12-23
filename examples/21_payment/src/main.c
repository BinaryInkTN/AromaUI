#define _POSIX_C_SOURCE 200809L

#include <aroma.h>

#include "payment_backend.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef __ANDROID__
#include <android_native_app_glue.h>
#endif

#define PAYMENT_WIDTH 430
#define PAYMENT_HEIGHT 860

typedef struct PaymentApp
{
    AromaWindow *window;
    AromaNode *root;
    AromaNode *content;
    AromaNode *sheet;
    AromaNode *status;
    AromaNode *pay_button;
    AromaNode *method_card;
    AromaNode *method_name;
    AromaNode *method_details;
    AromaNode *sheet_method;
    AromaNode *method_dialog;
    AromaNode *method_options[2];
    AromaNode *snackbar;
    AromaFont *display_font;
    AromaFont *title_font;
    AromaFont *body_font;
    AromaFont *caption_font;
    AromaFont *icon_font;
    int width;
    int height;
    bool approved;
    bool authenticating;
    bool device_verified;
    int selected_method;
    AromaPaymentAuthorize authorize;
    void *backend_context;
} PaymentApp;

static PaymentApp g;
static AromaPaymentAuthorize g_registered_authorizer;
static void *g_registered_backend_context;

static const uint32_t COLOR_INK = 0xFF202124u;
static const uint32_t COLOR_MUTED = 0xFF5F6368u;
static const uint32_t COLOR_PRIMARY = 0xFF1A73E8u;
static const uint32_t COLOR_PRIMARY_DARK = 0xFF174EA6u;
static const uint32_t COLOR_PRIMARY_LIGHT = 0xFFD2E3FCu;
static const uint32_t COLOR_TINT = 0xFFE8F0FEu;
static const uint32_t COLOR_SUCCESS = 0xFF188038u;
static const uint32_t COLOR_CANVAS = 0xFFF8FAFDu;
static const uint32_t COLOR_WHITE = 0xFFFFFFFFu;
static const uint32_t COLOR_LINE = 0xFFDADCE0u;

static const char *const k_method_names[] = {
    "Visa Signature",
    "Mastercard"
};
static const char *const k_method_details[] = {
    "Card ending in 4821",
    "Card ending in 0388"
};
static const char *const k_method_sheet_labels[] = {
    "Visa Signature ···· 4821",
    "Mastercard ···· 0388"
};
static const char *const k_method_accessibility_labels[] = {
    "Visa Signature, card ending in 4821",
    "Mastercard, card ending in 0388"
};
static const char *const k_method_ids[] = {
    "demo_visa_4821",
    "demo_mastercard_0388"
};

static int dp(int value)
{
#ifdef __ANDROID__
    return aroma_android_dp_to_px(value);
#else
    return value;
#endif
}

static int layout_units(int value)
{
#ifdef __ANDROID__
    float density = aroma_android_get_density();
    float scaled_density = aroma_android_get_scaled_density();
    /* Extra vertical room keeps SP-sized Android text from crowding the layout. */
    float scale = 1.15f;
    if (density > 0.0f && scaled_density / density > scale)
        scale = scaled_density / density;
    return (int)(value * scale + 0.5f);
#else
    return value;
#endif
}

static AromaNode *make_text(AromaNode *parent, const char *value, int x, int y,
                            AromaFont *font, uint32_t color)
{
    AromaNode *label = aroma_label_create(parent, value, x, layout_units(y),
                                          LABEL_STYLE_LABEL_LARGE);
    if (label)
    {
        aroma_label_set_font(label, font);
        aroma_label_set_color(label, color);
        if (font == g.display_font || font == g.title_font)
            aroma_node_set_accessibility_role(
                label, AROMA_ACCESSIBILITY_ROLE_HEADING);
    }
    return label;
}

static AromaNode *make_card(AromaNode *parent, int x, int y, int width,
                            int height, AromaCardType type, uint32_t color,
                            int radius)
{
    AromaNode *card = aroma_card_create(parent, x, layout_units(y), width,
                                        layout_units(height), type);
    if (card)
    {
        aroma_card_set_colors(card, color, COLOR_LINE);
        aroma_card_set_corner_radius(card, (float)dp(radius));
    }
    return card;
}

static void show_notice(const char *message)
{
    if (g.snackbar)
    {
        aroma_snackbar_destroy(g.snackbar);
        g.snackbar = NULL;
    }
    g.snackbar = aroma_snackbar_create(g.root, message, 3200);
    if (g.snackbar)
    {
        aroma_snackbar_set_font(g.snackbar, g.body_font);
        aroma_node_set_accessibility_role(g.snackbar,
                                          AROMA_ACCESSIBILITY_ROLE_STATUS);
        aroma_node_set_accessibility_live_region(
            g.snackbar, AROMA_ACCESSIBILITY_LIVE_POLITE);
        aroma_snackbar_show(g.snackbar);
    }
}

static void on_cancel_payment(void *userdata)
{
    (void)userdata;
    aroma_label_set_text(g.status, "Confirmation canceled");
    aroma_label_set_color(g.status, COLOR_MUTED);
    show_notice("No payment was authorized.");
}

static void approve_demo_payment(const char *notice)
{
    g.approved = true;
    g.authenticating = false;
    aroma_label_set_text(g.status, "Demo payment authorized");
    aroma_label_set_color(g.status, COLOR_SUCCESS);
    aroma_button_set_label(g.pay_button, "Demo payment authorized");
    aroma_button_set_disabled(g.pay_button, true);
    show_notice(notice);
}

static void on_backend_authorization_complete(void *user_data, bool authorized,
                                              const char *message)
{
    (void)user_data;
    if (!g.window || !g.status || !g.pay_button)
        return;
    g.authenticating = false;
    g.device_verified = false;
    if (authorized)
    {
        g.approved = true;
        aroma_label_set_text(g.status, "Payment authorized");
        aroma_label_set_color(g.status, COLOR_SUCCESS);
        aroma_button_set_label(g.pay_button, "Payment complete");
        aroma_button_set_disabled(g.pay_button, true);
        show_notice(message && *message ? message : "Payment authorized.");
        return;
    }

    aroma_label_set_text(g.status, "Payment not authorized");
    aroma_label_set_color(g.status, COLOR_MUTED);
    aroma_button_set_label(g.pay_button, "Review payment  ·  $124.90");
    aroma_button_set_disabled(g.pay_button, false);
    show_notice(message && *message ? message : "No payment was authorized.");
}

void aroma_payment_set_authorizer(AromaPaymentAuthorize authorize,
                                  void *backend_context)
{
    g_registered_authorizer = authorize;
    g_registered_backend_context = backend_context;
    g.authorize = authorize;
    g.backend_context = backend_context;
}

static void request_backend_authorization(void)
{
    if (!g.authorize)
    {
        g.authenticating = false;
        g.device_verified = true;
        aroma_label_set_text(g.status, "Device verified · backend not connected");
        aroma_label_set_color(g.status, COLOR_MUTED);
        aroma_button_set_label(g.pay_button, "Waiting for payment service");
        aroma_button_set_disabled(g.pay_button, true);
        show_notice(
            "Device verified. No payment was authorized; connect the payment backend.");
        return;
    }

    g.authenticating = true;
    g.device_verified = true;
    aroma_label_set_text(g.status, "Authorizing payment");
    aroma_label_set_color(g.status, COLOR_PRIMARY);
    aroma_button_set_label(g.pay_button, "Authorizing payment…");
    aroma_button_set_disabled(g.pay_button, true);
    g.authorize(g.backend_context, "NS-2048", "Northstar Goods", "124.90",
                "USD", k_method_ids[g.selected_method],
                on_backend_authorization_complete, NULL);
}

#ifdef __ANDROID__
static void on_biometric_result(bool success)
{
    g.authenticating = false;
    if (success)
    {
        request_backend_authorization();
        return;
    }

    aroma_label_set_text(g.status, "Authentication not completed");
    aroma_label_set_color(g.status, COLOR_MUTED);
    aroma_button_set_disabled(g.pay_button, false);
    show_notice("No payment was authorized.");
}
#endif

static void on_confirm_payment(void *userdata)
{
    (void)userdata;
    if (g.approved || g.authenticating || g.device_verified)
        return;

#ifdef __ANDROID__
    if (!g.authorize)
    {
        aroma_label_set_text(g.status, "Payment service unavailable");
        aroma_label_set_color(g.status, COLOR_MUTED);
        show_notice("Connect a payment authorizer before requesting confirmation.");
        return;
    }

    if (aroma_android_biometric_available() != 0)
    {
        aroma_label_set_text(g.status, "Biometrics unavailable");
        aroma_label_set_color(g.status, COLOR_MUTED);
        show_notice("Set up device biometrics to continue.");
        return;
    }

    g.authenticating = true;
    aroma_button_set_disabled(g.pay_button, true);
    aroma_label_set_text(g.status, "Waiting for biometric confirmation");
    aroma_label_set_color(g.status, COLOR_PRIMARY);
    aroma_android_biometric_register(on_biometric_result);
    aroma_android_biometric_authenticate(
        "Confirm your payment", "Authorize $124.90 to Northstar Goods");
#else
    if (g.authorize)
        request_backend_authorization();
    else
        approve_demo_payment(
            "Desktop confirmation simulated. No charge was made.");
#endif
}

static bool on_open_confirmation(AromaNode *button, void *userdata)
{
    (void)button;
    (void)userdata;
    if (g.approved)
    {
        show_notice("This demo payment has already been approved.");
        return true;
    }
    if (g.device_verified)
    {
        show_notice("Payment authorization is waiting for the backend.");
        return true;
    }
    if (g.authenticating)
    {
        show_notice("Complete or cancel the biometric prompt first.");
        return true;
    }
    aroma_bottom_sheet_show(g.sheet);
    return true;
}

static void on_method_selected(void *userdata)
{
    int method = (int)(intptr_t)userdata;
    if (method < 0 || method >= 2)
        return;
    if (g.authenticating || g.device_verified || g.approved)
        return;
    g.selected_method = method;
    aroma_label_set_text(g.method_name, k_method_names[method]);
    aroma_label_set_text(g.method_details, k_method_details[method]);
    aroma_label_set_text(g.sheet_method, k_method_sheet_labels[method]);
    aroma_node_set_accessibility_label(g.method_card,
                                       k_method_accessibility_labels[method]);
    aroma_node_set_accessibility_label(
        g.sheet_method, k_method_accessibility_labels[method]);
    for (int i = 0; i < 2; ++i) {
        aroma_button_set_type(
            g.method_options[i],
            i == method ? BUTTON_TYPE_TONAL : BUTTON_TYPE_TEXT);
        aroma_node_set_accessibility_state(
            g.method_options[i], AROMA_ACCESSIBILITY_STATE_SELECTED,
            i == method);
    }
    aroma_dialog_hide(g.method_dialog);
    show_notice("Payment method updated.");
}

static void on_method_card_clicked(void *user_data)
{
    (void)user_data;
    if (g.authenticating || g.device_verified)
    {
        show_notice("Keep this method selected while authorization is pending.");
        return;
    }
    if (g.approved)
    {
        show_notice("Payment methods cannot be changed after authorization.");
        return;
    }
    aroma_dialog_show(g.method_dialog);
}

static bool on_method_option_clicked(AromaNode *node, void *user_data)
{
    (void)node;
    on_method_selected(user_data);
    return true;
}

static bool build_method_dialog(void)
{
    g.method_dialog = aroma_dialog_create(
        g.root, "Payment method",
        "Choose a saved method for this demo order.", 420, layout_units(290),
        DIALOG_TYPE_BASIC);
    if (!g.method_dialog)
        return false;
    aroma_dialog_set_font(g.method_dialog, g.body_font);
    aroma_dialog_add_action(g.method_dialog, "Close", NULL, NULL);
    aroma_node_set_accessibility_role(g.method_dialog,
                                      AROMA_ACCESSIBILITY_ROLE_DIALOG);
    AromaNode *content = aroma_dialog_get_content_area(g.method_dialog);
    if (!content)
        return false;
    const char *labels[] = {
        "Visa Signature ···· 4821",
        "Mastercard ···· 0388"
    };
    int option_width = g.width - 80;
    if (option_width > 340)
        option_width = 340;
    if (option_width < 180)
        option_width = 180;
    for (int i = 0; i < 2; ++i) {
        AromaButtonType type = i == g.selected_method
                                   ? BUTTON_TYPE_TONAL
                                   : BUTTON_TYPE_TEXT;
        g.method_options[i] = aroma_ui_button_with_type(
            content, labels[i], 0, layout_units(i * 50), option_width,
            layout_units(44), type,
            on_method_option_clicked, (void *)(intptr_t)i, g.body_font);
        if (!g.method_options[i])
            return false;
        aroma_node_set_accessibility_role(
            g.method_options[i], AROMA_ACCESSIBILITY_ROLE_RADIO);
        aroma_node_set_accessibility_label(g.method_options[i], labels[i]);
        aroma_node_set_accessibility_state(
            g.method_options[i], AROMA_ACCESSIBILITY_STATE_SELECTED,
            i == g.selected_method);
    }
    aroma_dialog_hide(g.method_dialog);
    return true;
}

static bool build_confirmation_sheet(void)
{
    g.sheet = aroma_bottom_sheet_create(g.root, layout_units(500),
                                        AROMA_BOTTOM_SHEET_MODAL);
    if (!g.sheet)
        return false;
    aroma_node_set_accessibility_role(g.sheet,
                                      AROMA_ACCESSIBILITY_ROLE_DIALOG);

#ifdef __ANDROID__
    aroma_bottom_sheet_set_title(
        g.sheet, g.authorize ? "Confirm payment" : "Payment service required");
    aroma_bottom_sheet_set_message(
        g.sheet,
        g.authorize
            ? "Confirm $124.90 to Northstar Goods with your device."
            : "Connect a payment authorizer before biometric confirmation. No payment will be sent.");
#else
    aroma_bottom_sheet_set_title(g.sheet, "Confirm payment");
    aroma_bottom_sheet_set_message(
        g.sheet, g.authorize
                     ? "Review the order before requesting payment authorization."
                     : "Review the demo payment before simulating confirmation.");
#endif
    aroma_bottom_sheet_set_font(g.sheet, g.body_font);
#ifdef __ANDROID__
    if (g.authorize)
    {
        aroma_bottom_sheet_add_action(g.sheet, "Cancel", on_cancel_payment,
                                      NULL);
        aroma_bottom_sheet_add_action(g.sheet, "Authenticate",
                                      on_confirm_payment, NULL);
    }
    else
        aroma_bottom_sheet_add_action(g.sheet, "Close", NULL, NULL);
#else
    aroma_bottom_sheet_add_action(g.sheet, "Cancel", on_cancel_payment, NULL);
    aroma_bottom_sheet_add_action(
        g.sheet, g.authorize ? "Authorize payment" : "Simulate confirmation",
        on_confirm_payment, NULL);
#endif
    aroma_bottom_sheet_setup_events(g.sheet, aroma_ui_request_redraw, NULL);

    AromaNode *content = aroma_bottom_sheet_get_content_area(g.sheet);
    if (!content)
        return false;

    int content_width = g.width - 48;
    if (content_width > 560)
        content_width = 560;
    int content_x = (g.width - 48 - content_width) / 2;
    make_card(content, 0, 0, 56, 56, CARD_TYPE_FILLED, COLOR_TINT, 28);
    AromaNode *fingerprint = make_text(content, AROMA_ICON_FINGERPRINT,
                                       15, 11, g.icon_font, COLOR_PRIMARY);
    if (fingerprint)
        aroma_label_set_scale(fingerprint, 1.15f);

#ifdef __ANDROID__
    make_text(content, "Device authentication", 72, 4, g.title_font,
              COLOR_INK);
    make_text(content, "Android system biometric prompt", 72, 30,
              g.caption_font, COLOR_MUTED);
#else
    make_text(content, "Desktop simulation", 72, 4, g.title_font, COLOR_INK);
    make_text(content, "Android biometrics run on-device", 72, 30,
              g.caption_font, COLOR_MUTED);
#endif

    AromaNode *divider = aroma_divider_create(
        content, content_x, layout_units(72), content_width,
        DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, COLOR_LINE);

    AromaNode *details = make_card(content, content_x, 90, content_width, 118,
                                   CARD_TYPE_ELEVATED, COLOR_WHITE, 18);
    if (details)
    {
        make_text(details, "Paying", 16, 12, g.caption_font, COLOR_MUTED);
        make_text(details, "Northstar Goods", 16, 34, g.body_font, COLOR_INK);
        make_text(details, "$124.90", content_width - 106, 30,
                  g.title_font, COLOR_PRIMARY);
        g.sheet_method = make_text(details, k_method_sheet_labels[0], 16, 66,
                                   g.caption_font, COLOR_MUTED);
        aroma_node_set_accessibility_label(
            g.sheet_method, k_method_accessibility_labels[0]);
    }

    make_card(content, content_x, 224, 36, 36, CARD_TYPE_FILLED, COLOR_TINT, 18);
    AromaNode *secure_icon = make_text(content, AROMA_ICON_LOCK,
                                       content_x + 9, 230,
                                       g.icon_font, COLOR_PRIMARY);
    if (secure_icon)
        aroma_label_set_scale(secure_icon, 0.8f);
#ifdef __ANDROID__
    make_text(content, "Private by design", content_x + 48, 221,
              g.body_font, COLOR_INK);
    make_text(content, "Android verifies biometrics on-device.",
              content_x + 48, 245, g.caption_font, COLOR_MUTED);
    make_text(content, "Your service authorizes the payment.",
              content_x + 48, 264, g.caption_font, COLOR_MUTED);
#else
    make_text(content, "Private by design", content_x + 48, 221,
              g.body_font, COLOR_INK);
    make_text(content,
              g.authorize ? "Your service handles authorization."
                          : "Desktop confirmation is simulated.",
              content_x + 48, 245, g.caption_font, COLOR_MUTED);
    make_text(content,
              g.authorize ? "No card details are entered in this demo."
                          : "No biometric data or real charge.",
              content_x + 48, 264, g.caption_font, COLOR_MUTED);
#endif
    return true;
}

static bool build_checkout(void)
{
    int pad = g.width < 380 ? 18 : 22;
    int card_width = g.width - pad * 2;
    if (card_width > 520)
        card_width = 520;
    int content_left = (g.width - card_width) / 2;
    g.content = aroma_container_create(g.root, 0, 0, g.width, g.height);
    if (!g.content)
        return false;
    aroma_container_set_scrollable(g.content, true);
    aroma_container_set_scroll_direction(g.content, AROMA_SCROLL_VERTICAL);
    aroma_container_set_clip_children(g.content, true);
    aroma_container_set_content_size(
        g.content, dp(g.width), dp(layout_units(PAYMENT_HEIGHT)));
    aroma_container_set_scrollbar_color(g.content, COLOR_LINE);
    aroma_container_show_scrollbar(g.content, true);
    aroma_node_set_accessibility_role(g.content,
                                      AROMA_ACCESSIBILITY_ROLE_REGION);
    aroma_node_set_accessibility_label(g.content, "Checkout details");
    aroma_node_set_accessibility_hint(
        g.content, "Scroll to review the order and payment method");

    make_text(g.content, "Aroma Pay", content_left, 24, g.title_font, COLOR_INK);
    make_text(g.content,
              g.authorize ? "Order NS-2048 · Secure checkout"
                          : "Order NS-2048 · Checkout demo",
              content_left, 55,
              g.caption_font, COLOR_MUTED);
    make_text(g.content, AROMA_ICON_LOCK, content_left + card_width - 27, 28,
              g.icon_font, COLOR_PRIMARY);

    AromaNode *amount_card = make_card(g.content, content_left, 92, card_width, 166,
                                       CARD_TYPE_FILLED, COLOR_TINT, 24);
    if (!amount_card)
        return false;
    aroma_node_set_accessibility_role(
        amount_card, AROMA_ACCESSIBILITY_ROLE_REGION);
    aroma_node_set_accessibility_label(
        amount_card, "Payment total, 124 dollars and 90 cents");
    make_text(amount_card, "Northstar Goods", 20, 18, g.body_font, COLOR_INK);
    make_text(amount_card, "$124.90", 20, 48, g.display_font, COLOR_INK);
    make_text(amount_card, "One-time payment · USD", 20, 116,
              g.caption_font, COLOR_MUTED);
    make_text(amount_card, "Due today", card_width - 108, 116,
              g.caption_font, COLOR_PRIMARY_DARK);

    make_text(g.content, "Order summary", content_left, 280, g.title_font, COLOR_INK);
    AromaNode *summary = make_card(g.content, content_left, 316, card_width, 164,
                                   CARD_TYPE_ELEVATED, COLOR_WHITE, 20);
    if (!summary)
        return false;
    aroma_node_set_accessibility_role(
        summary, AROMA_ACCESSIBILITY_ROLE_REGION);
    aroma_node_set_accessibility_label(summary, "Order summary");
    make_text(summary, "Ceramic travel mug", 16, 14, g.body_font, COLOR_INK);
    make_text(summary, "$52.00", card_width - 78, 14, g.body_font, COLOR_INK);
    make_text(summary, "Everyday canvas tote", 16, 48, g.body_font, COLOR_INK);
    make_text(summary, "$48.00", card_width - 78, 48, g.body_font, COLOR_INK);
    make_text(summary, "Shipping and tax", 16, 82, g.caption_font, COLOR_MUTED);
    make_text(summary, "$24.90", card_width - 78, 82, g.caption_font,
              COLOR_MUTED);
    AromaNode *divider = aroma_divider_create(
        summary, 16, layout_units(112), card_width - 32,
        DIVIDER_ORIENTATION_HORIZONTAL);
    if (divider)
        aroma_divider_set_color(divider, COLOR_LINE);
    make_text(summary, "Total", 16, 124, g.body_font, COLOR_INK);
    make_text(summary, "$124.90", card_width - 86, 124, g.body_font,
              COLOR_PRIMARY);

    make_text(g.content, "Payment method", content_left, 500, g.caption_font, COLOR_MUTED);
    g.method_card = make_card(g.content, content_left, 524, card_width, 76,
                               CARD_TYPE_ELEVATED, COLOR_WHITE, 18);
    if (!g.method_card)
        return false;
    aroma_card_set_click_callback(g.method_card, on_method_card_clicked, NULL);
    aroma_card_set_states(g.method_card, 0.02f, -0.03f);
    aroma_node_set_accessibility_role(
        g.method_card, AROMA_ACCESSIBILITY_ROLE_BUTTON);
    aroma_node_set_accessibility_label(
        g.method_card, k_method_accessibility_labels[0]);
    aroma_node_set_accessibility_hint(
        g.method_card, "Choose another payment method");
    AromaNode *card_icon = make_text(g.method_card, AROMA_ICON_CREDIT_CARD, 16, 21,
                                     g.icon_font, COLOR_PRIMARY);
    if (card_icon)
        aroma_label_set_scale(card_icon, 0.95f);
    g.method_name = make_text(g.method_card, k_method_names[0], 56, 14,
                              g.body_font, COLOR_INK);
    g.method_details = make_text(g.method_card, k_method_details[0], 56, 40,
                                 g.caption_font, COLOR_MUTED);
    make_text(g.method_card, AROMA_ICON_CHEVRON_RIGHT, card_width - 38, 22,
              g.icon_font, COLOR_MUTED);
    if (!g.method_name || !g.method_details || !build_method_dialog())
        return false;

    AromaNode *security = make_card(g.content, content_left, 620, card_width, 62,
                                    CARD_TYPE_FILLED, COLOR_TINT, 18);
    if (!security)
        return false;
    aroma_node_set_accessibility_role(
        security, AROMA_ACCESSIBILITY_ROLE_REGION);
    make_text(security, AROMA_ICON_SECURITY, 14, 17, g.icon_font,
              COLOR_PRIMARY);
#ifdef __ANDROID__
    make_text(security,
              g.authorize ? "Biometric confirmation"
                          : "Payment service required",
              52, 10, g.body_font, COLOR_INK);
    make_text(security,
              g.authorize ? "Use Android biometrics to continue."
                          : "Connect an authorizer before confirmation.",
              52, 35,
              g.caption_font, COLOR_MUTED);
#else
    make_text(security,
              g.authorize ? "Payment authorization"
                          : "Demo confirmation",
              52, 10, g.body_font, COLOR_INK);
    make_text(security,
              g.authorize ? "Your service handles authorization."
                          : "Simulated on desktop; no charge.",
              52, 35,
              g.caption_font, COLOR_MUTED);
#endif

#ifdef __ANDROID__
    const char *initial_status = g.authorize
                                    ? "Ready for biometric confirmation"
                                    : "Payment service unavailable";
#else
    const char *initial_status = g.authorize
                                    ? "Ready to authorize payment"
                                    : "Demo ready · no charge";
#endif
    g.status = make_text(g.content, initial_status, content_left, 700,
                         g.caption_font, COLOR_MUTED);
    if (!g.status)
        return false;
    aroma_node_set_accessibility_role(g.status,
                                      AROMA_ACCESSIBILITY_ROLE_STATUS);
    aroma_node_set_accessibility_live_region(
        g.status, AROMA_ACCESSIBILITY_LIVE_POLITE);
    g.pay_button = aroma_ui_button_with_type(
        g.content, "Review payment  ·  $124.90", content_left,
        layout_units(PAYMENT_HEIGHT - 112), card_width, layout_units(58),
        BUTTON_TYPE_FILLED, on_open_confirmation, NULL,
        g.body_font);
    if (!g.pay_button)
        return false;
    aroma_node_set_accessibility_label(
        g.pay_button, "Review payment of 124 dollars and 90 cents");
#ifdef __ANDROID__
    aroma_node_set_accessibility_hint(
        g.pay_button,
        "Review the order and confirm with Android biometrics before payment authorization");
#else
    aroma_node_set_accessibility_hint(
        g.pay_button,
        g.authorize ? "Review the order and request payment authorization"
                    : "Review the order and simulate a demo confirmation");
#endif
    if (g.pay_button->node_widget_ptr)
    {
        AromaButton *button = (AromaButton *)g.pay_button->node_widget_ptr;
        button->rect.width = dp(card_width);
        button->rect.height = dp(layout_units(58));
        button->corner_radius = (float)dp(18);
        button->text_scale = 0.95f;
        aroma_node_invalidate(g.pay_button);
    }
    make_text(g.content,
              g.authorize ? "Payment authorization is handled by your service."
                          : "Demo only · No real payment will be taken",
              content_left, layout_units(PAYMENT_HEIGHT - 42), g.caption_font,
              COLOR_MUTED);

    return build_confirmation_sheet();
}

static void destroy_fonts(void)
{
    if (g.display_font)
        aroma_font_destroy(g.display_font);
    if (g.title_font)
        aroma_font_destroy(g.title_font);
    if (g.body_font)
        aroma_font_destroy(g.body_font);
    if (g.caption_font)
        aroma_font_destroy(g.caption_font);
    if (g.icon_font)
        aroma_font_destroy(g.icon_font);
}

int main(void)
{
    memset(&g, 0, sizeof(g));
    g.authorize = g_registered_authorizer;
    g.backend_context = g_registered_backend_context;
    g.width = PAYMENT_WIDTH;
    g.height = PAYMENT_HEIGHT;

#ifdef __ANDROID__
    aroma_android_set_orientation_portrait();
    int available_width = 0;
    int available_height = 0;
    aroma_android_get_available_size_dp(&available_width, &available_height);
    if (available_width > 0 && available_height > 0)
    {
        g.width = available_width;
        g.height = available_height;
    }
#endif

    if (!aroma_ui_init())
        return 1;

    AromaTheme theme = aroma_theme_create_material_blue();
    theme.colors.primary = COLOR_PRIMARY;
    theme.colors.primary_dark = COLOR_PRIMARY_DARK;
    theme.colors.primary_light = COLOR_PRIMARY_LIGHT;
    theme.colors.secondary = COLOR_TINT;
    theme.colors.background = COLOR_CANVAS;
    theme.colors.surface = COLOR_WHITE;
    theme.colors.text_primary = COLOR_INK;
    theme.colors.text_secondary = COLOR_MUTED;
    theme.colors.border = COLOR_LINE;
    aroma_ui_set_theme(&theme);

    g.display_font = aroma_font_create_from_memory(
        aroma_ubuntu_ttf, aroma_ubuntu_ttf_len, 40);
    g.title_font = aroma_font_create_from_memory(
        aroma_ubuntu_ttf, aroma_ubuntu_ttf_len, 20);
    g.body_font = aroma_font_create_from_memory(
        aroma_ubuntu_ttf, aroma_ubuntu_ttf_len, 15);
    g.caption_font = aroma_font_create_from_memory(
        aroma_ubuntu_ttf, aroma_ubuntu_ttf_len, 12);
    g.icon_font = aroma_font_create_from_memory(icon_ttf, icon_ttf_len, 24);
    if (!g.display_font || !g.title_font || !g.body_font ||
        !g.caption_font || !g.icon_font)
    {
        fprintf(stderr, "Failed to create payment demo fonts\n");
        destroy_fonts();
        aroma_ui_shutdown();
        return 1;
    }

    g.window = aroma_ui_create_window("Aroma Pay", g.width, g.height);
    if (!g.window)
    {
        destroy_fonts();
        aroma_ui_shutdown();
        return 1;
    }
    g.root = (AromaNode *)g.window;
    if (!build_checkout())
    {
        fprintf(stderr, "Failed to build the payment checkout UI\n");
        AromaWindow *window = g.window;
        g.window = NULL;
        g.status = NULL;
        g.pay_button = NULL;
        aroma_ui_destroy_window(window);
        destroy_fonts();
        aroma_ui_shutdown();
        return 1;
    }

    while (aroma_ui_is_running())
    {
        aroma_ui_process_events();
        aroma_ui_render(g.window);
#ifndef __ANDROID__
        struct timespec delay = {0, 16000000L};
        nanosleep(&delay, NULL);
#endif
    }

    AromaWindow *window = g.window;
    g.window = NULL;
    g.status = NULL;
    g.pay_button = NULL;
    aroma_ui_destroy_window(window);
    destroy_fonts();
    aroma_ui_shutdown();
    return 0;
}

#ifdef __ANDROID__
void android_main(struct android_app *state)
{
    aroma_android_set_app(state);
    main();
}
#endif
