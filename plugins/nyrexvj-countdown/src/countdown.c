#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum {
    PARAM_MODE = 0,
    PARAM_HOUR,
    PARAM_MINUTE,
    PARAM_TIMER,
    PARAM_HUE,
    PARAM_SECONDS,
    PARAM_COUNT
};

enum {
    MODE_TARGET = 0,
    MODE_TIMER,
    MODE_CLOCK
};

typedef struct Instance {
    const NvjHost* host;
    double values[PARAM_COUNT];
    double timer_start;
    int timer_running;
    double last_time;
} Instance;

static const unsigned char kSegments[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index != 0u) {
        return NVJ_FAILED;
    }
    out->id = "countdown";
    out->name = "Countdown";
    out->kind = NVJ_SOURCE_FRAME;
    out->parameter_count = PARAM_COUNT;
    return NVJ_OK;
}

static int32_t get_parameter_info(uint32_t source_index, uint32_t parameter_index, NvjParameterInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjParameterInfo) || source_index != 0u || parameter_index >= PARAM_COUNT) {
        return NVJ_FAILED;
    }
    memset(out, 0, sizeof(*out));
    out->size = sizeof(*out);
    switch (parameter_index) {
    case PARAM_MODE:
        out->id = "mode";
        out->name = "Mode";
        out->type = NVJ_PARAM_ENUM;
        out->minimum = 0.0;
        out->maximum = 2.0;
        out->default_number = 0.0;
        out->enum_count = 3u;
        out->enum_names[0] = "Count down to a time";
        out->enum_names[1] = "Timer";
        out->enum_names[2] = "Clock";
        out->description = "Count down to a time of day, run a timer, or show the time";
        break;
    case PARAM_HOUR:
        out->id = "hour";
        out->name = "Hour";
        out->type = NVJ_PARAM_INTEGER;
        out->minimum = 0.0;
        out->maximum = 23.0;
        out->default_number = 22.0;
        out->description = "The hour of the time to count down to, in the time of this computer";
        break;
    case PARAM_MINUTE:
        out->id = "minute";
        out->name = "Minute";
        out->type = NVJ_PARAM_INTEGER;
        out->minimum = 0.0;
        out->maximum = 59.0;
        out->default_number = 0.0;
        out->description = "The minute of the time to count down to";
        break;
    case PARAM_TIMER:
        out->id = "timer";
        out->name = "Timer";
        out->type = NVJ_PARAM_INTEGER;
        out->minimum = 1.0;
        out->maximum = 180.0;
        out->default_number = 10.0;
        out->unit = "min";
        out->description = "The length of the timer; changing it starts the timer again";
        break;
    case PARAM_HUE:
        out->id = "hue";
        out->name = "Colour";
        out->type = NVJ_PARAM_FLOAT;
        out->minimum = 0.0;
        out->maximum = 1.0;
        out->default_number = 0.5;
        out->description = "The colour of the digits around the colour wheel";
        break;
    default:
        out->id = "seconds";
        out->name = "Show seconds";
        out->type = NVJ_PARAM_BOOLEAN;
        out->minimum = 0.0;
        out->maximum = 1.0;
        out->default_number = 1.0;
        out->description = "Shows the seconds after the minutes";
        break;
    }
    return NVJ_OK;
}

static void* create(uint32_t source_index, const NvjHost* host)
{
    Instance* self;
    if (host == NULL || source_index != 0u) {
        return NULL;
    }
    self = (Instance*)calloc(1, sizeof(Instance));
    if (self == NULL) {
        return NULL;
    }
    self->host = host;
    self->values[PARAM_MODE] = 0.0;
    self->values[PARAM_HOUR] = 22.0;
    self->values[PARAM_MINUTE] = 0.0;
    self->values[PARAM_TIMER] = 10.0;
    self->values[PARAM_HUE] = 0.5;
    self->values[PARAM_SECONDS] = 1.0;
    return self;
}

static void destroy(void* instance)
{
    free(instance);
}

static int32_t set_parameter(void* instance, uint32_t index, const NvjValue* value)
{
    Instance* self = (Instance*)instance;
    NvjParameterInfo info;
    if (self == NULL || value == NULL || index >= PARAM_COUNT) {
        return NVJ_FAILED;
    }
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (get_parameter_info(0u, index, &info) != NVJ_OK || value->type != info.type || !isfinite(value->number) || value->number < info.minimum || value->number > info.maximum) {
        return NVJ_FAILED;
    }
    if ((index == PARAM_TIMER || index == PARAM_MODE) && self->values[index] != value->number) {
        self->timer_running = 0;
    }
    self->values[index] = value->number;
    return NVJ_OK;
}

static void hue_to_rgb(double hue, double* r, double* g, double* b)
{
    const double h = (hue - floor(hue)) * 6.0;
    *r = fabs(h - 3.0) - 1.0;
    *g = 2.0 - fabs(h - 2.0);
    *b = 2.0 - fabs(h - 4.0);
    *r = *r < 0.0 ? 0.0 : (*r > 1.0 ? 1.0 : *r);
    *g = *g < 0.0 ? 0.0 : (*g > 1.0 ? 1.0 : *g);
    *b = *b < 0.0 ? 0.0 : (*b > 1.0 ? 1.0 : *b);
}

static void fill(NvjImage* image, int x0, int y0, int x1, int y1, const uint8_t color[4])
{
    int x;
    int y;
    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    if (x1 > (int)image->width) {
        x1 = (int)image->width;
    }
    if (y1 > (int)image->height) {
        y1 = (int)image->height;
    }
    for (y = y0; y < y1; ++y) {
        uint8_t* row = image->data + (size_t)y * image->stride;
        for (x = x0; x < x1; ++x) {
            uint8_t* p = row + (size_t)x * 4u;
            if (color[3] >= p[3]) {
                p[0] = color[0];
                p[1] = color[1];
                p[2] = color[2];
                p[3] = color[3];
            }
        }
    }
}

static void segment_box(int segment, int x, int y, int w, int h, int t, int* box)
{
    const int half = y + h / 2;
    switch (segment) {
    case 0:
        box[0] = x + t; box[1] = y; box[2] = x + w - t; box[3] = y + t;
        break;
    case 1:
        box[0] = x + w - t; box[1] = y + t; box[2] = x + w; box[3] = half;
        break;
    case 2:
        box[0] = x + w - t; box[1] = half; box[2] = x + w; box[3] = y + h - t;
        break;
    case 3:
        box[0] = x + t; box[1] = y + h - t; box[2] = x + w - t; box[3] = y + h;
        break;
    case 4:
        box[0] = x; box[1] = half; box[2] = x + t; box[3] = y + h - t;
        break;
    case 5:
        box[0] = x; box[1] = y + t; box[2] = x + t; box[3] = half;
        break;
    default:
        box[0] = x + t; box[1] = half - t / 2; box[2] = x + w - t; box[3] = half + t - t / 2;
        break;
    }
}

static void draw_digit(NvjImage* image, int digit, int x, int y, int w, int h, int t, const uint8_t on[4], const uint8_t glow[4], const uint8_t off[4])
{
    int s;
    const int pad = t / 2 + 1;
    for (s = 0; s < 7; ++s) {
        int box[4];
        const int lit = digit >= 0 && digit <= 9 && (kSegments[digit] >> s) & 1;
        segment_box(s, x, y, w, h, t, box);
        if (lit) {
            fill(image, box[0] - pad, box[1] - pad, box[2] + pad, box[3] + pad, glow);
            fill(image, box[0] + 1, box[1] + 1, box[2] - 1, box[3] - 1, on);
        } else {
            fill(image, box[0] + 1, box[1] + 1, box[2] - 1, box[3] - 1, off);
        }
    }
}

static void draw_colon(NvjImage* image, int x, int y, int h, int t, const uint8_t on[4], const uint8_t glow[4])
{
    const int pad = t / 2 + 1;
    const int dot = t + t / 3;
    const int y1 = y + h / 3 - dot / 2;
    const int y2 = y + (2 * h) / 3 - dot / 2;
    fill(image, x - pad, y1 - pad, x + dot + pad, y1 + dot + pad, glow);
    fill(image, x - pad, y2 - pad, x + dot + pad, y2 + dot + pad, glow);
    fill(image, x, y1, x + dot, y1 + dot, on);
    fill(image, x, y2, x + dot, y2 + dot, on);
}

static int local_now(struct tm* out)
{
    const time_t now = time(NULL);
#if defined(_WIN32)
    return localtime_s(out, &now) == 0;
#else
    return localtime_r(&now, out) != NULL;
#endif
}

static long long shown_seconds(Instance* self, double time, int* finished)
{
    const int mode = (int)self->values[PARAM_MODE];
    struct tm now;
    *finished = 0;
    if (mode == MODE_TIMER) {
        double left;
        if (!self->timer_running || time < self->timer_start) {
            self->timer_start = time;
            self->timer_running = 1;
        }
        left = self->values[PARAM_TIMER] * 60.0 - (time - self->timer_start);
        if (left <= 0.0) {
            *finished = 1;
            return 0;
        }
        return (long long)ceil(left);
    }
    if (!local_now(&now)) {
        return 0;
    }
    if (mode == MODE_CLOCK) {
        return (long long)now.tm_hour * 3600 + (long long)now.tm_min * 60 + now.tm_sec;
    }
    {
        const long long current = (long long)now.tm_hour * 3600 + (long long)now.tm_min * 60 + now.tm_sec;
        long long target = (long long)self->values[PARAM_HOUR] * 3600 + (long long)self->values[PARAM_MINUTE] * 60;
        long long left = target - current;
        if (left < -12 * 3600) {
            left += 24 * 3600;
        }
        if (left <= 0) {
            *finished = 1;
            return 0;
        }
        return left;
    }
}

static int32_t frame(void* instance, double time, double delta, NvjImage* image)
{
    Instance* self = (Instance*)instance;
    int finished = 0;
    long long value;
    int digits[6];
    int count;
    int show_hours;
    int glyphs;
    int colons;
    int w;
    int h;
    int t;
    int gap;
    int colon_width;
    int total;
    int x;
    int y;
    int i;
    double r;
    double g;
    double b;
    uint8_t on[4];
    uint8_t glow[4];
    uint8_t off[4];
    uint32_t row;
    (void)delta;
    if (self == NULL || image == NULL || image->data == NULL || image->width == 0u || image->height == 0u || image->stride < image->width * 4u) {
        return NVJ_FAILED;
    }
    for (row = 0; row < image->height; ++row) {
        memset(image->data + (size_t)row * image->stride, 0, (size_t)image->width * 4u);
    }
    self->last_time = time;
    value = shown_seconds(self, time, &finished);
    if (value < 0) {
        value = 0;
    }
    {
        const long long hours = value / 3600;
        const long long minutes = (value / 60) % 60;
        const long long seconds = value % 60;
        show_hours = hours > 0 || (int)self->values[PARAM_MODE] == MODE_CLOCK;
        count = 0;
        if (show_hours) {
            digits[count++] = (int)((hours / 10) % 10);
            digits[count++] = (int)(hours % 10);
        }
        digits[count++] = (int)(minutes / 10);
        digits[count++] = (int)(minutes % 10);
        if (self->values[PARAM_SECONDS] >= 0.5) {
            digits[count++] = (int)(seconds / 10);
            digits[count++] = (int)(seconds % 10);
        }
    }
    glyphs = count;
    colons = count / 2 - 1;
    w = 100;
    h = 175;
    t = 18;
    gap = 28;
    colon_width = 52;
    total = glyphs * w + (glyphs - 1) * gap + colons * colon_width;
    {
        const double fit = ((double)image->width * 0.88) / (double)total;
        const double fit_height = ((double)image->height * 0.6) / (double)h;
        const double scale = fit < fit_height ? fit : fit_height;
        w = (int)(w * scale);
        h = (int)(h * scale);
        t = (int)(t * scale);
        gap = (int)(gap * scale);
        colon_width = (int)(colon_width * scale);
        if (t < 2) {
            t = 2;
        }
        total = glyphs * w + (glyphs - 1) * gap + colons * colon_width;
    }
    hue_to_rgb(self->values[PARAM_HUE], &r, &g, &b);
    on[0] = (uint8_t)(150.0 + 105.0 * r);
    on[1] = (uint8_t)(150.0 + 105.0 * g);
    on[2] = (uint8_t)(150.0 + 105.0 * b);
    on[3] = 255u;
    glow[3] = 110u;
    if (finished && fmod(time, 1.0) > 0.5) {
        on[0] = (uint8_t)(on[0] * 2 / 3);
        on[1] = (uint8_t)(on[1] * 2 / 3);
        on[2] = (uint8_t)(on[2] * 2 / 3);
        glow[3] = 90u;
    }
    glow[0] = (uint8_t)(255.0 * r);
    glow[1] = (uint8_t)(255.0 * g);
    glow[2] = (uint8_t)(255.0 * b);
    off[0] = glow[0];
    off[1] = glow[1];
    off[2] = glow[2];
    off[3] = 22u;
    x = ((int)image->width - total) / 2;
    y = ((int)image->height - h) / 2;
    for (i = 0; i < count; ++i) {
        draw_digit(image, digits[i], x, y, w, h, t, on, glow, off);
        x += w;
        if (i + 1 < count) {
            x += gap;
            if (i % 2 == 1) {
                draw_colon(image, x + (colon_width - t - t / 3) / 2 - gap / 2, y, h, t, on, glow);
                x += colon_width;
            }
        }
    }
    return NVJ_OK;
}

NYREXVJ_PLUGIN_EXPORT int32_t nyrexvj_plugin_entry(const NvjHost* host, NvjPlugin* plugin)
{
    if (host == NULL || plugin == NULL || host->api_major != NYREXVJ_PLUGIN_API_MAJOR || plugin->size < sizeof(NvjPlugin)) {
        return NVJ_FAILED;
    }
    plugin->size = sizeof(NvjPlugin);
    plugin->api_major = NYREXVJ_PLUGIN_API_MAJOR;
    plugin->api_minor = 2u;
    plugin->id = "nyrexvj-countdown";
    plugin->name = "Countdown";
    plugin->version = "1.0.2";
    plugin->source_count = 1u;
    plugin->get_source = get_source;
    plugin->create = create;
    plugin->destroy = destroy;
    plugin->modulation = NULL;
    plugin->frame = frame;
    plugin->get_parameter_info = get_parameter_info;
    plugin->set_parameter = set_parameter;
    return NVJ_OK;
}
