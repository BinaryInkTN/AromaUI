#ifndef IDE_DESIGNER_H
#define IDE_DESIGNER_H

#include <stdbool.h>
#include <stddef.h>

#define IDE_DESIGN_MAX_NODES 160
#define IDE_DESIGN_MAX_ATTRS 32
#define IDE_DESIGN_KEY_MAX 32
#define IDE_DESIGN_VALUE_MAX 192
#define IDE_DESIGN_TAG_MAX 32

#define IDE_DESIGN_FRAGMENT_TAG "(embedded file)"

typedef struct IdeDesignAttr
{
    char key[IDE_DESIGN_KEY_MAX];
    char value[IDE_DESIGN_VALUE_MAX];
    bool quoted;

    int order;
} IdeDesignAttr;

typedef struct IdeDesignNode
{
    char tag[IDE_DESIGN_TAG_MAX];
    IdeDesignAttr attrs[IDE_DESIGN_MAX_ATTRS];
    int attr_count;
    int parent;
    int depth;
    int x;
    int y;
    int width;
    int height;
    int abs_x;
    int abs_y;
    int abs_width;
    int abs_height;
   
    int scroll_x;
    int scroll_y;
} IdeDesignNode;

typedef struct IdeDesignDocument
{
    bool valid;
    char error[192];
    int node_count;
    int root;
    int selected;
    int page_width;
    int page_height;
    char page_title[128];

    int frag_width;
    int frag_height;
    bool frag_w_user;
    bool frag_h_user;
    char frag_width_text[16];
    char frag_height_text[16];
    IdeDesignNode nodes[IDE_DESIGN_MAX_NODES];
} IdeDesignDocument;

void ide_design_init(IdeDesignDocument *doc);
bool ide_design_parse(IdeDesignDocument *doc, const char *source);
bool ide_design_serialize(const IdeDesignDocument *doc, char *out, size_t cap);

bool ide_design_serialize_scaled(const IdeDesignDocument *doc, int scale256,
                                 char *out, size_t cap);
void ide_design_layout(IdeDesignDocument *doc);

bool ide_design_is_fragment(const IdeDesignDocument *doc);

bool ide_design_root_is_page(const IdeDesignDocument *doc);

const char *ide_design_attr(const IdeDesignDocument *doc, int index,
                            const char *key);
bool ide_design_set_attr(IdeDesignDocument *doc, int index, const char *key,
                         const char *value, bool quoted);
int ide_design_add(IdeDesignDocument *doc, const char *tag, int page_x,
                   int page_y);
int ide_design_duplicate(IdeDesignDocument *doc, int index);
bool ide_design_remove(IdeDesignDocument *doc, int index);
bool ide_design_set_position(IdeDesignDocument *doc, int index, int page_x,
                             int page_y);
bool ide_design_set_position_fast(IdeDesignDocument *doc, int index, int page_x,
                                  int page_y);
int ide_design_hit_test(const IdeDesignDocument *doc, int page_x, int page_y);
int ide_design_container_at(const IdeDesignDocument *doc, int page_x,
                            int page_y);
bool ide_design_serialize_node(const IdeDesignDocument *doc, int index,
                               char *out, size_t cap);
int ide_design_paste(IdeDesignDocument *doc, const char *source);


void ide_design_child_origin(const IdeDesignDocument *doc, int parent, int *x,
                             int *y);

int ide_design_scroll_target(const IdeDesignDocument *doc, int index);

void ide_design_scroll_range(const IdeDesignDocument *doc, int scroll_view,
                             int *max_x, int *max_y);

bool ide_design_any_scrolled(const IdeDesignDocument *doc);

bool ide_design_scroll_by(IdeDesignDocument *doc, int scroll_view, int dx,
                          int dy);

#endif