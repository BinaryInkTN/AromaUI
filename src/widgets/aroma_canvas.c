#include "widgets/aroma_canvas.h"
#include "backends/aroma_abi.h"
#include "backends/graphics/aroma_graphics_interface.h"
#include "core/aroma_slab_alloc.h"
#include "aroma_dp.h"
#ifdef __ANDROID__
#include "aroma_android.h"
#endif

#ifdef __ANDROID__
static inline int canvas_dp(int dp) { return aroma_android_dp_to_px(dp); }
static inline float canvas_dp_f(float dp) { return aroma_android_dp_to_px_f(dp); }
#else
static inline int canvas_dp(int dp) { return dp; }
static inline float canvas_dp_f(float dp) { return dp; }
#endif


static AromaCanvasOp *aroma_canvas_push_op(AromaCanvas *canvas)
{
    if (canvas->op_count >= AROMA_CANVAS_MAX_OPS)
    {
        LOG_WARNING("Canvas op limit (%d) reached; drawing call dropped. Call aroma_canvas_clear() to reset.", AROMA_CANVAS_MAX_OPS);
        return NULL;
    }

    AromaCanvasOp *op = &canvas->ops[canvas->op_count];
    memset(op, 0, sizeof(AromaCanvasOp));
    canvas->op_count++;
    return op;
}

static void aroma_canvas_draw_op(const AromaCanvasOp *op, AromaGraphicsInterface *gfx, size_t window_id)
{
    switch (op->draw_mode)
    {
    case AROMA_CANVAS_DRAW_MODE_IDLE:
        break;
    case AROMA_CANVAS_DRAW_MODE_RECT:
        if (gfx->fill_rectangle)
        {
            gfx->fill_rectangle(window_id, op->x, op->y, op->width, op->height, op->color, op->border_radius > 0, (float)op->border_radius);
        }
        break;
    case AROMA_CANVAS_DRAW_MODE_CIRCLE:
        if (gfx->draw_arc && op->radius > 0)
        {

            float ring_radius = (float)op->radius * 0.5f;
            float fake_disc_thickness = (float)op->radius;
            gfx->draw_arc(window_id, op->x, op->y,
                          (int)(ring_radius + 0.5f),
                          0.0f, 6.28318530718f, op->color,
                          (int)(fake_disc_thickness + 0.5f));
        }
        break;
    case AROMA_CANVAS_DRAW_MODE_ARC:
        if (gfx->draw_arc && op->radius > 0)
        {

            int thickness_px = (op->thickness > 0.0f) ? (int)(op->thickness + 0.5f) : 1;
            gfx->draw_arc(window_id, op->x, op->y,
                          op->radius,
                          op->arc_start_angle, op->arc_end_angle,
                          op->color, thickness_px);
        }
        break;
    case AROMA_CANVAS_DRAW_MODE_LINE:
        if (gfx->draw_line)
        {
            gfx->draw_line(window_id, op->x, op->y,
                           op->line_x2, op->line_y2,
                           op->color, op->thickness, true);
        }
        break;
    case AROMA_CANVAS_DRAW_MODE_TEXT:
        if (gfx->render_text && op->text_font)
        {

            gfx->render_text(window_id, op->text_font, op->text,
                             op->x, op->y, op->color, 1.0f);
        }
        break;
    case AROMA_CANVAS_DRAW_MODE_CLEAR:
        if (gfx->clear)
        {

            gfx->clear(window_id, op->color);
        }
        break;

    default:
        break;
    }
}

void aroma_canvas_draw(AromaNode *node, size_t window_id)
{
    if (!node)
    {
        LOG_ERROR("Invalid canvas node for drawing");
        return;
    }
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
    {
        LOG_ERROR("Canvas widget pointer is NULL");
        return;
    }
    AromaGraphicsInterface *gfx = aroma_backend_abi.get_graphics_interface();
    if (!gfx)
    {
        LOG_ERROR("Graphics interface is NULL");
        return;
    }

    bool clipped = false;
    if (canvas->has_clip && canvas->clip_rect.width > 0 &&
        canvas->clip_rect.height > 0 && gfx->graphics_set_clip)
    {
        gfx->graphics_set_clip(canvas->clip_rect.x, canvas->clip_rect.y,
                               canvas->clip_rect.width,
                               canvas->clip_rect.height);
        clipped = true;
    }

    for (size_t i = 0; i < canvas->op_count; i++)
    {
        aroma_canvas_draw_op(&canvas->ops[i], gfx, window_id);
    }

    if (clipped && gfx->graphics_clear_clip)
        gfx->graphics_clear_clip();
}

void aroma_canvas_set_clip(AromaNode *node, int x, int y, int width, int height)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;
    if (canvas->has_clip && canvas->clip_rect.x == x &&
        canvas->clip_rect.y == y && canvas->clip_rect.width == width &&
        canvas->clip_rect.height == height)
        return;
    canvas->has_clip = true;
    canvas->clip_rect.x = x;
    canvas->clip_rect.y = y;
    canvas->clip_rect.width = width;
    canvas->clip_rect.height = height;
    aroma_node_invalidate(node);
}

void aroma_canvas_clear_clip(AromaNode *node)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas || !canvas->has_clip)
        return;
    canvas->has_clip = false;
    canvas->clip_rect.width = 0;
    canvas->clip_rect.height = 0;
    aroma_node_invalidate(node);
}

void aroma_canvas_clear(AromaNode *node, uint32_t color)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;


    canvas->op_count = 0;

    AromaCanvasOp *op = aroma_canvas_push_op(canvas);
    if (!op)
        return;

    op->color = color;
    op->draw_mode = AROMA_CANVAS_DRAW_MODE_CLEAR;
    aroma_node_invalidate(node);
}

void aroma_canvas_reset(AromaNode *node)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;
    canvas->op_count = 0;
    aroma_node_invalidate(node);
}

AromaNode *aroma_canvas_create(AromaNode *parent, int x, int y, int width, int height)
{
    AromaCanvas *canvas = (AromaCanvas *)aroma_widget_alloc(sizeof(AromaCanvas));
    if (!canvas)
    {
        LOG_ERROR("Failed to allocate memory for canvas");
        return NULL;
    }


    canvas->op_count = 0;

#ifdef __ANDROID__
    x = aroma_android_dp_to_px(x);
    y = aroma_android_dp_to_px(y);
    width = aroma_android_dp_to_px(width);
    height = aroma_android_dp_to_px(height);
#endif

    AromaNode *canvas_node = (AromaNode *)__add_child_node(NODE_TYPE_WIDGET, parent, canvas);
    if (!canvas_node)
    {
        aroma_widget_free(canvas);
        LOG_ERROR("Failed to create canvas node");
        return NULL;
    }
    canvas->rect.x = x;
    canvas->rect.y = y;
    canvas->rect.width = width;
    canvas->rect.height = height;
    aroma_node_set_draw_cb(canvas_node, aroma_canvas_draw);
    return canvas_node;
}

void aroma_canvas_draw_rect(AromaNode *node, int x, int y, int width, int height, int border_radius, bool is_rect_filled, uint32_t color)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;

    AromaCanvasOp *op = aroma_canvas_push_op(canvas);
    if (!op)
        return;

    op->x = canvas_dp(x);
    op->y = canvas_dp(y);
    op->width = canvas_dp(width);
    op->height = canvas_dp(height);
    op->border_radius = canvas_dp(border_radius);
    op->is_rect_filled = is_rect_filled;
    op->color = color;
    op->draw_mode = AROMA_CANVAS_DRAW_MODE_RECT;
    aroma_node_invalidate(node);
}

void aroma_canvas_draw_circle(AromaNode *node, int center_x, int center_y, int radius, uint32_t color)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;

    AromaCanvasOp *op = aroma_canvas_push_op(canvas);
    if (!op)
        return;

    op->x = canvas_dp(center_x);
    op->y = canvas_dp(center_y);
    op->radius = canvas_dp(radius);
    op->color = color;
    op->draw_mode = AROMA_CANVAS_DRAW_MODE_CIRCLE;
    aroma_node_invalidate(node);
}

void aroma_canvas_draw_arc(AromaNode *node, int center_x, int center_y, int radius, float start_angle, float end_angle, uint32_t color, int thickness)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;

    AromaCanvasOp *op = aroma_canvas_push_op(canvas);
    if (!op)
        return;

    op->x = canvas_dp(center_x);
    op->y = canvas_dp(center_y);
    op->radius = canvas_dp(radius);
    op->arc_start_angle = start_angle;
    op->arc_end_angle = end_angle;
    op->color = color;
    int arc_thick = canvas_dp(thickness);
    if (arc_thick < 1) arc_thick = 1;
    op->thickness = (float)arc_thick;
    op->draw_mode = AROMA_CANVAS_DRAW_MODE_ARC;
    aroma_node_invalidate(node);
}

void aroma_canvas_draw_line(AromaNode *node, int x1, int y1, int x2, int y2, uint32_t color, int thickness)
{
    if (!node)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;

    AromaCanvasOp *op = aroma_canvas_push_op(canvas);
    if (!op)
        return;

    op->x = canvas_dp(x1);
    op->y = canvas_dp(y1);
    op->line_x2 = canvas_dp(x2);
    op->line_y2 = canvas_dp(y2);
    op->color = color;
    int line_thick = canvas_dp(thickness);
    if (line_thick < 1) line_thick = 1;
    op->thickness = (float)line_thick;
    op->draw_mode = AROMA_CANVAS_DRAW_MODE_LINE;
    aroma_node_invalidate(node);
}

void aroma_canvas_draw_text(AromaNode *node, const char *text, int x, int y, uint32_t color, AromaFont *font)
{
    if (!node || !text)
        return;
    AromaCanvas *canvas = (AromaCanvas *)node->node_widget_ptr;
    if (!canvas)
        return;

    AromaCanvasOp *op = aroma_canvas_push_op(canvas);
    if (!op)
        return;

    strncpy(op->text, text, sizeof(op->text) - 1);
    op->text[sizeof(op->text) - 1] = '\0';
    op->x = canvas_dp(x);
    op->y = canvas_dp(y);
    op->color = color;
    op->text_font = font;
    op->draw_mode = AROMA_CANVAS_DRAW_MODE_TEXT;
    aroma_node_invalidate(node);
}