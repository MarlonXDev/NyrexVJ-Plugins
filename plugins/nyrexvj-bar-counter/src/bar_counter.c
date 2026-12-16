#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    PARAM_PHRASE = 0,
    PARAM_COLOUR,
    PARAM_BPM,
    PARAM_COUNT
};

typedef struct Instance {
    const NvjHost* host;
    double values[PARAM_COUNT];
    double fallback_beat;
} Instance;

static const unsigned char kSegments[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};

static const uint8_t kColours[4][3] = {
    {235, 235, 235},
    {90, 220, 255},
    {255, 180, 60},
    {120, 255, 140},
};

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index != 0u) {
        return NVJ_FAILED;
    }
    out->id = "bar_counter";
    out->name = "Bar Counter";
    out->kind = NVJ_SOURCE_FRAME;
    out->parameter_count = PARAM_COUNT;
    out->parameter_names[0] = "Phrase";
    out->parameter_names[1] = "Colour";
    out->parameter_names[2] = "Show the tempo";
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
    case PARAM_PHRASE:
        out->id = "phrase";
        out->name = "Phrase";
        out->type = NVJ_PARAM_ENUM;
        out->minimum = 0.0;
        out->maximum = 2.0;
        out->default_number = 1.0;
        out->enum_count = 3u;
        out->enum_names[0] = "8 bars";
        out->enum_names[1] = "16 bars";
        out->enum_names[2] = "32 bars";
        out->description = "How long one phrase is; the bar along the bottom fills up over it";
        break;
    case PARAM_COLOUR:
        out->id = "colour";
        out->name = "Colour";
        out->type = NVJ_PARAM_ENUM;
        out->minimum = 0.0;
        out->maximum = 3.0;
        out->default_number = 0.0;
        out->enum_count = 4u;
        out->enum_names[0] = "White";
        out->enum_names[1] = "Cyan";
        out->enum_names[2] = "Amber";
        out->enum_names[3] = "Green";
        out->description = "The colour of the digits";
        break;
    default:
        out->id = "bpm";
        out->name = "Show the tempo";
        out->type = NVJ_PARAM_BOOLEAN;
        out->minimum = 0.0;
        out->maximum = 1.0;
        out->default_number = 1.0;
        out->description = "Shows the tempo in BPM under the beat boxes";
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
    self->values[PARAM_PHRASE] = 1.0;
    self->values[PARAM_COLOUR] = 0.0;
    self->values[PARAM_BPM] = 1.0;
    return self;
}

static void destroy(void* instance)
{
    free(instance);
}

static int32_t set_parameter(void* instance, uint32_t index, const NvjValue* value)
{
    Instance* self = (Instance*)instance;
    static const uint32_t types[PARAM_COUNT] = {NVJ_PARAM_ENUM, NVJ_PARAM_ENUM, NVJ_PARAM_BOOLEAN};
    static const double maxima[PARAM_COUNT] = {2.0, 3.0, 1.0};
    if (self == NULL || value == NULL || index >= PARAM_COUNT || value->type != types[index] || !isfinite(value->number) || value->number < 0.0 || value->number > maxima[index]) {
        return NVJ_FAILED;
    }
    self->values[index] = value->number;
    return NVJ_OK;
}

static void fill(NvjImage* image, int x0, int y0, int x1, int y1, const uint8_t color[4])
{
    int x;
    int y;
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > (int)image->width ? (int)image->width : x1;
    y1 = y1 > (int)image->height ? (int)image->height : y1;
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

static void draw_digit(NvjImage* image, int digit, int x, int y, int w, int h, int t, const uint8_t on[4], const uint8_t off[4])
{
    int s;
    for (s = 0; s < 7; ++s) {
        int box[4];
        const int lit = digit >= 0 && digit <= 9 && (kSegments[digit] >> s) & 1;
        segment_box(s, x, y, w, h, t, box);
        fill(image, box[0] + 1, box[1] + 1, box[2] - 1, box[3] - 1, lit ? on : off);
    }
}

static void draw_number(NvjImage* image, long value, int digits, int x, int y, int w, int h, int t, int gap, const uint8_t on[4], const uint8_t off[4])
{
    int i;
    for (i = digits - 1; i >= 0; --i) {
        draw_digit(image, (int)(value % 10), x + i * (w + gap), y, w, h, t, on, off);
        value /= 10;
    }
}

static void read_beat(Instance* self, double delta, double* beat, double* bpm, int* per_bar)
{
    NvjBeat info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (NYREXVJ_HAS_FIELD(self->host, NvjHost, get_beat) && self->host->get_beat != NULL && self->host->get_beat(self->host->context, &info) == NVJ_OK && isfinite(info.beat)) {
        *beat = info.beat < 0.0 ? 0.0 : info.beat;
        *bpm = isfinite(info.bpm) && info.bpm > 0.0f ? info.bpm : 0.0;
        *per_bar = info.beats_per_bar >= 1u && info.beats_per_bar <= 16u ? (int)info.beats_per_bar : 4;
        return;
    }
    self->fallback_beat += (isfinite(delta) && delta > 0.0 ? delta : 0.0) * 2.0;
    *beat = self->fallback_beat;
    *bpm = 120.0;
    *per_bar = 4;
}

static int32_t frame(void* instance, double time, double delta, NvjImage* image)
{
    Instance* self = (Instance*)instance;
    double beat;
    double bpm;
    int per_bar;
    long bar;
    int beat_in_bar;
    int phrase_bars;
    double phrase;
    int colour;
    uint8_t on[4];
    uint8_t off[4];
    uint8_t dim[4];
    uint8_t box_on[4];
    int unit;
    int w;
    int h;
    int t;
    int gap;
    int total;
    int x;
    int y;
    int i;
    uint32_t row;
    (void)time;
    if (self == NULL || image == NULL || image->data == NULL || image->width == 0u || image->height == 0u || image->stride < image->width * 4u) {
        return NVJ_FAILED;
    }
    for (row = 0; row < image->height; ++row) {
        memset(image->data + (size_t)row * image->stride, 0, (size_t)image->width * 4u);
    }
    read_beat(self, delta, &beat, &bpm, &per_bar);
    bar = (long)floor(beat / per_bar);
    beat_in_bar = (int)floor(beat - (double)bar * per_bar);
    phrase_bars = self->values[PARAM_PHRASE] < 0.5 ? 8 : (self->values[PARAM_PHRASE] < 1.5 ? 16 : 32);
    phrase = fmod(beat / (double)(per_bar * phrase_bars), 1.0);
    colour = (int)self->values[PARAM_COLOUR];
    colour = colour < 0 ? 0 : (colour > 3 ? 3 : colour);
    on[0] = kColours[colour][0];
    on[1] = kColours[colour][1];
    on[2] = kColours[colour][2];
    on[3] = 255u;
    off[0] = on[0];
    off[1] = on[1];
    off[2] = on[2];
    off[3] = 24u;
    dim[0] = on[0];
    dim[1] = on[1];
    dim[2] = on[2];
    dim[3] = 60u;
    box_on[0] = on[0];
    box_on[1] = on[1];
    box_on[2] = on[2];
    box_on[3] = 230u;

    unit = (int)(image->height < image->width * 9u / 16u ? image->height : image->width * 9u / 16u);
    h = unit * 34 / 100;
    w = h * 56 / 100;
    t = h / 10 < 2 ? 2 : h / 10;
    gap = w / 4;
    total = 3 * w + 2 * gap + gap * 2 + w;
    x = ((int)image->width - total) / 2;
    y = (int)image->height / 2 - h + unit / 20;
    draw_number(image, (bar + 1) % 1000, 3, x, y, w, h, t, gap, on, off);
    fill(image, x + 3 * w + 2 * gap + gap * 2 / 3, y + h - t * 3 / 2, x + 3 * w + 2 * gap + gap * 2 / 3 + t * 3 / 2, y + h, on);
    draw_digit(image, beat_in_bar + 1 > 9 ? 9 : beat_in_bar + 1, x + 3 * w + 2 * gap + gap * 2, y, w, h, t, on, off);

    {
        const int boxes = per_bar;
        const int box_gap = unit / 60 < 2 ? 2 : unit / 60;
        const int box_width = (total - box_gap * (boxes - 1)) / boxes;
        const int box_height = unit / 14;
        const int box_y = y + h + unit / 16;
        for (i = 0; i < boxes; ++i) {
            const int bx = x + i * (box_width + box_gap);
            fill(image, bx, box_y, bx + box_width, box_y + box_height, i == beat_in_bar ? box_on : dim);
        }
        {
            const int bar_y = box_y + box_height + unit / 24;
            const int bar_height = unit / 70 < 2 ? 2 : unit / 70;
            const int filled = (int)(phrase * total);
            fill(image, x, bar_y, x + total, bar_y + bar_height, off);
            fill(image, x, bar_y, x + filled, bar_y + bar_height, box_on);
            for (i = 1; i < phrase_bars; ++i) {
                const int tick = x + (int)((double)i / phrase_bars * total);
                fill(image, tick, bar_y - bar_height, tick + 1, bar_y, i % 4 == 0 ? dim : off);
            }
            if (self->values[PARAM_BPM] >= 0.5 && bpm > 0.0) {
                const int sh = unit / 9;
                const int sw = sh * 56 / 100;
                const int st = sh / 9 < 2 ? 2 : sh / 9;
                const int sg = sw / 4;
                const long tenths = (long)floor(bpm * 10.0 + 0.5);
                const int digits = tenths >= 10000 ? 5 : 4;
                const int width = digits * sw + (digits - 1) * sg + sg;
                const int sx = x + total - width;
                const int sy = bar_y + bar_height + unit / 24;
                draw_number(image, tenths / 10, digits - 1, sx, sy, sw, sh, st, sg, on, off);
                fill(image, sx + (digits - 1) * (sw + sg) - sg / 2 - st / 2, sy + sh - st, sx + (digits - 1) * (sw + sg) - sg / 2 + st / 2 + 1, sy + sh, on);
                draw_digit(image, (int)(tenths % 10), sx + (digits - 1) * (sw + sg) + sg / 2, sy, sw, sh, st, on, off);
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
    plugin->id = "nyrexvj-bar-counter";
    plugin->name = "Bar Counter";
    plugin->version = "1.0.0";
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
