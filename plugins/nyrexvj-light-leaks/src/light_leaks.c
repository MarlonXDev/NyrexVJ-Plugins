#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    PARAM_AMOUNT = 0,
    PARAM_SPEED,
    PARAM_WARMTH,
    PARAM_FLASH,
    PARAM_COUNT
};

typedef struct Instance {
    const NvjHost* host;
    double values[PARAM_COUNT];
} Instance;

static const char* const kPass =
    "vec3 llTint(float warmth, float k) {\n"
    "    vec3 warm = mix(vec3(1.0, 0.35, 0.08), vec3(1.0, 0.75, 0.35), k);\n"
    "    vec3 cool = mix(vec3(0.95, 0.3, 0.6), vec3(0.45, 0.6, 1.0), k);\n"
    "    return mix(cool, warm, warmth);\n"
    "}\n"
    "vec4 pass(vec2 uv) {\n"
    "    vec4 c = texture(uPrevious, uv);\n"
    "    float amount = uParam.x;\n"
    "    float t = uTime * (0.05 + uParam.y * 0.6);\n"
    "    float aspect = uResolution.x / max(uResolution.y, 1.0);\n"
    "    vec2 p = vec2(uv.x * aspect, uv.y);\n"
    "    vec3 light = vec3(0.0);\n"
    "    for (int i = 0; i < 4; ++i) {\n"
    "        float fi = float(i);\n"
    "        vec2 centre = vec2((0.5 + 0.65 * sin(t * (0.7 + fi * 0.23) + fi * 2.1)) * aspect, 0.5 + 0.6 * cos(t * (0.5 + fi * 0.31) + fi * 1.3));\n"
    "        float radius = 0.35 + 0.2 * sin(t * 0.9 + fi);\n"
    "        float d = length((p - centre) * vec2(1.0, 1.6 - 0.2 * fi));\n"
    "        float glow = exp(-d * d / (radius * radius));\n"
    "        light += llTint(uParam.z, fract(fi * 0.37 + t * 0.05)) * glow;\n"
    "    }\n"
    "    float edge = smoothstep(0.55, 1.0, max(abs(uv.x - 0.5), abs(uv.y - 0.5)) * 2.0 * 0.6 + 0.4);\n"
    "    light *= 0.45 + 0.55 * edge;\n"
    "    float flash = exp(-fract(uBeat) * 7.0) * uParam.w;\n"
    "    light *= amount * (1.5 + flash * 1.5);\n"
    "    vec3 straight = c.a > 0.0001 ? c.rgb / c.a : vec3(0.0);\n"
    "    vec3 col = 1.0 - (1.0 - straight) * (1.0 - clamp(light, 0.0, 1.0));\n"
    "    return vec4(col * c.a, c.a);\n"
    "}\n";

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index != 0u) {
        return NVJ_FAILED;
    }
    out->id = "light_leaks";
    out->name = "Light Leaks";
    out->kind = NVJ_SOURCE_EFFECT_VIDEO;
    out->parameter_count = PARAM_COUNT;
    return NVJ_OK;
}

static int32_t get_parameter_info(uint32_t source_index, uint32_t parameter_index, NvjParameterInfo* out)
{
    static const char* const ids[PARAM_COUNT] = {"amount", "speed", "warmth", "flash"};
    static const char* const names[PARAM_COUNT] = {"Amount", "Speed", "Warmth", "Beat flash"};
    static const double defaults[PARAM_COUNT] = {0.6, 0.3, 0.8, 0.3};
    static const char* const descriptions[PARAM_COUNT] = {
        "How bright the light that leaks into the picture is",
        "How fast the light drifts across the picture",
        "0 gives pink and blue light, 1 gives orange and gold light",
        "The light flares up on every beat",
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
    self->values[PARAM_AMOUNT] = 0.6;
    self->values[PARAM_SPEED] = 0.3;
    self->values[PARAM_WARMTH] = 0.8;
    self->values[PARAM_FLASH] = 0.3;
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

static double beat_now(const Instance* self)
{
    NvjBeat info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (NYREXVJ_HAS_FIELD(self->host, NvjHost, get_beat) && self->host->get_beat != NULL && self->host->get_beat(self->host->context, &info) == NVJ_OK && isfinite(info.beat)) {
        return info.beat;
    }
    return 0.0;
}

static void tint(double warmth, double k, double out[3])
{
    const double warm[3] = {1.0, 0.35 + 0.4 * k, 0.08 + 0.27 * k};
    const double cool[3] = {0.95 - 0.5 * k, 0.3 + 0.3 * k, 0.6 + 0.4 * k};
    int c;
    for (c = 0; c < 3; ++c) {
        out[c] = cool[c] + (warm[c] - cool[c]) * warmth;
    }
}

static int32_t process_frame(void* instance, NvjEffectFrame* frame)
{
    enum { GRID = 32 };
    Instance* self = (Instance*)instance;
    double grid[GRID + 1][GRID + 1][3];
    double t;
    double aspect;
    double flash;
    double beat;
    int gx;
    int gy;
    uint32_t y;
    if (self == NULL || frame == NULL || frame->input == NULL || frame->output == NULL || frame->pixel_format != NVJ_PIXEL_RGBA8_STRAIGHT || frame->stride < frame->width * 4u || frame->width == 0u || frame->height == 0u) {
        return NVJ_FAILED;
    }
    t = frame->time * (0.05 + self->values[PARAM_SPEED] * 0.6);
    aspect = (double)frame->width / (double)frame->height;
    beat = beat_now(self);
    flash = exp(-(beat - floor(beat)) * 7.0) * self->values[PARAM_FLASH];
    for (gy = 0; gy <= GRID; ++gy) {
        for (gx = 0; gx <= GRID; ++gx) {
            const double u = (double)gx / GRID;
            const double v = 1.0 - (double)gy / GRID;
            const double px = u * aspect;
            double light[3] = {0.0, 0.0, 0.0};
            double edge;
            int i;
            int c;
            for (i = 0; i < 4; ++i) {
                const double cx = (0.5 + 0.65 * sin(t * (0.7 + i * 0.23) + i * 2.1)) * aspect;
                const double cy = 0.5 + 0.6 * cos(t * (0.5 + i * 0.31) + i * 1.3);
                const double radius = 0.35 + 0.2 * sin(t * 0.9 + i);
                const double dx = px - cx;
                const double dy = (v - cy) * (1.6 - 0.2 * i);
                const double glow = exp(-(dx * dx + dy * dy) / (radius * radius));
                double col[3];
                const double k = i * 0.37 + t * 0.05;
                tint(self->values[PARAM_WARMTH], k - floor(k), col);
                for (c = 0; c < 3; ++c) {
                    light[c] += col[c] * glow;
                }
            }
            edge = fabs(u - 0.5) > fabs(v - 0.5) ? fabs(u - 0.5) : fabs(v - 0.5);
            edge = edge * 1.2 + 0.4;
            edge = edge < 0.55 ? 0.0 : (edge > 1.0 ? 1.0 : (edge - 0.55) / 0.45);
            edge = edge * edge * (3.0 - 2.0 * edge);
            for (c = 0; c < 3; ++c) {
                double l = light[c] * (0.45 + 0.55 * edge) * self->values[PARAM_AMOUNT] * (1.5 + flash * 1.5);
                grid[gy][gx][c] = l < 0.0 ? 0.0 : (l > 1.0 ? 1.0 : l);
            }
        }
    }
    for (y = 0; y < frame->height; ++y) {
        const double fy = (double)y / (double)frame->height * GRID;
        const int y0 = (int)fy < GRID ? (int)fy : GRID - 1;
        const double wy = fy - y0;
        const uint8_t* in = frame->input + (size_t)y * frame->stride;
        uint8_t* out = frame->output + (size_t)y * frame->stride;
        uint32_t x;
        for (x = 0; x < frame->width; ++x) {
            const double fx = (double)x / (double)frame->width * GRID;
            const int x0 = (int)fx < GRID ? (int)fx : GRID - 1;
            const double wx = fx - x0;
            int c;
            for (c = 0; c < 3; ++c) {
                const double top = grid[y0][x0][c] + (grid[y0][x0 + 1][c] - grid[y0][x0][c]) * wx;
                const double bottom = grid[y0 + 1][x0][c] + (grid[y0 + 1][x0 + 1][c] - grid[y0 + 1][x0][c]) * wx;
                const double l = top + (bottom - top) * wy;
                const double s = in[x * 4u + (uint32_t)c] / 255.0;
                const double v = 1.0 - (1.0 - s) * (1.0 - l);
                out[x * 4u + (uint32_t)c] = (uint8_t)(v * 255.0 + 0.5);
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
    plugin->id = "nyrexvj-light-leaks";
    plugin->name = "Light Leaks";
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
