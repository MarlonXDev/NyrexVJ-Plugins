#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    SOURCE_EUCLID = 0,
    SOURCE_CHANCE,
    SOURCE_RATCHET,
    SOURCE_COUNT
};

typedef struct ParamSpec {
    const char* id;
    const char* name;
    uint32_t type;
    double minimum;
    double maximum;
    double fallback;
    uint32_t enum_count;
    const char* enums[NYREXVJ_PLUGIN_MAX_ENUM_VALUES];
    const char* description;
} ParamSpec;

typedef struct SourceSpec {
    const char* id;
    const char* name;
    uint32_t param_count;
    ParamSpec params[4];
} SourceSpec;

static const SourceSpec kSources[SOURCE_COUNT] = {
    {"euclid", "Euclid Rhythm", 4u, {
        {"steps", "Steps", NVJ_PARAM_INTEGER, 2.0, 16.0, 16.0, 0u, {NULL}, "How many sixteenth notes one pattern lasts"},
        {"pulses", "Hits", NVJ_PARAM_INTEGER, 1.0, 16.0, 5.0, 0u, {NULL}, "How many hits are spread as evenly as possible over the steps"},
        {"rotate", "Rotate", NVJ_PARAM_INTEGER, 0.0, 15.0, 0.0, 0u, {NULL}, "Moves the pattern by this many steps"},
        {"decay", "Decay", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.5, 0u, {NULL}, "How fast each hit falls back to zero"},
    }},
    {"chance", "Chance Gate", 3u, {
        {"every", "Every", NVJ_PARAM_ENUM, 0.0, 3.0, 1.0, 4u, {"Sixteenth note", "Eighth note", "Beat", "Bar"}, "How often the gate may fire"},
        {"chance", "Chance", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.5, 0u, {NULL}, "How likely each step fires"},
        {"decay", "Decay", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.5, 0u, {NULL}, "How fast each hit falls back to zero"},
    }},
    {"ratchet", "Ratchet", 3u, {
        {"every", "Every", NVJ_PARAM_ENUM, 0.0, 2.0, 1.0, 3u, {"Two beats", "Bar", "Two bars"}, "How often the roll comes"},
        {"repeats", "Repeats", NVJ_PARAM_INTEGER, 2.0, 8.0, 4.0, 0u, {NULL}, "How many fast hits the roll has"},
        {"decay", "Decay", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.6, 0u, {NULL}, "How fast each hit falls back to zero"},
    }},
};

typedef struct Instance {
    const NvjHost* host;
    uint32_t source;
    double values[4];
    double fallback_beat;
} Instance;

static double frac(double value)
{
    return value - floor(value);
}

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static double random_at(int64_t step)
{
    return (double)(hash32((uint32_t)(step & 0xffffffff) ^ 0x51ed270bu) & 0xffffffu) / 16777215.0;
}

static double pulse(double seconds_like, double decay)
{
    const double speed = 3.0 + (1.0 - decay) * 40.0;
    return exp(-seconds_like * speed);
}

static void read_beat(Instance* self, double delta, double* beat, double* per_bar)
{
    NvjBeat info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (NYREXVJ_HAS_FIELD(self->host, NvjHost, get_beat) && self->host->get_beat != NULL && self->host->get_beat(self->host->context, &info) == NVJ_OK && isfinite(info.beat)) {
        *beat = info.beat < 0.0 ? 0.0 : info.beat;
        *per_bar = info.beats_per_bar >= 1u && info.beats_per_bar <= 16u ? (double)info.beats_per_bar : 4.0;
        return;
    }
    self->fallback_beat += (isfinite(delta) && delta > 0.0 ? delta : 0.0) * 2.0;
    *beat = self->fallback_beat;
    *per_bar = 4.0;
}

static int euclid_hit(int index, int steps, int pulses, int rotate)
{
    const int i = ((index + rotate) % steps + steps) % steps;
    if (pulses >= steps) {
        return 1;
    }
    return (i * pulses) % steps < pulses;
}

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    uint32_t p;
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index >= SOURCE_COUNT) {
        return NVJ_FAILED;
    }
    out->id = kSources[index].id;
    out->name = kSources[index].name;
    out->kind = NVJ_SOURCE_MODULATION;
    out->parameter_count = kSources[index].param_count;
    for (p = 0; p < kSources[index].param_count && p < NYREXVJ_PLUGIN_MAX_PARAMETERS; ++p) {
        out->parameter_names[p] = kSources[index].params[p].name;
    }
    return NVJ_OK;
}

static int32_t get_parameter_info(uint32_t source_index, uint32_t parameter_index, NvjParameterInfo* out)
{
    const ParamSpec* spec;
    uint32_t e;
    if (out == NULL || out->size < sizeof(NvjParameterInfo) || source_index >= SOURCE_COUNT || parameter_index >= kSources[source_index].param_count) {
        return NVJ_FAILED;
    }
    spec = &kSources[source_index].params[parameter_index];
    memset(out, 0, sizeof(*out));
    out->size = sizeof(*out);
    out->id = spec->id;
    out->name = spec->name;
    out->type = spec->type;
    out->minimum = spec->minimum;
    out->maximum = spec->maximum;
    out->default_number = spec->fallback;
    out->enum_count = spec->enum_count;
    for (e = 0; e < spec->enum_count; ++e) {
        out->enum_names[e] = spec->enums[e];
    }
    out->description = spec->description;
    return NVJ_OK;
}

static void* create(uint32_t source_index, const NvjHost* host)
{
    Instance* self;
    uint32_t p;
    if (host == NULL || source_index >= SOURCE_COUNT) {
        return NULL;
    }
    self = (Instance*)calloc(1, sizeof(Instance));
    if (self == NULL) {
        return NULL;
    }
    self->host = host;
    self->source = source_index;
    for (p = 0; p < kSources[source_index].param_count; ++p) {
        self->values[p] = kSources[source_index].params[p].fallback;
    }
    return self;
}

static void destroy(void* instance)
{
    free(instance);
}

static int32_t set_parameter(void* instance, uint32_t index, const NvjValue* value)
{
    Instance* self = (Instance*)instance;
    const ParamSpec* spec;
    if (self == NULL || value == NULL || index >= kSources[self->source].param_count) {
        return NVJ_FAILED;
    }
    spec = &kSources[self->source].params[index];
    if (value->type != spec->type || !isfinite(value->number) || value->number < spec->minimum || value->number > spec->maximum) {
        return NVJ_FAILED;
    }
    self->values[index] = value->number;
    return NVJ_OK;
}

static int32_t modulation(void* instance, double time, double delta, float* value)
{
    Instance* self = (Instance*)instance;
    double beat;
    double per_bar;
    double result = 0.0;
    (void)time;
    if (self == NULL || value == NULL) {
        return NVJ_FAILED;
    }
    read_beat(self, delta, &beat, &per_bar);
    switch (self->source) {
    case SOURCE_EUCLID: {
        const int steps = (int)self->values[0];
        const int pulses = (int)self->values[1];
        const int rotate = (int)self->values[2];
        const double position = beat * 4.0;
        const int64_t step = (int64_t)floor(position);
        const int index = (int)(step % steps);
        if (euclid_hit(index, steps, pulses, rotate)) {
            result = pulse(frac(position) * 0.25, self->values[3]);
        }
        break;
    }
    case SOURCE_CHANCE: {
        const double choice = self->values[0];
        const double length = choice < 0.5 ? 0.25 : (choice < 1.5 ? 0.5 : (choice < 2.5 ? 1.0 : per_bar));
        const double position = beat / length;
        const int64_t step = (int64_t)floor(position);
        if (random_at(step) < self->values[1]) {
            result = pulse(frac(position) * length, self->values[2]);
        }
        break;
    }
    case SOURCE_RATCHET: {
        const double choice = self->values[0];
        const double length = choice < 0.5 ? 2.0 : (choice < 1.5 ? per_bar : per_bar * 2.0);
        const double phase = frac(beat / length) * length;
        const double roll = 1.0;
        if (phase >= length - roll) {
            const double repeats = self->values[1];
            const double inside = (phase - (length - roll)) * repeats;
            result = pulse(frac(inside) / repeats, self->values[2]);
        }
        break;
    }
    default:
        return NVJ_FAILED;
    }
    *value = (float)(result < 0.0 ? 0.0 : (result > 1.0 ? 1.0 : result));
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
    plugin->id = "nyrexvj-euclid";
    plugin->name = "Euclid Rhythms";
    plugin->version = "1.0.0";
    plugin->source_count = SOURCE_COUNT;
    plugin->get_source = get_source;
    plugin->create = create;
    plugin->destroy = destroy;
    plugin->modulation = modulation;
    plugin->frame = NULL;
    plugin->get_parameter_info = get_parameter_info;
    plugin->set_parameter = set_parameter;
    return NVJ_OK;
}
