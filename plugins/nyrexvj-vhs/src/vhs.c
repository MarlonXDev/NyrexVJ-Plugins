#include "nyrexvj_plugin.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    PARAM_AMOUNT = 0,
    PARAM_TRACKING,
    PARAM_BLEED,
    PARAM_LINES,
    PARAM_COUNT
};

typedef struct Instance {
    double values[PARAM_COUNT];
} Instance;

static const char* const kPass =
    "float vhsNoise(vec2 p) {\n"
    "    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);\n"
    "}\n"
    "vec4 pass(vec2 uv) {\n"
    "    float amount = uParam.x;\n"
    "    float tracking = uParam.y;\n"
    "    float bleed = uParam.z;\n"
    "    float lines = uParam.w;\n"
    "    float t = uTime;\n"
    "    float wobble = (sin(uv.y * 30.0 + t * 3.0) * 0.0015 + sin(uv.y * 120.0 - t * 7.0) * 0.0007) * amount;\n"
    "    float bandPos = 1.0 - fract(t * 0.13);\n"
    "    float band = smoothstep(0.06, 0.0, abs(uv.y - bandPos)) * tracking;\n"
    "    float noise = vhsNoise(vec2(floor(uv.y * 240.0), floor(t * 30.0)));\n"
    "    float shift = wobble + band * (noise - 0.5) * 0.06;\n"
    "    vec2 p = vec2(uv.x + shift, uv.y);\n"
    "    float off = bleed * 0.012 * amount;\n"
    "    vec4 c = texture(uPrevious, p);\n"
    "    float r = texture(uPrevious, p + vec2(off, 0.0)).r;\n"
    "    float b = texture(uPrevious, p - vec2(off, 0.0)).b;\n"
    "    vec3 col = vec3(r, c.g, b);\n"
    "    vec3 soft = (col + texture(uPrevious, p + vec2(off * 1.5, 0.0)).rgb + texture(uPrevious, p - vec2(off * 1.5, 0.0)).rgb) / 3.0;\n"
    "    col = mix(col, soft, bleed * 0.5 * amount);\n"
    "    float scan = 1.0 - lines * amount * 0.5 * (0.5 + 0.5 * sin(uv.y * uResolution.y * 3.14159265));\n"
    "    col *= scan;\n"
    "    col += band * noise * 0.25 * amount * c.a;\n"
    "    float l = dot(col, vec3(0.299, 0.587, 0.114));\n"
    "    col = mix(col, vec3(l) * vec3(1.05, 1.0, 0.92), 0.35 * amount);\n"
    "    return vec4(min(col, vec3(c.a)), c.a);\n"
    "}\n";

static int32_t get_source(uint32_t index, NvjSourceInfo* out)
{
    if (out == NULL || out->size < sizeof(NvjSourceInfo) || index != 0u) {
        return NVJ_FAILED;
    }
    out->id = "vhs";
    out->name = "VHS";
    out->kind = NVJ_SOURCE_EFFECT_VIDEO;
    out->parameter_count = PARAM_COUNT;
    return NVJ_OK;
}

static int32_t get_parameter_info(uint32_t source_index, uint32_t parameter_index, NvjParameterInfo* out)
{
    static const char* const ids[PARAM_COUNT] = {"amount", "tracking", "bleed", "lines"};
    static const char* const names[PARAM_COUNT] = {"Amount", "Tracking", "Colour bleed", "Scanlines"};
    static const double defaults[PARAM_COUNT] = {0.8, 0.5, 0.6, 0.5};
    static const char* const descriptions[PARAM_COUNT] = {
        "How strong the whole tape look is",
        "A band of noise that runs up the picture, like a worn tape",
        "Red and blue shift apart and smear sideways",
        "Dark lines across the picture",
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
    self->values[PARAM_AMOUNT] = 0.8;
    self->values[PARAM_TRACKING] = 0.5;
    self->values[PARAM_BLEED] = 0.6;
    self->values[PARAM_LINES] = 0.5;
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

static double hash_noise(double x, double y)
{
    const double v = sin(x * 12.9898 + y * 78.233) * 43758.5453;
    return v - floor(v);
}

static double smooth_step(double edge0, double edge1, double x)
{
    double t = (x - edge0) / (edge1 - edge0);
    t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
    return t * t * (3.0 - 2.0 * t);
}

static int clampi(int value, int low, int high)
{
    return value < low ? low : (value > high ? high : value);
}

static int32_t process_frame(void* instance, NvjEffectFrame* frame)
{
    Instance* self = (Instance*)instance;
    double amount;
    double tracking;
    double bleed;
    double lines;
    double band_pos;
    uint32_t y;
    if (self == NULL || frame == NULL || frame->input == NULL || frame->output == NULL || frame->pixel_format != NVJ_PIXEL_RGBA8_STRAIGHT || frame->stride < frame->width * 4u || frame->width == 0u || frame->height == 0u) {
        return NVJ_FAILED;
    }
    amount = self->values[PARAM_AMOUNT];
    tracking = self->values[PARAM_TRACKING];
    bleed = self->values[PARAM_BLEED];
    lines = self->values[PARAM_LINES];
    band_pos = (frame->time * 0.13) - floor(frame->time * 0.13);
    for (y = 0; y < frame->height; ++y) {
        const double v = ((double)y + 0.5) / (double)frame->height;
        const double wobble = (sin((1.0 - v) * 30.0 + frame->time * 3.0) * 0.0015 + sin((1.0 - v) * 120.0 - frame->time * 7.0) * 0.0007) * amount;
        const double band = smooth_step(0.06, 0.0, fabs(v - band_pos)) * tracking;
        const double noise = hash_noise(floor((1.0 - v) * 240.0), floor(frame->time * 30.0));
        const int shift = (int)lround((wobble + band * (noise - 0.5) * 0.06) * (double)frame->width);
        const int off = (int)lround(bleed * 0.012 * amount * (double)frame->width);
        const double scan = 1.0 - lines * amount * 0.5 * (0.5 + 0.5 * sin((double)y * 3.14159265));
        const uint8_t* in = frame->input + (size_t)y * frame->stride;
        uint8_t* out = frame->output + (size_t)y * frame->stride;
        const int last = (int)frame->width - 1;
        uint32_t x;
        for (x = 0; x < frame->width; ++x) {
            const int base = clampi((int)x + shift, 0, last);
            const int right = clampi(base + off, 0, last);
            const int left = clampi(base - off, 0, last);
            double r = in[right * 4];
            double g = in[base * 4 + 1];
            double b = in[left * 4 + 2];
            const double a = in[base * 4 + 3];
            double l;
            r = r * scan + band * noise * 64.0 * amount;
            g = g * scan + band * noise * 64.0 * amount;
            b = b * scan + band * noise * 64.0 * amount;
            l = 0.299 * r + 0.587 * g + 0.114 * b;
            r = r + (l * 1.05 - r) * 0.35 * amount;
            g = g + (l - g) * 0.35 * amount;
            b = b + (l * 0.92 - b) * 0.35 * amount;
            out[x * 4u + 0u] = (uint8_t)(r < 0.0 ? 0.0 : (r > 255.0 ? 255.0 : r + 0.5));
            out[x * 4u + 1u] = (uint8_t)(g < 0.0 ? 0.0 : (g > 255.0 ? 255.0 : g + 0.5));
            out[x * 4u + 2u] = (uint8_t)(b < 0.0 ? 0.0 : (b > 255.0 ? 255.0 : b + 0.5));
            out[x * 4u + 3u] = (uint8_t)a;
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
    plugin->id = "nyrexvj-vhs";
    plugin->name = "VHS";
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
