/* libscreen: the program's side of the screen manager's protocol. See
 * screen.h. */
#include "libscreen/screen.h"

/* Send a request and wait for it to come back. A request returned unhandled
 * (the manager ended) fails. */
static int transact(int manager, int reply_port, struct screen_request *r) {
    r->result = -1;
    if (port_put(manager, r, reply_port) != 0) {
        return -1;
    }
    struct port_message got;
    while (port_wait(reply_port, &got) == 1) {
        if (got.msg == r) {
            return got.kind == PORT_REPLY ? r->result : -1;
        }
    }
    return -1;
}

void screen_damage_wait(screen_t *s) {
    struct port_message got;
    /* It comes back even when the manager ends: returned. */
    while (s->damage_out && port_wait(s->reply_port, &got) == 1) {
        s->damage_out = got.msg != &s->request;
    }
    s->damage_out = 0;
}

int screen_damage_done(screen_t *s) {
    struct port_message got;
    while (s->damage_out && port_get(s->reply_port, &got) == 1) {
        s->damage_out = got.msg != &s->request;
    }
    return !s->damage_out;
}

/* Send a request about the screen, once the last damage is done (the request
 * is the same memory), and wait for its answer. */
static int request(screen_t *s, struct screen_request r) {
    screen_damage_wait(s);
    if (s->gone) {
        return -1;
    }
    r.screen = s->screen;
    s->request = r;
    return transact(s->manager, s->reply_port, &s->request);
}

/* A request that needs no screen, with a reply port of its own. */
static int ask_manager(int op) {
    int manager = port_find(SCREENS_PORT);
    if (manager < 0) {
        return -1;
    }
    int reply_port = port_create(NULL);
    if (reply_port < 0) {
        return -1;
    }
    struct screen_request r = {.op = op};
    int result = transact(manager, reply_port, &r);
    port_delete(reply_port);
    return result;
}

int screens_borrow(void) {
    return ask_manager(SCREEN_LEND);
}

int screens_return(void) {
    return ask_manager(SCREEN_RETURN);
}

/* Free what screen_open made: the ports (messages still queued go back to
 * the manager), the signal, the pixels and the handle. */
static void release(screen_t *s) {
    if (s->batch != NULL) {
        port_reply(s->batch);
    }
    if (s->manager_pid > 0) {
        sig_on_end(s->manager_pid, -1);
    }
    if (s->event_port > 0) {
        port_delete(s->event_port);
    }
    if (s->reply_port > 0) {
        port_delete(s->reply_port);
    }
    screen_frames(s, 0);
    if (s->bit >= 0) {
        sig_free(s->bit);
    }
    if (s->pixels != NULL) {
        free_pages(s->pixels);
    }
    if (s->indexes != NULL) {
        free_pages(s->indexes);
    }
    free(s->palette);
    free(s);
}

/* A size asked for: both 0 is the display's. 0, or -1 when out of range. */
static int choose_size(unsigned *width, unsigned *height) {
    if (*width == 0 && *height == 0) {
        struct fb_info display;
        if (fb_info(&display) != 0 || display.bpp != 32) {
            return -1;
        }
        *width = display.width;
        *height = display.height;
    }
    return *width >= SCREEN_MIN_SIZE && *width <= SCREEN_MAX_WIDTH &&
                   *height >= SCREEN_MIN_SIZE && *height <= SCREEN_MAX_HEIGHT
               ? 0
               : -1;
}

/* Pixels for a screen of that size, `depth` bytes each: zeroed, so black
 * (or colour 0). */
static void *new_pixels(unsigned width, unsigned height, unsigned depth) {
    size_t bytes = (size_t)width * depth * height;
    return alloc_pages((bytes + KORAOS_PAGE_SIZE - 1) / KORAOS_PAGE_SIZE);
}

screen_t *screen_open(const char *title) {
    return screen_open_size(title, 0, 0);
}

/* A screen of either kind: 32 bits a pixel, or indexed. */
static screen_t *open_screen(const char *title, unsigned width, unsigned height, int indexed) {
    int manager = port_find(SCREENS_PORT);
    if (manager < 0 || choose_size(&width, &height) != 0) {
        return NULL;
    }
    screen_t *s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->manager = manager;
    s->width = width;
    s->height = height;
    s->pitch = width * (indexed ? 1 : 4);
    if (indexed) {
        s->indexes = new_pixels(width, height, 1);
        s->palette = malloc(PALETTE_SIZE * sizeof(*s->palette));
        if (s->palette != NULL) {
            palette_vga(s->palette);
        }
    } else {
        s->pixels = new_pixels(width, height, 4);
    }
    s->reply_port = port_create(NULL);
    s->event_port = port_create(NULL);
    s->bit = sig_alloc(-1);
    if ((indexed ? s->indexes == NULL || s->palette == NULL : s->pixels == NULL) ||
        s->reply_port < 0 || s->event_port < 0 || s->bit < 0 ||
        port_signal(s->event_port, s->bit) != 0) {
        release(s);
        return NULL;
    }
    s->request = (struct screen_request){
        .op = SCREEN_OPEN, .title = title, .pixels = s->pixels, .indexes = s->indexes,
        .palette = s->palette, .width = (int)s->width, .height = (int)s->height,
        .pitch = s->pitch, .port = s->event_port};
    if (transact(manager, s->reply_port, &s->request) != 0 || s->request.screen == NULL ||
        s->request.pid <= 0) {
        release(s);
        return NULL;
    }
    s->screen = s->request.screen;
    s->id = s->request.id;
    /* The manager's end sets the screen's signal too. (A reply's sender is
     * the program that sent the request: the manager says who it is.) */
    s->manager_pid = s->request.pid;
    if (sig_on_end(s->manager_pid, s->bit) != 0) {
        s->gone = 1;
    }
    return s;
}

screen_t *screen_open_size(const char *title, unsigned width, unsigned height) {
    return open_screen(title, width, height, 0);
}

screen_t *screen_open_indexed(const char *title, unsigned width, unsigned height) {
    return open_screen(title, width, height, 1);
}

int screen_palette(screen_t *s, unsigned first, unsigned count, const unsigned *colours) {
    if (s->palette == NULL || first > PALETTE_SIZE || count > PALETTE_SIZE - first) {
        return -1;
    }
    /* The manager reads the palette while it copies: not before that is done. */
    screen_damage_wait(s);
    memmove(s->palette + first, colours, count * sizeof(*colours));
    return request(s, (struct screen_request){.op = SCREEN_PALETTE});
}

unsigned screen_signal(const screen_t *s) {
    return SIG_MASK(s->bit);
}

int screen_event(screen_t *s, struct input_event *event) {
    for (;;) {
        if (s->batch != NULL) {
            int count = s->batch->count < SCREEN_BATCH ? s->batch->count : SCREEN_BATCH;
            if (s->next < count) {
                *event = s->batch->events[s->next++];
                return 1;
            }
            port_reply(s->batch);  /* the manager sends the next ones */
            s->batch = NULL;
        }
        struct port_message got;
        if (port_get(s->event_port, &got) != 1) {
            return 0;
        }
        if (got.kind == PORT_MESSAGE) {
            s->batch = got.msg;
            s->next = 0;
        }
    }
}

/* Watching the manager again fails once it has ended. */
int screen_gone(screen_t *s) {
    if (!s->gone && sig_on_end(s->manager_pid, s->bit) != 0) {
        s->gone = 1;
    }
    return s->gone;
}

void screen_damage(screen_t *s, int x, int y, int width, int height) {
    request(s, (struct screen_request){
        .op = SCREEN_DAMAGE, .x = x, .y = y, .width = width, .height = height});
}

int screen_damage_start(screen_t *s, int x, int y, int width, int height) {
    if (!screen_damage_done(s) || s->gone) {
        return -1;
    }
    /* From the first one on, the replies set the screen's signal. */
    if (!s->damage_signals) {
        if (port_signal(s->reply_port, s->bit) != 0) {
            return -1;
        }
        s->damage_signals = 1;
    }
    s->request = (struct screen_request){
        .op = SCREEN_DAMAGE, .result = -1, .screen = s->screen, .x = x, .y = y, .width = width,
        .height = height};
    if (port_put(s->manager, &s->request, s->reply_port) != 0) {
        return -1;
    }
    s->damage_out = 1;
    return 0;
}

int screen_frames(screen_t *s, int on) {
    if (on && s->frames == 0) {
        int bit = sig_alloc(-1);
        if (bit < 0) {
            return -1;
        }
        if (display_frames(bit) != 0) {
            sig_free(bit);
            return -1;
        }
        s->frames = SIG_MASK(bit);
    } else if (!on && s->frames != 0) {
        display_frames(-1);
        sig_free(__builtin_ctz(s->frames));
        s->frames = 0;
    }
    return 0;
}

unsigned screen_frame_signal(const screen_t *s) {
    return s->frames;
}

int screen_resize(screen_t *s, unsigned width, unsigned height) {
    if (choose_size(&width, &height) != 0) {
        return -1;
    }
    int indexed = s->indexes != NULL;
    unsigned depth = indexed ? 1 : 4;
    void *pixels = new_pixels(width, height, depth);
    if (pixels == NULL) {
        return -1;
    }
    if (request(s, (struct screen_request){
            .op = SCREEN_RESIZE, .pixels = indexed ? NULL : pixels,
            .indexes = indexed ? pixels : NULL, .width = (int)width, .height = (int)height,
            .pitch = width * depth}) != 0) {
        free_pages(pixels);
        return -1;
    }
    /* The manager has replied: it reads the new pixels, not the old. */
    if (indexed) {
        free_pages(s->indexes);
        s->indexes = pixels;
    } else {
        free_pages(s->pixels);
        s->pixels = pixels;
    }
    s->width = width;
    s->height = height;
    s->pitch = width * depth;
    return 0;
}

int screen_pixel_shape(screen_t *s, unsigned width, unsigned height) {
    if (width < 1 || width > SCREEN_MAX_SHAPE || height < 1 || height > SCREEN_MAX_SHAPE) {
        return -1;
    }
    return request(s, (struct screen_request){
        .op = SCREEN_SHAPE, .width = (int)width, .height = (int)height});
}

void screen_to_front(screen_t *s) {
    request(s, (struct screen_request){.op = SCREEN_FRONT});
}

int screen_keys(screen_t *s, int id, int flags) {
    return request(s, (struct screen_request){.op = SCREEN_KEYS, .id = id, .flags = flags});
}

int screen_watch_focus(screen_t *s) {
    return request(s, (struct screen_request){.op = SCREEN_WATCH_FOCUS});
}

void screen_close(screen_t *s) {
    /* Once the manager has replied (or ended), it no longer reads the pixels. */
    request(s, (struct screen_request){.op = SCREEN_CLOSE});
    release(s);
}
