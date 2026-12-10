#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    SOURCE_PULSE = 0,
    SOURCE_OFFBEAT,
    SOURCE_GATE,
    SOURCE_BUILD,
    SOURCE_RANDOM,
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
    const char* unit;
    const char* description;
} ParamSpec;

typedef struct SourceSpec {
    const char* id;
    const char* name;
    uint32_t param_count;
    ParamSpec params[3];
} SourceSpec;

static const SourceSpec kSources[SOURCE_COUNT] = {
    {"pulse", "Beat Pulse", 2u, {
        {"every", "Every", NVJ_PARAM_ENUM, 0.0, 3.0, 1.0, 4u, {"Half beat", "Beat", "Two beats", "Bar"}, NULL, "How often the pulse fires"},
        {"decay", "Decay", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.5, 0u, {NULL}, NULL, "How fast the pulse falls back to zero"},
    }},
    {"offbeat", "Offbeat", 1u, {
        {"decay", "Decay", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.4, 0u, {NULL}, NULL, "How fast the pulse between the beats falls back"},
    }},
    {"gate", "Step Gate", 2u, {
        {"steps", "Steps", NVJ_PARAM_ENUM, 0.0, 2.0, 1.0, 3u, {"Quarter notes", "Eighth notes", "Sixteenth notes"}, NULL, "The length of one step"},
        {"length", "Length", NVJ_PARAM_FLOAT, 0.05, 0.95, 0.5, 0u, {NULL}, NULL, "How much of each step the gate is open"},
    }},
    {"build", "Build-up", 2u, {
        {"bars", "Bars", NVJ_PARAM_ENUM, 0.0, 3.0, 1.0, 4u, {"4 bars", "8 bars", "16 bars", "32 bars"}, NULL, "How long one rise takes before it starts again"},
        {"curve", "Curve", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.5, 0u, {NULL}, NULL, "0 rises evenly, 1 rises late and steep"},
    }},
    {"random", "Random Step", 2u, {
        {"every", "Every", NVJ_PARAM_ENUM, 0.0, 3.0, 1.0, 4u, {"Half beat", "Beat", "Two beats", "Bar"}, NULL, "How often a new random value is picked"},
        {"glide", "Glide", NVJ_PARAM_FLOAT, 0.0, 1.0, 0.0, 0u, {NULL}, NULL, "0 jumps, 1 glides to the next value"},
    }},
};

typedef struct Instance {
    const NvjHost* host;
    uint32_t source;
    double values[3];
    double fallback_beat;
} Instance;

static double clamp01(double value)
{
    if (!(value > 0.0)) {
        return 0.0;
    }
    return value > 1.0 ? 1.0 : value;
}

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
    return (double)(hash32((uint32_t)(step & 0xffffffff) ^ 0x9e3779b9u) & 0xffffffu) / 16777215.0;
}

static void read_beat(Instance* self, double delta, double* beat, double* per_bar)
{
    NvjBeat info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (NYREXVJ_HAS_FIELD(self->host, NvjHost, get_beat) && self->host->get_beat != NULL && self->host->get_beat(self->host->context, &info) == NVJ_OK && isfinite(info.beat)) {
        *beat = info.beat;
        *per_bar = info.beats_per_bar >= 1u && info.beats_per_bar <= 16u ? (double)info.beats_per_bar : 4.0;
        return;
    }
    self->fallback_beat += (isfinite(delta) && delta > 0.0 ? delta : 0.0) * 2.0;
    *beat = self->fallback_beat;
    *per_bar = 4.0;
}

static double every_beats(double choice, double per_bar)
{
    switch ((int)choice) {
    case 0:
        return 0.5;
    case 2:
        return 2.0;
    case 3:
        return per_bar;
    default:
        return 1.0;
    }
}

static double pulse(double phase, double decay)
{
    const double speed = 2.0 + (1.0 - decay) * 30.0;
    return exp(-phase * speed);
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
    out->unit = spec->unit;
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
    if (beat < 0.0) {
        beat = 0.0;
    }
    switch (self->source) {
    case SOURCE_PULSE: {
        const double length = every_beats(self->values[0], per_bar);
        result = pulse(frac(beat / length) * length, self->values[1]);
        break;
    }
    case SOURCE_OFFBEAT:
        result = pulse(frac(beat + 0.5), self->values[0]);
        break;
    case SOURCE_GATE: {
        const double steps_per_beat = self->values[0] < 0.5 ? 1.0 : (self->values[0] < 1.5 ? 2.0 : 4.0);
        result = frac(beat * steps_per_beat) < self->values[1] ? 1.0 : 0.0;
        break;
    }
    case SOURCE_BUILD: {
        const double bars = self->values[0] < 0.5 ? 4.0 : (self->values[0] < 1.5 ? 8.0 : (self->values[0] < 2.5 ? 16.0 : 32.0));
        const double phase = frac(beat / (bars * per_bar));
        result = pow(phase, 1.0 + self->values[1] * 4.0);
        break;
    }
    case SOURCE_RANDOM: {
        const double length = every_beats(self->values[0], per_bar);
        const double steps = beat / length;
        const int64_t step = (int64_t)floor(steps);
        const double from = random_at(step - 1);
        const double to = random_at(step);
        const double glide = self->values[1];
        const double t = glide > 0.001 ? clamp01(frac(steps) / glide) : 1.0;
        const double smooth = t * t * (3.0 - 2.0 * t);
        result = from + (to - from) * smooth;
        break;
    }
    default:
        return NVJ_FAILED;
    }
    *value = (float)clamp01(result);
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
    plugin->id = "nyrexvj-beat-patterns";
    plugin->name = "Beat Patterns";
    plugin->version = "1.0.1";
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
