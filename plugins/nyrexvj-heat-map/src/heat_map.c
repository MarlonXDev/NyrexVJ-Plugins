#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    PARAM_PALETTE = 0,
    PARAM_CONTRAST,
    PARAM_DRIFT,
    PARAM_MIX,
    PARAM_COUNT
};

enum {
    PALETTE_COUNT = 5
};

typedef struct Instance {
    double values[PARAM_COUNT];
} Instance;

static const float kStops[PALETTE_COUNT][4][3] = {
    {{0.02f, 0.0f, 0.12f}, {0.55f, 0.0f, 0.6f}, {1.0f, 0.45f, 0.0f}, {1.0f, 1.0f, 0.85f}},
    {{0.0f, 0.03f, 0.0f}, {0.05f, 0.35f, 0.05f}, {0.35f, 0.9f, 0.3f}, {0.9f, 1.0f, 0.85f}},
    {{0.08f, 0.02f, 0.2f}, {0.75f, 0.1f, 0.35f}, {1.0f, 0.55f, 0.25f}, {1.0f, 0.92f, 0.6f}},
    {{0.0f, 0.02f, 0.1f}, {0.0f, 0.3f, 0.6f}, {0.4f, 0.85f, 1.0f}, {0.95f, 1.0f, 1.0f}},
    {{0.06f, 0.03f, 0.0f}, {0.45f, 0.25f, 0.02f}, {0.95f, 0.7f, 0.2f}, {1.0f, 0.97f, 0.8f}},
};

static const char* const kPass =
    "vec3 hmStop(int p, int i) {\n"
    "    if (p == 0) { if (i == 0) return vec3(0.02, 0.0, 0.12); if (i == 1) return vec3(0.55, 0.0, 0.6); if (i == 2) return vec3(1.0, 0.45, 0.0); return vec3(1.0, 1.0, 0.85); }\n"
    "    if (p == 1) { if (i == 0) return vec3(0.0, 0.03, 0.0); if (i == 1) return vec3(0.05, 0.35, 0.05); if (i == 2) return vec3(0.35, 0.9, 0.3); return vec3(0.9, 1.0, 0.85); }\n"
    "    if (p == 2) { if (i == 0) return vec3(0.08, 0.02, 0.2); if (i == 1) return vec3(0.75, 0.1, 0.35); if (i == 2) return vec3(1.0, 0.55, 0.25); return vec3(1.0, 0.92, 0.6); }\n"
    "    if (p == 3) { if (i == 0) return vec3(0.0, 0.02, 0.1); if (i == 1) return vec3(0.0, 0.3, 0.6); if (i == 2) return vec3(0.4, 0.85, 1.0); return vec3(0.95, 1.0, 1.0); }\n"
    "    if (i == 0) return vec3(0.06, 0.03, 0.0); if (i == 1) return vec3(0.45, 0.25, 0.02); if (i == 2) return vec3(0.95, 0.7, 0.2); return vec3(1.0, 0.97, 0.8);\n"
    "}\n"
    "vec3 hmPalette(int p, float t) {\n"
    "    t = clamp(t, 0.0, 1.0) * 3.0;\n"
    "    int i = int(min(floor(t), 2.0));\n"
    "    return mix(hmStop(p, i), hmStop(p, i + 1), t - float(i));\n"
    "}\n"
    "vec4 pass(vec2 uv) {\n"
    "    vec4 c = texture(uPrevious, uv);\n"
    "    int palette = int(min(floor(uParam.x * 5.0), 4.0));\n"
    "    float contrast = 0.5 + uParam.y * 2.5;\n"
    "    vec3 straight = c.a > 0.0001 ? c.rgb / c.a : vec3(0.0);\n"
    "    float l = dot(straight, vec3(0.299, 0.587, 0.114));\n"
    "    l = clamp((l - 0.5) * contrast + 0.5, 0.0, 1.0);\n"
    "    l = fract(l + uTime * uParam.z * 0.25);\n"
    "    if (uParam.z < 0.001) l = clamp((dot(straight, vec3(0.299, 0.587, 0.114)) - 0.5) * contrast + 0.5, 0.0, 1.0);\n"
    "    vec3 mapped = hmPalette(palette, l);\n"
    "    vec3 col = mix(straight, mapped, uParam.w);\n"
    "    return vec4(col * c.a, c.a);\n"
    "}\n";

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index != 0u) {
        return NVJ_FAILED;
    }
    out->id = "heat_map";
    out->name = "Heat Map";
    out->kind = NVJ_SOURCE_EFFECT_VIDEO;
    out->parameter_count = PARAM_COUNT;
    return NVJ_OK;
}

static int32_t get_parameter_info(uint32_t source_index, uint32_t parameter_index, NvjParameterInfo* out)
{
    static const char* const ids[PARAM_COUNT] = {"palette", "contrast", "drift", "mix"};
    static const char* const names[PARAM_COUNT] = {"Palette", "Contrast", "Drift", "Mix"};
    static const double defaults[PARAM_COUNT] = {0.0, 0.4, 0.0, 1.0};
    static const char* const descriptions[PARAM_COUNT] = {
        "Thermal, Night vision, Sunset, Ice or Gold, from left to right",
        "Spreads the dark and bright parts further apart",
        "Lets the colours run through the picture over time",
        "0 shows the picture as it is, 1 shows only the colour map",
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
    self->values[PARAM_PALETTE] = 0.0;
    self->values[PARAM_CONTRAST] = 0.4;
    self->values[PARAM_DRIFT] = 0.0;
    self->values[PARAM_MIX] = 1.0;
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

static int32_t process_frame(void* instance, NvjEffectFrame* frame)
{
    Instance* self = (Instance*)instance;
    float table[256][3];
    int palette;
    double contrast;
    double shift;
    double mix;
    int i;
    uint32_t y;
    if (self == NULL || frame == NULL || frame->input == NULL || frame->output == NULL || frame->pixel_format != NVJ_PIXEL_RGBA8_STRAIGHT || frame->stride < frame->width * 4u || frame->width == 0u || frame->height == 0u) {
        return NVJ_FAILED;
    }
    palette = (int)floor(self->values[PARAM_PALETTE] * 5.0);
    palette = palette < 0 ? 0 : (palette > PALETTE_COUNT - 1 ? PALETTE_COUNT - 1 : palette);
    contrast = 0.5 + self->values[PARAM_CONTRAST] * 2.5;
    shift = self->values[PARAM_DRIFT] > 0.001 ? frame->time * self->values[PARAM_DRIFT] * 0.25 : 0.0;
    mix = self->values[PARAM_MIX];
    for (i = 0; i < 256; ++i) {
        double l = ((double)i / 255.0 - 0.5) * contrast + 0.5;
        double t;
        int stop;
        int c;
        l = l < 0.0 ? 0.0 : (l > 1.0 ? 1.0 : l);
        if (self->values[PARAM_DRIFT] > 0.001) {
            l = l + shift - floor(l + shift);
        }
        t = l * 3.0;
        stop = (int)floor(t);
        stop = stop > 2 ? 2 : stop;
        for (c = 0; c < 3; ++c) {
            const float a = kStops[palette][stop][c];
            const float b = kStops[palette][stop + 1][c];
            table[i][c] = (float)(a + (b - a) * (t - stop)) * 255.0f;
        }
    }
    for (y = 0; y < frame->height; ++y) {
        const uint8_t* in = frame->input + (size_t)y * frame->stride;
        uint8_t* out = frame->output + (size_t)y * frame->stride;
        uint32_t x;
        for (x = 0; x < frame->width; ++x) {
            const uint8_t* p = in + x * 4u;
            const int l = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
            int c;
            for (c = 0; c < 3; ++c) {
                const double v = p[c] + (table[l][c] - p[c]) * mix;
                out[x * 4u + (uint32_t)c] = (uint8_t)(v < 0.0 ? 0.0 : (v > 255.0 ? 255.0 : v + 0.5));
            }
            out[x * 4u + 3u] = p[3];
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
    plugin->id = "nyrexvj-heat-map";
    plugin->name = "Heat Map";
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
