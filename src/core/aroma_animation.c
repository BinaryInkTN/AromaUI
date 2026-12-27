#include "aroma_animation.h"
#include "aroma_timer.h"
#include "aroma_time.h"
#include "aroma_node.h"
#include "aroma_common.h"
#include "aroma_ui.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef AROMA_THREAD_SAFE
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define AROMA_ANIM_STACK_BATCH 64
#define AROMA_ANIM_MAX_WORKERS 4
#define AROMA_ANIM_MT_THRESHOLD 2
#define AROMA_ANIM_BG_PERIOD_NS 8333333L

typedef struct AromaAnimEntry {
    AromaAnimation pub;
    uint64_t       id;
    float          pending_val;
    bool           has_pending_apply;
    bool           has_pending_custom;
    bool           has_pending_complete;
    struct AromaAnimEntry *next_entry;
} AromaAnimEntry;

typedef struct {
    AromaAnimEntry *entry;
    uint64_t        anim_id;
    uint64_t        now;
    uint64_t        start_time;
    uint32_t        duration_ms;
    float           start_val;
    float           end_val;
    float           last_progress;
    AromaEasingType easing;
    AromaLoopMode   loop_mode;

    /* Worker outputs (disjoint per item) */
    float           out_current_val;
    float           out_last_progress;
    float           out_start_val;
    float           out_end_val;
    uint64_t        out_start_time;
    bool            out_finished;
    bool            out_looped;
    bool            out_still_running;
} AromaAnimEvalItem;

typedef struct {
    AromaAnimEntry *entry;
    uint64_t        anim_id;
    AromaNode      *target;
    AromaAnimationType type;
    bool            parent_relative;
    bool            visual;
    float           pending_val;
    bool            has_apply;
    bool            has_custom;
    bool            has_complete;
    AromaAnimationCallback custom_cb;
    AromaAnimationCompleteCallback on_complete;
    void           *user_data;
} AromaAnimCommitItem;

static AromaAnimEntry *s_anim_list = NULL;
static AromaTimer     *anim_timer  = NULL;

static uint64_t s_next_anim_id = 1;
static uint64_t s_list_gen     = 0;

static int  s_tick_depth     = 0;
static bool s_deferred_sweep = false;

static bool     s_paused      = false;
static uint64_t s_pause_begin = 0;

static bool s_bg_enabled = false;

#ifdef AROMA_THREAD_SAFE
static pthread_mutex_t s_anim_mutex;
static pthread_once_t  s_anim_mutex_once = PTHREAD_ONCE_INIT;
static atomic_bool     s_has_pending_commits = false;

static void init_anim_mutex(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&s_anim_mutex, &attr);
    pthread_mutexattr_destroy(&attr);
}

static inline void anim_lock(void)
{
    pthread_once(&s_anim_mutex_once, init_anim_mutex);
    pthread_mutex_lock(&s_anim_mutex);
}

static inline void anim_unlock(void)
{
    pthread_mutex_unlock(&s_anim_mutex);
}

/* ---- Worker Thread Pool for Parallel Evaluation ---- */
typedef struct {
    pthread_mutex_t    dispatch_mutex;
    pthread_mutex_t    mutex;
    pthread_cond_t     work_cond;
    pthread_cond_t     done_cond;
    pthread_t          threads[AROMA_ANIM_MAX_WORKERS];
    size_t             worker_count;
    bool               initialized;
    bool               stop;
    uint64_t           epoch;
    AromaAnimEvalItem *items;
    size_t             item_count;
    atomic_size_t      next_idx;
    size_t             workers_done;
} AromaAnimWorkerPool;

static AromaAnimWorkerPool g_pool = {0};

/* ---- Background Ticker Thread ---- */
typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t  cond;
    pthread_t       thread;
    bool            running;
    bool            stop;
    bool            cond_monotonic;
} AromaAnimBgThread;

static AromaAnimBgThread g_bg = {0};
#else
static bool s_has_pending_commits = false;
static inline void anim_lock(void) {}
static inline void anim_unlock(void) {}
#endif

static float apply_easing(AromaEasingType easing, float t)
{
    switch (easing) {
        case AROMA_EASE_LINEAR:       return t;
        case AROMA_EASE_IN_QUAD:      return t * t;
        case AROMA_EASE_OUT_QUAD:     return t * (2.0f - t);
        case AROMA_EASE_IN_OUT_QUAD:  return t < 0.5f
                                           ? 2.0f * t * t
                                           : -1.0f + (4.0f - 2.0f * t) * t;
        case AROMA_EASE_OUT_CUBIC:    return 1.0f - powf(1.0f - t, 3.0f);
        case AROMA_EASE_OUT_BACK: {
            const float c1 = 1.70158f, c3 = c1 + 1.0f, p = t - 1.0f;
            return 1.0f + c3 * powf(p, 3.0f) + c1 * powf(p, 2.0f);
        }
        case AROMA_EASE_OUT_ELASTIC: {
            const float c4 = (2.0f * (float)M_PI) / 3.0f;
            if (t <= 0.0f) return 0.0f;
            if (t >= 1.0f) return 1.0f;
            return powf(2.0f, -10.0f * t)
                   * sinf((t * 10.0f - 0.75f) * c4) + 1.0f;
        }
        default: return 1.0f - powf(1.0f - t, 3.0f);
    }
}

static void eval_single_item(AromaAnimEvalItem *item)
{
    uint64_t elapsed = (item->now >= item->start_time)
                           ? (item->now - item->start_time)
                           : 0;
    float raw_progress = (item->duration_ms > 0)
        ? (float)elapsed / (float)item->duration_ms
        : 1.0f;
    if (!isfinite(raw_progress) || raw_progress < 0.0f)
        raw_progress = 0.0f;
    if (raw_progress > 1.0f)
        raw_progress = 1.0f;

    bool finished = (raw_progress >= 1.0f);
    float progress = finished ? 1.0f : raw_progress;

    if (!finished && item->duration_ms > 0) {
        float max_step = (float)AROMA_ANIM_MAX_TICK_STEP_MS / (float)item->duration_ms;
        float allowed  = item->last_progress + max_step;
        if (progress > allowed)
            progress = allowed;
    }
    if (!isfinite(progress) || progress < 0.0f)
        progress = 0.0f;
    if (progress > 1.0f)
        progress = 1.0f;

    float ease = apply_easing(item->easing, progress);
    float val  = item->start_val + (item->end_val - item->start_val) * ease;
    if (!isfinite(val))
        val = (progress >= 1.0f) ? item->end_val : item->start_val;

    item->out_current_val   = val;
    item->out_last_progress = progress;
    item->out_finished      = finished;
    item->out_start_val     = item->start_val;
    item->out_end_val       = item->end_val;
    item->out_start_time    = item->start_time;
    item->out_looped        = false;
    item->out_still_running = false;

    if (finished) {
        if (item->loop_mode == AROMA_LOOP_RESTART && item->duration_ms > 0) {
            item->out_start_time    = item->now;
            item->out_last_progress = 0.0f;
            item->out_looped        = true;
            item->out_still_running = true;
        } else if (item->loop_mode == AROMA_LOOP_PINGPONG && item->duration_ms > 0) {
            item->out_start_val     = item->end_val;
            item->out_end_val       = item->start_val;
            item->out_start_time    = item->now;
            item->out_last_progress = 0.0f;
            item->out_looped        = true;
            item->out_still_running = true;
        }
    } else {
        item->out_still_running = true;
    }
}

#ifdef AROMA_THREAD_SAFE
static void *anim_worker_main(void *arg)
{
    (void)arg;
    uint64_t my_epoch = 0;

    pthread_mutex_lock(&g_pool.mutex);
    for (;;) {
        while (!g_pool.stop && g_pool.epoch == my_epoch) {
            pthread_cond_wait(&g_pool.work_cond, &g_pool.mutex);
        }
        if (g_pool.stop) {
            pthread_mutex_unlock(&g_pool.mutex);
            return NULL;
        }
        my_epoch = g_pool.epoch;
        AromaAnimEvalItem *items = g_pool.items;
        size_t count = g_pool.item_count;
        pthread_mutex_unlock(&g_pool.mutex);

        for (;;) {
            size_t idx = atomic_fetch_add_explicit(&g_pool.next_idx, 1, memory_order_relaxed);
            if (idx >= count)
                break;
            eval_single_item(&items[idx]);
        }

        pthread_mutex_lock(&g_pool.mutex);
        g_pool.workers_done++;
        if (g_pool.workers_done >= g_pool.worker_count) {
            pthread_cond_signal(&g_pool.done_cond);
        }
    }
}

static void worker_pool_init(void)
{
    if (g_pool.initialized)
        return;

#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    long nprocs = (long)si.dwNumberOfProcessors;
#else
    long nprocs = sysconf(_SC_NPROCESSORS_ONLN);
#endif
    size_t count = (nprocs > 2) ? (size_t)nprocs : 2;
    if (count > AROMA_ANIM_MAX_WORKERS)
        count = AROMA_ANIM_MAX_WORKERS;

    memset(&g_pool, 0, sizeof(g_pool));
    pthread_mutex_init(&g_pool.dispatch_mutex, NULL);
    pthread_mutex_init(&g_pool.mutex, NULL);
    pthread_cond_init(&g_pool.work_cond, NULL);
    pthread_cond_init(&g_pool.done_cond, NULL);
    atomic_init(&g_pool.next_idx, 0);

    size_t started = 0;
    for (size_t i = 0; i < count; i++) {
        if (pthread_create(&g_pool.threads[i], NULL, anim_worker_main, NULL) == 0) {
            started++;
        } else {
            break;
        }
    }
    if (started == 0) {
        pthread_cond_destroy(&g_pool.done_cond);
        pthread_cond_destroy(&g_pool.work_cond);
        pthread_mutex_destroy(&g_pool.mutex);
        pthread_mutex_destroy(&g_pool.dispatch_mutex);
        memset(&g_pool, 0, sizeof(g_pool));
        return;
    }

    g_pool.worker_count = started;
    g_pool.initialized  = true;
}

static void worker_pool_shutdown(void)
{
    if (!g_pool.initialized)
        return;

    pthread_mutex_lock(&g_pool.dispatch_mutex);
    pthread_mutex_lock(&g_pool.mutex);
    g_pool.stop = true;
    pthread_cond_broadcast(&g_pool.work_cond);
    pthread_mutex_unlock(&g_pool.mutex);

    for (size_t i = 0; i < g_pool.worker_count; i++) {
        pthread_join(g_pool.threads[i], NULL);
    }

    pthread_cond_destroy(&g_pool.done_cond);
    pthread_cond_destroy(&g_pool.work_cond);
    pthread_mutex_destroy(&g_pool.mutex);
    pthread_mutex_unlock(&g_pool.dispatch_mutex);
    pthread_mutex_destroy(&g_pool.dispatch_mutex);
    memset(&g_pool, 0, sizeof(g_pool));
}

static void eval_batch_parallel(AromaAnimEvalItem *items, size_t count)
{
    if (!items || count == 0)
        return;

    if (!g_pool.initialized || count < AROMA_ANIM_MT_THRESHOLD) {
        for (size_t i = 0; i < count; i++) {
            eval_single_item(&items[i]);
        }
        return;
    }

    pthread_mutex_lock(&g_pool.dispatch_mutex);
    if (!g_pool.initialized || g_pool.stop) {
        pthread_mutex_unlock(&g_pool.dispatch_mutex);
        for (size_t i = 0; i < count; i++) {
            eval_single_item(&items[i]);
        }
        return;
    }

    pthread_mutex_lock(&g_pool.mutex);
    g_pool.items        = items;
    g_pool.item_count   = count;
    g_pool.workers_done = 0;
    atomic_store_explicit(&g_pool.next_idx, 0, memory_order_release);
    g_pool.epoch++;
    pthread_cond_broadcast(&g_pool.work_cond);
    pthread_mutex_unlock(&g_pool.mutex);

    for (;;) {
        size_t idx = atomic_fetch_add_explicit(&g_pool.next_idx, 1, memory_order_relaxed);
        if (idx >= count)
            break;
        eval_single_item(&items[idx]);
    }

    pthread_mutex_lock(&g_pool.mutex);
    while (g_pool.workers_done < g_pool.worker_count) {
        pthread_cond_wait(&g_pool.done_cond, &g_pool.mutex);
    }
    g_pool.items      = NULL;
    g_pool.item_count = 0;
    pthread_mutex_unlock(&g_pool.mutex);
    pthread_mutex_unlock(&g_pool.dispatch_mutex);
}
#else
static void eval_batch_parallel(AromaAnimEvalItem *items, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        eval_single_item(&items[i]);
    }
}
#endif

static inline bool entry_can_sweep_locked(const AromaAnimEntry *e)
{
    return !e->pub.is_running &&
           !e->has_pending_apply &&
           !e->has_pending_custom &&
           !e->has_pending_complete;
}

static AromaAnimEntry *find_entry_locked(const AromaAnimation *anim, uint64_t expected_id)
{
    if (!anim)
        return NULL;
    for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
        if (&c->pub == anim) {
            if (expected_id != 0 && c->id != expected_id)
                return NULL;
            return c;
        }
    }
    return NULL;
}

static void sweep_dead_entries_locked(void)
{
    AromaAnimEntry *curr = s_anim_list;
    AromaAnimEntry *prev = NULL;
    bool removed = false;

    while (curr) {
        if (entry_can_sweep_locked(curr)) {
            AromaAnimEntry *dead = curr;
            curr = curr->next_entry;
            if (prev) {
                prev->next_entry = curr;
                prev->pub.next   = curr ? &curr->pub : NULL;
            } else {
                s_anim_list = curr;
            }
            free(dead);
            removed = true;
            continue;
        }
        prev = curr;
        curr = curr->next_entry;
    }

    if (removed)
        s_list_gen++;
}

static bool has_active_animations_locked(void)
{
    for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
        if (c->pub.is_running)
            return true;
    }
    return false;
}

static void apply_target_property(AromaNode *target,
                                  AromaAnimationType type,
                                  bool parent_relative,
                                  float value)
{
    if (!target)
        return;

    AromaRect *rect = aroma_node_get_rect(target);
    if (rect) {
        int parent_x = 0, parent_y = 0;
        if (parent_relative && target->parent_node) {
            AromaRect *pr = aroma_node_get_rect(target->parent_node);
            if (pr) {
                parent_x = pr->x;
                parent_y = pr->y;
            }
        }
        switch (type) {
            case AROMA_ANIM_SLIDE_X: rect->x      = parent_x + (int)roundf(value); break;
            case AROMA_ANIM_SLIDE_Y: rect->y      = parent_y + (int)roundf(value); break;
            case AROMA_ANIM_SCALE_X: rect->width  = (int)roundf(value); break;
            case AROMA_ANIM_SCALE_Y: rect->height = (int)roundf(value); break;
            default: break;
        }
        if (type == AROMA_ANIM_SLIDE_X || type == AROMA_ANIM_SCALE_X)
            aroma_layout_note_placed(target);
    }

    if (type == AROMA_ANIM_FADE) {
        float opacity = value;
        if (opacity < 0.0f) opacity = 0.0f;
        if (opacity > 1.0f) opacity = 1.0f;
        target->opacity = opacity;
    }
}

#ifdef AROMA_THREAD_SAFE
static void bg_signal(void)
{
    if (!g_bg.running)
        return;
    pthread_mutex_lock(&g_bg.mutex);
    pthread_cond_broadcast(&g_bg.cond);
    pthread_mutex_unlock(&g_bg.mutex);
}
#else
static inline void bg_signal(void) {}
#endif

static void animation_tick_internal(uint64_t now, bool from_bg_thread)
{
    anim_lock();
    if (s_paused) {
        anim_unlock();
        return;
    }

    if (!s_anim_list) {
        if (!from_bg_thread && anim_timer) {
            aroma_timer_cancel(anim_timer);
            anim_timer = NULL;
        }
        anim_unlock();
        return;
    }

    if (s_tick_depth == 0)
        sweep_dead_entries_locked();

    size_t count = 0;
    for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
        if (c->pub.is_running)
            count++;
    }

    if (count == 0) {
        if (!s_anim_list && !from_bg_thread && anim_timer) {
            aroma_timer_cancel(anim_timer);
            anim_timer = NULL;
        }
        anim_unlock();
        return;
    }

    AromaAnimEvalItem stack_items[AROMA_ANIM_STACK_BATCH];
    AromaAnimEvalItem *items = stack_items;
    bool heap_items = false;
    if (count > AROMA_ANIM_STACK_BATCH) {
        items = (AromaAnimEvalItem *)malloc(count * sizeof(AromaAnimEvalItem));
        if (!items) {
            anim_unlock();
            return;
        }
        heap_items = true;
    }

    size_t idx = 0;
    for (AromaAnimEntry *c = s_anim_list; c && idx < count; c = c->next_entry) {
        if (!c->pub.is_running)
            continue;
        items[idx++] = (AromaAnimEvalItem){
            .entry         = c,
            .anim_id       = c->id,
            .now           = now,
            .start_time    = c->pub.start_time,
            .duration_ms   = c->pub.duration_ms,
            .start_val     = c->pub.start_val,
            .end_val       = c->pub.end_val,
            .last_progress = c->pub.last_progress,
            .easing        = c->pub.easing,
            .loop_mode     = c->pub.loop_mode,
        };
    }
    count = idx;
    uint64_t snapshot_gen = s_list_gen;
    anim_unlock();

    eval_batch_parallel(items, count);

    anim_lock();
    bool defer_to_ui = from_bg_thread && g_ui_initialized;

    if (defer_to_ui) {
        bool any_staged = false;
        for (size_t i = 0; i < count; i++) {
            AromaAnimEntry *entry = (s_list_gen == snapshot_gen)
                ? items[i].entry
                : find_entry_locked(&items[i].entry->pub, items[i].anim_id);
            if (!entry || !entry->pub.is_running)
                continue;

            entry->pub.current_val   = items[i].out_current_val;
            entry->pub.last_progress = items[i].out_last_progress;
            if (items[i].out_looped) {
                entry->pub.start_val  = items[i].out_start_val;
                entry->pub.end_val    = items[i].out_end_val;
                entry->pub.start_time = items[i].out_start_time;
            }

            entry->pending_val       = items[i].out_current_val;
            entry->has_pending_apply = true;
            if (entry->pub.type == AROMA_ANIM_CUSTOM && entry->pub.custom_cb)
                entry->has_pending_custom = true;
            if (items[i].out_finished && !items[i].out_looped) {
                entry->pub.is_running = false;
                if (entry->pub.on_complete)
                    entry->has_pending_complete = true;
            }
            any_staged = true;
        }
#ifdef AROMA_THREAD_SAFE
        if (any_staged)
            atomic_store_explicit(&s_has_pending_commits, true, memory_order_release);
#else
        if (any_staged)
            s_has_pending_commits = true;
#endif
        anim_unlock();
        if (heap_items)
            free(items);
        return;
    }

    s_tick_depth++;
    bool needs_redraw  = false;
    bool still_running = false;

    for (size_t i = 0; i < count; i++) {
        AromaAnimEntry *entry = (s_list_gen == snapshot_gen)
            ? items[i].entry
            : find_entry_locked(&items[i].entry->pub, items[i].anim_id);
        if (!entry || !entry->pub.is_running)
            continue;

        entry->pub.current_val   = items[i].out_current_val;
        entry->pub.last_progress = items[i].out_last_progress;
        if (items[i].out_looped) {
            entry->pub.start_val  = items[i].out_start_val;
            entry->pub.end_val    = items[i].out_end_val;
            entry->pub.start_time = items[i].out_start_time;
        }

        entry->has_pending_apply    = false;
        entry->has_pending_custom   = false;
        entry->has_pending_complete = false;

        apply_target_property(entry->pub.target, entry->pub.type,
                              entry->pub.parent_relative, entry->pub.current_val);

        if (entry->pub.type == AROMA_ANIM_CUSTOM && entry->pub.custom_cb) {
            AromaAnimationCallback cb = entry->pub.custom_cb;
            AromaNode *cb_target      = entry->pub.target;
            float cb_val              = entry->pub.current_val;
            void *cb_ud               = entry->pub.user_data;
            cb(cb_target, cb_val, cb_ud);

            entry = (s_list_gen == snapshot_gen)
                ? items[i].entry
                : find_entry_locked(&items[i].entry->pub, items[i].anim_id);
            if (!entry || !entry->pub.is_running)
                continue;
        }

        if (entry->pub.visual && entry->pub.target) {
            aroma_node_invalidate(entry->pub.target);
            needs_redraw = true;
        }

        if (items[i].out_finished && !items[i].out_looped) {
            entry->pub.is_running = false;
            if (entry->pub.on_complete) {
                AromaAnimationCompleteCallback done_cb = entry->pub.on_complete;
                AromaNode *done_target = entry->pub.target;
                void *done_ud          = entry->pub.user_data;
                done_cb(done_target, done_ud);
            }
        } else if (items[i].out_still_running) {
            still_running = true;
        }
    }

    s_tick_depth--;
    if (s_deferred_sweep && s_tick_depth == 0) {
        s_deferred_sweep = false;
        sweep_dead_entries_locked();
    }

    if (!s_anim_list && !from_bg_thread && anim_timer) {
        aroma_timer_cancel(anim_timer);
        anim_timer    = NULL;
        still_running = false;
    }
    anim_unlock();

    if (heap_items)
        free(items);

    if (needs_redraw) {
        aroma_ui_request_redraw(NULL);
        if (still_running && !from_bg_thread)
            aroma_ui_request_frame();
    }
}

static void update_animations(void *arg)
{
    (void)arg;
    animation_tick_internal(aroma_time_now_ms(), false);
}

void aroma_animation_tick(uint64_t now)
{
    animation_tick_internal(now, false);
}

static void commit_pending_internal(bool allow_request_frame)
{
#ifdef AROMA_THREAD_SAFE
    if (!atomic_load_explicit(&s_has_pending_commits, memory_order_acquire))
        return;
#else
    if (!s_has_pending_commits)
        return;
#endif

    anim_lock();
#ifdef AROMA_THREAD_SAFE
    atomic_store_explicit(&s_has_pending_commits, false, memory_order_release);
#else
    s_has_pending_commits = false;
#endif

    size_t count = 0;
    for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
        if (c->has_pending_apply || c->has_pending_custom || c->has_pending_complete)
            count++;
    }

    if (count == 0) {
        if (s_tick_depth == 0)
            sweep_dead_entries_locked();
        anim_unlock();
        return;
    }

    AromaAnimCommitItem stack_commits[AROMA_ANIM_STACK_BATCH];
    AromaAnimCommitItem *commits = stack_commits;
    bool heap_commits = false;
    if (count > AROMA_ANIM_STACK_BATCH) {
        commits = (AromaAnimCommitItem *)malloc(count * sizeof(AromaAnimCommitItem));
        if (!commits) {
            anim_unlock();
            return;
        }
        heap_commits = true;
    }

    size_t idx = 0;
    for (AromaAnimEntry *c = s_anim_list; c && idx < count; c = c->next_entry) {
        if (!c->has_pending_apply && !c->has_pending_custom && !c->has_pending_complete)
            continue;
        commits[idx++] = (AromaAnimCommitItem){
            .entry           = c,
            .anim_id         = c->id,
            .target          = c->pub.target,
            .type            = c->pub.type,
            .parent_relative = c->pub.parent_relative,
            .visual          = c->pub.visual,
            .pending_val     = c->pending_val,
            .has_apply       = c->has_pending_apply,
            .has_custom      = c->has_pending_custom,
            .has_complete    = c->has_pending_complete,
            .custom_cb       = c->pub.custom_cb,
            .on_complete     = c->pub.on_complete,
            .user_data       = c->pub.user_data,
        };
        c->has_pending_apply    = false;
        c->has_pending_custom   = false;
        c->has_pending_complete = false;
    }
    count = idx;
    uint64_t snapshot_gen = s_list_gen;

    s_tick_depth++;
    bool needs_redraw  = false;
    bool still_running = false;

    for (size_t i = 0; i < count; i++) {
        AromaAnimEntry *entry = (s_list_gen == snapshot_gen)
            ? commits[i].entry
            : find_entry_locked(&commits[i].entry->pub, commits[i].anim_id);
        if (!entry || !entry->pub.target)
            continue;

        if (commits[i].has_apply) {
            apply_target_property(entry->pub.target, commits[i].type,
                                  commits[i].parent_relative, commits[i].pending_val);
        }

        if (commits[i].has_custom && commits[i].custom_cb) {
            commits[i].custom_cb(entry->pub.target, commits[i].pending_val,
                                 commits[i].user_data);

            entry = (s_list_gen == snapshot_gen)
                ? commits[i].entry
                : find_entry_locked(&commits[i].entry->pub, commits[i].anim_id);
            if (!entry || !entry->pub.target)
                continue;
            if (!entry->pub.is_running && !commits[i].has_complete)
                continue;
        }

        if (commits[i].visual && entry->pub.target &&
            (commits[i].has_apply || commits[i].has_custom)) {
            aroma_node_invalidate(entry->pub.target);
            needs_redraw = true;
        }

        if (commits[i].has_complete && commits[i].on_complete) {
            AromaNode *done_target = entry->pub.target;
            commits[i].on_complete(done_target, commits[i].user_data);
            entry = (s_list_gen == snapshot_gen)
                ? commits[i].entry
                : find_entry_locked(&commits[i].entry->pub, commits[i].anim_id);
        }

        if (entry && entry->pub.is_running)
            still_running = true;
    }

    if (!still_running)
        still_running = has_active_animations_locked();

    s_tick_depth--;
    if (s_tick_depth == 0) {
        s_deferred_sweep = false;
        sweep_dead_entries_locked();
    }
    anim_unlock();

    if (heap_commits)
        free(commits);

    if (needs_redraw) {
        aroma_ui_request_redraw(NULL);
        if (allow_request_frame && still_running)
            aroma_ui_request_frame();
    }
}

void aroma_animation_commit_pending(void)
{
    commit_pending_internal(true);
}

void aroma_animation_commit_pending_no_frame(void)
{
    commit_pending_internal(false);
}

bool aroma_animation_has_pending_commits(void)
{
#ifdef AROMA_THREAD_SAFE
    return atomic_load_explicit(&s_has_pending_commits, memory_order_acquire);
#else
    return s_has_pending_commits;
#endif
}

#ifdef AROMA_THREAD_SAFE
static void *bg_thread_main(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&g_bg.mutex);
    while (!g_bg.stop) {
        anim_lock();
        bool should_tick = s_bg_enabled && !s_paused && has_active_animations_locked();
        anim_unlock();

        if (!should_tick) {
            pthread_cond_wait(&g_bg.cond, &g_bg.mutex);
            continue;
        }

        struct timespec ts;
#if defined(CLOCK_MONOTONIC)
        if (g_bg.cond_monotonic)
            clock_gettime(CLOCK_MONOTONIC, &ts);
        else
            clock_gettime(CLOCK_REALTIME, &ts);
#else
        clock_gettime(CLOCK_REALTIME, &ts);
#endif
        ts.tv_nsec += AROMA_ANIM_BG_PERIOD_NS;
        if (ts.tv_nsec >= 1000000000L) {
            ts.tv_sec += 1;
            ts.tv_nsec -= 1000000000L;
        }
        pthread_cond_timedwait(&g_bg.cond, &g_bg.mutex, &ts);
        if (g_bg.stop)
            break;

        anim_lock();
        bool still_should_tick = s_bg_enabled && !s_paused && has_active_animations_locked();
        anim_unlock();
        if (!still_should_tick)
            continue;

        pthread_mutex_unlock(&g_bg.mutex);
        animation_tick_internal(aroma_time_now_ms(), true);
        pthread_mutex_lock(&g_bg.mutex);
    }
    pthread_mutex_unlock(&g_bg.mutex);
    return NULL;
}

static void bg_thread_ensure_started(void)
{
    if (g_bg.running)
        return;

    memset(&g_bg, 0, sizeof(g_bg));
    pthread_mutex_init(&g_bg.mutex, NULL);

    pthread_condattr_t cattr;
    pthread_condattr_init(&cattr);
#if defined(CLOCK_MONOTONIC)
    if (pthread_condattr_setclock(&cattr, CLOCK_MONOTONIC) == 0)
        g_bg.cond_monotonic = true;
#endif
    pthread_cond_init(&g_bg.cond, &cattr);
    pthread_condattr_destroy(&cattr);

    if (pthread_create(&g_bg.thread, NULL, bg_thread_main, NULL) == 0) {
        g_bg.running = true;
    } else {
        pthread_cond_destroy(&g_bg.cond);
        pthread_mutex_destroy(&g_bg.mutex);
        memset(&g_bg, 0, sizeof(g_bg));
    }
}

static void bg_thread_shutdown(void)
{
    if (!g_bg.running)
        return;

    pthread_mutex_lock(&g_bg.mutex);
    g_bg.stop = true;
    pthread_cond_broadcast(&g_bg.cond);
    pthread_mutex_unlock(&g_bg.mutex);

    pthread_join(g_bg.thread, NULL);
    pthread_cond_destroy(&g_bg.cond);
    pthread_mutex_destroy(&g_bg.mutex);
    memset(&g_bg, 0, sizeof(g_bg));
}
#endif

void aroma_animation_set_multithreaded(bool enabled)
{
#ifdef AROMA_THREAD_SAFE
    if (enabled) {
        worker_pool_init();
        bg_thread_ensure_started();
    }
    anim_lock();
    s_bg_enabled = enabled;
    if (enabled && anim_timer) {
        aroma_timer_cancel(anim_timer);
        anim_timer = NULL;
    } else if (!enabled && !anim_timer && has_active_animations_locked()) {
        anim_timer = aroma_timer_create(8, true, update_animations, NULL);
    }
    anim_unlock();
    bg_signal();
#else
    (void)enabled;
    s_bg_enabled = false;
#endif
}

bool aroma_animation_is_multithreaded(void)
{
    anim_lock();
    bool enabled = s_bg_enabled;
    anim_unlock();
    return enabled;
}

size_t aroma_animation_get_worker_count(void)
{
#ifdef AROMA_THREAD_SAFE
    return g_pool.initialized ? g_pool.worker_count : 0;
#else
    return 0;
#endif
}

void aroma_animation_pause_all(void)
{
    anim_lock();
    if (s_paused) {
        anim_unlock();
        return;
    }
    s_paused      = true;
    s_pause_begin = aroma_time_now_ms();
    anim_unlock();
    bg_signal();
}

void aroma_animation_resume_all(void)
{
    anim_lock();
    if (!s_paused) {
        anim_unlock();
        return;
    }
    s_paused = false;
    uint64_t now = aroma_time_now_ms();
    uint64_t gap = (now >= s_pause_begin) ? (now - s_pause_begin) : 0;
    if (gap > 0) {
        for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
            if (c->pub.is_running)
                c->pub.start_time += gap;
        }
    }
    bool any = (s_anim_list != NULL);
    anim_unlock();

    bg_signal();
    if (any)
        aroma_ui_request_frame();
}

bool aroma_animation_is_paused(void)
{
    anim_lock();
    bool paused = s_paused;
    anim_unlock();
    return paused;
}

void aroma_animation_manager_init(void)
{
#ifdef AROMA_THREAD_SAFE
    worker_pool_init();
    bg_thread_ensure_started();
#endif
    anim_lock();
    if (!s_bg_enabled && !anim_timer) {
        anim_timer = aroma_timer_create(8, true, update_animations, NULL);
    }
    anim_unlock();
}

bool aroma_animation_is_running_on(AromaNode *target)
{
    if (!target)
        return false;
    anim_lock();
    for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
        if (c->pub.target == target && c->pub.is_running) {
            anim_unlock();
            return true;
        }
    }
    anim_unlock();
    return false;
}

static void cleanup_animation_list_locked(void)
{
    AromaAnimEntry *curr = s_anim_list;
    while (curr) {
        AromaAnimEntry *next = curr->next_entry;
        free(curr);
        curr = next;
    }
    s_anim_list = NULL;
    s_list_gen++;
#ifdef AROMA_THREAD_SAFE
    atomic_store_explicit(&s_has_pending_commits, false, memory_order_release);
#else
    s_has_pending_commits = false;
#endif
}

void aroma_animation_manager_shutdown(void)
{
    anim_lock();
    if (anim_timer) {
        aroma_timer_cancel(anim_timer);
        anim_timer = NULL;
    }
    s_bg_enabled = false;
    anim_unlock();

#ifdef AROMA_THREAD_SAFE
    bg_thread_shutdown();
    worker_pool_shutdown();
#endif

    aroma_animation_cleanup_all();

    anim_lock();
    s_paused      = false;
    s_pause_begin = 0;
    anim_unlock();
}

static bool stop_node_locked(AromaNode *target)
{
    bool opacity_changed = false;
    for (AromaAnimEntry *curr = s_anim_list; curr; curr = curr->next_entry) {
        if (curr->pub.target == target) {
            if (curr->pub.is_running && curr->pub.type == AROMA_ANIM_FADE) {
                float end = curr->pub.end_val;
                if (end < 0.0f) end = 0.0f;
                if (end > 1.0f) end = 1.0f;
                target->opacity = end;
                opacity_changed = true;
            }
            curr->pub.is_running       = false;
            curr->has_pending_apply    = false;
            curr->has_pending_custom   = false;
            curr->has_pending_complete = false;
        }
    }
    return opacity_changed;
}

AromaAnimation *aroma_animation_start(AromaNode         *target,
                                      AromaAnimationType type,
                                      float              start_val,
                                      float              end_val,
                                      uint32_t           duration_ms)
{
    if (!target) return NULL;
    if (type < AROMA_ANIM_NONE || type > AROMA_ANIM_CUSTOM) return NULL;
    if (!isfinite(start_val) || !isfinite(end_val)) return NULL;

    AromaAnimEntry *entry = (AromaAnimEntry *)calloc(1, sizeof(AromaAnimEntry));
    if (!entry) return NULL;

    uint64_t now = aroma_time_now_ms();
    entry->pub.target      = target;
    entry->pub.type        = type;
    entry->pub.start_val   = start_val;
    entry->pub.end_val     = end_val;
    entry->pub.current_val = start_val;
    entry->pub.duration_ms = duration_ms;
    entry->pub.start_time  = now;
    entry->pub.is_running  = true;
    entry->pub.visual      = true;
    entry->pub.easing      = AROMA_EASE_OUT_CUBIC;
    entry->pub.on_complete = NULL;

    anim_lock();
    bool opacity_changed = stop_node_locked(target);

    entry->id         = s_next_anim_id++;
    entry->next_entry = s_anim_list;
    entry->pub.next   = s_anim_list ? &s_anim_list->pub : NULL;
    s_anim_list       = entry;
    s_list_gen++;

    /* Apply the initial fade value immediately.  Otherwise the first frame
     * after starting a fade still shows the target at its previous opacity,
     * which looks like a flash before the entrance transition begins. */
    bool fade_invalidate = false;
    if (type == AROMA_ANIM_FADE && target) {
        float initial = start_val;
        if (initial < 0.0f) initial = 0.0f;
        if (initial > 1.0f) initial = 1.0f;
        target->opacity = initial;
        fade_invalidate = true;
    }

    if (!s_bg_enabled && !anim_timer)
        anim_timer = aroma_timer_create(8, true, update_animations, NULL);
    bool wake_bg = s_bg_enabled;
    anim_unlock();

    if (fade_invalidate || opacity_changed)
        aroma_node_invalidate(target);

#ifdef AROMA_THREAD_SAFE
    if (wake_bg) {
        worker_pool_init();
        bg_thread_ensure_started();
        bg_signal();
    }
#else
    (void)wake_bg;
#endif

    /* The first tick (or the animation callback itself) will request the
     * redraw.  Starting an animation should not force an expensive frame
     * before the clock actually advances. */
    return &entry->pub;
}

void aroma_animation_cleanup_all(void)
{
    anim_lock();
    if (s_tick_depth > 0) {
        for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
            c->pub.is_running       = false;
            c->pub.target           = NULL;
            c->pub.custom_cb        = NULL;
            c->pub.on_complete      = NULL;
            c->has_pending_apply    = false;
            c->has_pending_custom   = false;
            c->has_pending_complete = false;
        }
        s_deferred_sweep = true;
        anim_unlock();
        return;
    }
    cleanup_animation_list_locked();
    anim_unlock();
}

void aroma_animation_cleanup_node(AromaNode *target)
{
    if (!target)
        return;

    anim_lock();
    if (s_tick_depth > 0) {
        for (AromaAnimEntry *c = s_anim_list; c; c = c->next_entry) {
            if (c->pub.target == target) {
                c->pub.is_running       = false;
                c->pub.target           = NULL;
                c->pub.custom_cb        = NULL;
                c->pub.on_complete      = NULL;
                c->has_pending_apply    = false;
                c->has_pending_custom   = false;
                c->has_pending_complete = false;
            }
        }
        s_deferred_sweep = true;
        anim_unlock();
        return;
    }

    AromaAnimEntry *curr = s_anim_list;
    AromaAnimEntry *prev = NULL;
    bool removed = false;

    while (curr) {
        AromaAnimEntry *next = curr->next_entry;
        if (curr->pub.target == target) {
            if (prev) {
                prev->next_entry = next;
                prev->pub.next   = next ? &next->pub : NULL;
            } else {
                s_anim_list = next;
            }
            free(curr);
            removed = true;
        } else {
            prev = curr;
        }
        curr = next;
    }
    if (removed)
        s_list_gen++;
    anim_unlock();
}

void aroma_animation_stop(AromaNode *target)
{
    if (!target)
        return;

    anim_lock();
    bool opacity_changed = stop_node_locked(target);
    anim_unlock();

    if (opacity_changed)
        aroma_node_invalidate(target);
}

AromaAnimation *aroma_animation_start_custom(AromaNode             *target,
                                             float                  start_val,
                                             float                  end_val,
                                             uint32_t               duration_ms,
                                             AromaAnimationCallback cb,
                                             void                  *user_data)
{
    AromaAnimation *anim = aroma_animation_start(
        target, AROMA_ANIM_CUSTOM, start_val, end_val, duration_ms);
    if (anim) {
        anim_lock();
        AromaAnimEntry *entry = find_entry_locked(anim, 0);
        if (entry) {
            entry->pub.custom_cb = cb;
            entry->pub.user_data = user_data;
        }
        anim_unlock();
    }
    return anim;
}

void aroma_animation_set_easing(AromaAnimation *anim, AromaEasingType easing)
{
    if (!anim) return;
    anim_lock();
    AromaAnimEntry *entry = find_entry_locked(anim, 0);
    if (entry) entry->pub.easing = easing;
    anim_unlock();
}

void aroma_animation_set_visual(AromaAnimation *anim, bool visual)
{
    if (!anim) return;
    anim_lock();
    AromaAnimEntry *entry = find_entry_locked(anim, 0);
    if (entry) entry->pub.visual = visual;
    anim_unlock();
}

void aroma_animation_set_on_complete(AromaAnimation *anim, AromaAnimationCompleteCallback cb)
{
    if (!anim) return;
    anim_lock();
    AromaAnimEntry *entry = find_entry_locked(anim, 0);
    if (entry) entry->pub.on_complete = cb;
    anim_unlock();
}

void aroma_animation_set_loop(AromaAnimation *anim, bool loop)
{
    if (!anim) return;
    anim_lock();
    AromaAnimEntry *entry = find_entry_locked(anim, 0);
    if (entry) entry->pub.loop_mode = loop ? AROMA_LOOP_RESTART : AROMA_LOOP_OFF;
    anim_unlock();
}

void aroma_animation_set_loop_mode(AromaAnimation *anim, AromaLoopMode mode)
{
    if (!anim) return;
    anim_lock();
    AromaAnimEntry *entry = find_entry_locked(anim, 0);
    if (entry) entry->pub.loop_mode = mode;
    anim_unlock();
}
