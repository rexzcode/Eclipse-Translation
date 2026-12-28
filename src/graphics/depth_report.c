// With ROBLOX_ARM_STATS=1: writes how the app uses the depth buffer to the log (formats, tests, near and far limits).
#include "common.h"
#include "functions.h"
#include <GL/gl.h>
#include <GL/glext.h>
#include <math.h>

static void(APIENTRY *real_clear_depth)(GLdouble);
static void(APIENTRY *real_depth_func)(GLenum);
static void(APIENTRY *real_depth_range)(GLdouble, GLdouble);
static void(APIENTRY *real_polygon_offset)(GLfloat, GLfloat);
static void(APIENTRY *real_tex_storage)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
static void(APIENTRY *real_tex_image)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
static void(APIENTRY *real_buffer_storage)(GLenum, GLenum, GLsizei, GLsizei);
static void(APIENTRY *real_buffer_storage_samples)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
static void(APIENTRY *real_bind_range)(GLenum, GLuint, GLuint, GLintptr, GLsizeiptr);
static PFNGLGETBUFFERSUBDATAPROC get_buffer_data;

static int is_new(double a, double b, int kind) {
    static double seen[64][3];
    static int count;
    for (int i = 0; i < count; i++) {
        if (seen[i][0] == a && seen[i][1] == b && seen[i][2] == kind) {
            return 0;
        }
    }
    if (count == 64) {
        return 0;
    }
    seen[count][0] = a;
    seen[count][1] = b;
    seen[count++][2] = kind;
    return 1;
}

static void APIENTRY wrap_clear_depth(GLdouble value) {
    if (is_new(value, 0, 1)) {
        LOG_INFO("depth: cleared to %g", value);
    }
    real_clear_depth(value);
}

static void APIENTRY wrap_depth_func(GLenum function) {
    if (is_new(function, 0, 2)) {
        LOG_INFO("depth: test %#x", function);
    }
    real_depth_func(function);
}

static void APIENTRY wrap_depth_range(GLdouble near_value, GLdouble far_value) {
    if (is_new(near_value, far_value, 3)) {
        LOG_INFO("depth: range %g to %g", near_value, far_value);
    }
    real_depth_range(near_value, far_value);
}

static void APIENTRY wrap_polygon_offset(GLfloat factor, GLfloat units) {
    if (is_new(factor, units, 4)) {
        LOG_INFO("depth: polygon offset %g, %g", factor, units);
    }
    real_polygon_offset(factor, units);
}

static void report_format(const char *function, GLenum format, int width, int height, int samples) {
    int is_depth = (format >= GL_DEPTH_COMPONENT16 && format <= GL_DEPTH_COMPONENT32) || format == GL_DEPTH_COMPONENT ||
                   format == GL_DEPTH_STENCIL || format == GL_DEPTH24_STENCIL8 || format == GL_DEPTH_COMPONENT32F ||
                   format == GL_DEPTH32F_STENCIL8;
    if (is_depth && is_new(format, width * 65536.0 + height, 5)) {
        LOG_INFO("depth: %s format %#x, %dx%d, %d samples", function, format, width, height, samples);
    }
}

static void APIENTRY wrap_tex_storage(GLenum target, GLsizei levels, GLenum format, GLsizei width, GLsizei height) {
    report_format("glTexStorage2D", format, width, height, 1);
    real_tex_storage(target, levels, format, width, height);
}

static void APIENTRY wrap_tex_image(GLenum target, GLint level, GLint format, GLsizei width, GLsizei height,
                                    GLint border, GLenum data_format, GLenum type, const void *data) {
    report_format("glTexImage2D", (GLenum)format, width, height, 1);
    real_tex_image(target, level, format, width, height, border, data_format, type, data);
}

static void APIENTRY wrap_buffer_storage(GLenum target, GLenum format, GLsizei width, GLsizei height) {
    report_format("glRenderbufferStorage", format, width, height, 1);
    real_buffer_storage(target, format, width, height);
}

static void APIENTRY wrap_buffer_storage_samples(GLenum target, GLsizei samples, GLenum format, GLsizei width,
                                                 GLsizei height) {
    report_format("glRenderbufferStorageMultisample", format, width, height, samples);
    real_buffer_storage_samples(target, samples, format, width, height);
}

// The first 4 rows of block 0 are the camera: depth = (A * d + B) / d for a point at distance d.
static void APIENTRY wrap_bind_range(GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size) {
    static ULONGLONG next_check;
    static int count;
    real_bind_range(target, index, buffer, offset, size);
    if (target != GL_UNIFORM_BUFFER || index || size < 64 || count >= 60) {
        return;
    }
    ULONGLONG now = GetTickCount64();
    if (now < next_check) {
        return;
    }
    next_check = now + 250;
    float m[4][4] = {{0}};
    get_buffer_data(target, offset, sizeof m, m);
    double length = m[3][0] * m[3][0] + m[3][1] * m[3][1] + m[3][2] * m[3][2];
    if (length < 0.5) {
        return;
    }
    double a = (m[2][0] * m[3][0] + m[2][1] * m[3][1] + m[2][2] * m[3][2]) / length, b = m[2][3] - a * m[3][3];
    if (is_new(floor(a * 1e4), floor(b * 1e3), 6)) {
        count++;
        LOG_INFO("depth: camera A %.8f B %.6f: depth -1 at %g, 0 at %g, 1 at %g", a, b, -b / (a + 1), -b / a, -b / (a - 1));
    }
}

void install_depth_report(void **functions, int (*find_function)(const char *)) {
    if (!getenv("ROBLOX_ARM_STATS")) {
        return;
    }
    const struct {
        const char *name;
        void *wrap, *real;
    } wraps[] = {{"glClearDepth", wrap_clear_depth, &real_clear_depth},
                 {"glDepthFunc", wrap_depth_func, &real_depth_func},
                 {"glDepthRange", wrap_depth_range, &real_depth_range},
                 {"glPolygonOffset", wrap_polygon_offset, &real_polygon_offset},
                 {"glTexStorage2D", wrap_tex_storage, &real_tex_storage},
                 {"glTexImage2D", wrap_tex_image, &real_tex_image},
                 {"glRenderbufferStorage", wrap_buffer_storage, &real_buffer_storage},
                 {"glRenderbufferStorageMultisample", wrap_buffer_storage_samples, &real_buffer_storage_samples},
                 {"glBindBufferRange", wrap_bind_range, &real_bind_range}};
    get_buffer_data = (void *)functions[find_function("glGetBufferSubData")];
    for (size_t i = 0; i < sizeof wraps / sizeof *wraps; i++) {
        int k = find_function(wraps[i].name);
        *(void **)wraps[i].real = functions[k];
        functions[k] = wraps[i].wrap;
    }
}
