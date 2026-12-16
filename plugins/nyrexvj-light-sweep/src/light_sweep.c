#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    PARAM_WIDTH = 0,
    PARAM_BRIGHTNESS,
    PARAM_DIRECTION,
    PARAM_LENGTH,
    PARAM_COUNT
};

typedef struct Instance {
    const NvjHost* host;
    double values[PARAM_COUNT];
} Instance;

static const char* const kPass =
    "float lsLength(float v) {\n"
    "    if (v < 0.25) return 1.0;\n"
    "    if (v < 0.5) return 2.0;\n"
    "    if (v < 0.75) return 4.0;\n"
    "    return 8.0;\n"
    "}\n"
    "vec4 pass(vec2 uv) {\n"
    "    vec4 c = texture(uPrevious, uv);\n"
    "    float width = 0.02 + uParam.x * 0.3;\n"
    "    float phase = fract(uBeat / lsLength(uParam.w));\n"
    "    float d;\n"
    "    if (uParam.z < 0.25) d = uv.x;\n"
    "    else if (uParam.z < 0.5) d = 1.0 - uv.y;\n"
    "    else if (uParam.z < 0.75) d = (uv.x + 1.0 - uv.y) * 0.5;\n"
    "    else d = length((uv - 0.5) * vec2(uResolution.x / max(uResolution.y, 1.0), 1.0)) * 1.1;\n"
    "    float pos = phase * (1.0 + width * 2.0) - width;\n"
    "    float band = smoothstep(width, 0.0, abs(d - pos));\n"
    "    vec3 straight = c.a > 0.0001 ? c.rgb / c.a : vec3(0.0);\n"
    "    vec3 col = straight + band * uParam.y * 0.55 * (0.35 + straight);\n"
    "    return vec4(clamp(col, 0.0, 1.0) * c.a, c.a);\n"
    "}\n";

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index != 0u) {
        return NVJ_FAILED;
    }
    out->id = "light_sweep";
    out->name = "Light Sweep";
    out->kind = NVJ_SOURCE_EFFECT_VIDEO;
    out->parameter_count = PARAM_COUNT;
    return NVJ_OK;
}

static int32_t get_parameter_info(uint32_t source_index, uint32_t parameter_index, NvjParameterInfo* out)
{
    static const char* const ids[PARAM_COUNT] = {"width", "brightness", "direction", "length"};
    static const char* const names[PARAM_COUNT] = {"Width", "Brightness", "Direction", "Length"};
    static const double defaults[PARAM_COUNT] = {0.3, 0.7, 0.0, 0.3};
    static const char* const descriptions[PARAM_COUNT] = {
        "How wide the band of light is",
        "How bright the band makes the picture",
        "Left to right, top to bottom, diagonal or from the middle outwards",
        "One sweep takes 1, 2, 4 or 8 beats",
    };
    if (out == NULL || out->size < sizeof(NvjParameterInfo) || source_index != 0u || parameter_index >= PARAM_COUNT) {
        return NVJ_FAILED;
    }
    memset(out, 0, sizeof(*out));
    out->size = sizeof(*out);
    out->id = ids[parameter_index];
    out->name = names[parameter_index];
    out->type = NVJ_PARAM_FLOAT;
    out->minimum = 0.0;
    out->maximum = 1.0;
    out->default_number = defaults[parameter_index];
    out->description = descriptions[parameter_index];
    return NVJ_OK;
}

static int32_t describe_gpu_effect(uint32_t source_index, NvjGpuEffect* out)
{
    if (out == NULL || out->size < sizeof(NvjGpuEffect) || source_index != 0u) {
        return NVJ_FAILED;
    }
    out->pass_count = 1u;
    out->passes[0].fragment = kPass;
    out->passes[0].scale = 1.0f;
    out->passes[0].flags = 0u;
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
    self->values[PARAM_WIDTH] = 0.3;
    self->values[PARAM_BRIGHTNESS] = 0.7;
    self->values[PARAM_DIRECTION] = 0.0;
    self->values[PARAM_LENGTH] = 0.3;
    return self;
}

static void destroy(void* instance)
{
    free(instance);
}

static int32_t set_parameter(void* instance, uint32_t index, const NvjValue* value)
{
    Instance* self = (Instance*)instance;
    if (self == NULL || value == NULL || index >= PARAM_COUNT || value->type != NVJ_PARAM_FLOAT || !(value->number >= 0.0 && value->number <= 1.0)) {
        return NVJ_FAILED;
    }
    self->values[index] = value->number;
    return NVJ_OK;
}

static double beat_now(const Instance* self, double time)
{
    NvjBeat info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (NYREXVJ_HAS_FIELD(self->host, NvjHost, get_beat) && self->host->get_beat != NULL && self->host->get_beat(self->host->context, &info) == NVJ_OK && isfinite(info.beat)) {
        return info.beat;
    }
    return time * 2.0;
}

static int32_t process_frame(void* instance, NvjEffectFrame* frame)
{
    Instance* self = (Instance*)instance;
    double width;
    double length;
    double phase;
    double pos;
    double aspect;
    int direction;
    uint32_t y;
    if (self == NULL || frame == NULL || frame->input == NULL || frame->output == NULL || frame->pixel_format != NVJ_PIXEL_RGBA8_STRAIGHT || frame->stride < frame->width * 4u || frame->width == 0u || frame->height == 0u) {
        return NVJ_FAILED;
    }
    width = 0.02 + self->values[PARAM_WIDTH] * 0.3;
    length = self->values[PARAM_LENGTH] < 0.25 ? 1.0 : (self->values[PARAM_LENGTH] < 0.5 ? 2.0 : (self->values[PARAM_LENGTH] < 0.75 ? 4.0 : 8.0));
    phase = beat_now(self, frame->time) / length;
    phase -= floor(phase);
    pos = phase * (1.0 + width * 2.0) - width;
    direction = self->values[PARAM_DIRECTION] < 0.25 ? 0 : (self->values[PARAM_DIRECTION] < 0.5 ? 1 : (self->values[PARAM_DIRECTION] < 0.75 ? 2 : 3));
    aspect = (double)frame->width / (double)frame->height;
    for (y = 0; y < frame->height; ++y) {
        const double v = ((double)y + 0.5) / (double)frame->height;
        const uint8_t* in = frame->input + (size_t)y * frame->stride;
        uint8_t* out = frame->output + (size_t)y * frame->stride;
        uint32_t x;
        for (x = 0; x < frame->width; ++x) {
            const double u = ((double)x + 0.5) / (double)frame->width;
            double d;
            double band;
            int c;
            if (direction == 0) {
                d = u;
            } else if (direction == 1) {
                d = v;
            } else if (direction == 2) {
                d = (u + v) * 0.5;
            } else {
                const double dx = (u - 0.5) * aspect;
                const double dy = v - 0.5;
                d = sqrt(dx * dx + dy * dy) * 1.1;
            }
            band = 1.0 - fabs(d - pos) / width;
            band = band < 0.0 ? 0.0 : band;
            band = band * band * (3.0 - 2.0 * band);
            for (c = 0; c < 3; ++c) {
                const double s = in[x * 4u + (uint32_t)c] / 255.0;
                double value = s + band * self->values[PARAM_BRIGHTNESS] * 0.55 * (0.35 + s);
                value = value > 1.0 ? 1.0 : value;
                out[x * 4u + (uint32_t)c] = (uint8_t)(value * 255.0 + 0.5);
            }
            out[x * 4u + 3u] = in[x * 4u + 3u];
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
    plugin->api_minor = NYREXVJ_PLUGIN_API_MINOR;
    plugin->id = "nyrexvj-light-sweep";
    plugin->name = "Light Sweep";
    plugin->version = "1.0.0";
    plugin->source_count = 1u;
    plugin->get_source = get_source;
    plugin->create = create;
    plugin->destroy = destroy;
    plugin->modulation = NULL;
    plugin->frame = NULL;
    plugin->get_parameter_info = get_parameter_info;
    plugin->set_parameter = set_parameter;
    plugin->sync_update = NULL;
    plugin->process_frame = process_frame;
    plugin->describe_gpu_effect = describe_gpu_effect;
    return NVJ_OK;
}
