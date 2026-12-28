// Roblox stores depth "reversed" (1 near, 0 far) in 32-bit floats, which is exact far away only when OpenGL keeps 0 to 1.
// Apple's OpenGL squeezes it into 0.5 to 1, so distant surfaces flicker through each other. Windows drivers can keep 0 to 1
// (glClipControl). Roblox's shaders undo Apple's squeeze, so that part of them is changed to match.
#include "common.h"
#include "functions.h"
#include <GL/gl.h>
#include <GL/glext.h>

static PFNGLCLIPCONTROLPROC real_clip_control;

void load_far_depth(void) {
    void *function = (void *)wglGetProcAddress("glClipControl");
    if (getenv("ROBLOX_NO_FAR_DEPTH") || (uintptr_t)function <= 3 || function == (void *)-1) {
        LOG_INFO("depth: far surfaces keep Apple's precision");
        return;
    }
    real_clip_control = function;
    LOG_INFO("depth: full precision for far surfaces");
}

// Every OpenGL context starts with Apple's way, so this runs for each new one.
void use_far_depth(void) {
    if (real_clip_control) {
        real_clip_control(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    }
}

static int overwrite(char *text, const char *old_text, const char *new_text) {
    char *place = strstr(text, old_text);
    if (!place) {
        return 0;
    }
    memcpy(place, new_text, strlen(new_text));
    return 1;
}

// Changes the text in place (each replacement has the length of the original). Returns how many places changed.
int fix_shader_depth(char *source) {
    int changed = 0, reads = 0;
    if (!real_clip_control) {
        return 0;
    }
    for (char *line = source; line && *line;) {
        char *end = strchr(line, '\n');
        if (end) {
            *end = 0;
        }
        size_t size = strlen(line);
        if (size && line[size - 1] == '\r') {
            size--;
        }
        char *start = line + strspn(line, " \t"), *read = strstr(start, " = (2.0 * tex");
        static const char write_end[] = " * 0.5) + 0.5;", read_end[] = ".x) - 1.0;";
        char *tail = line + size;
        if (!strncmp(start, "gl_FragDepth = ", 15)) {
            if (size > sizeof write_end && !strncmp(tail - (sizeof write_end - 1), write_end, sizeof write_end - 1)) {
                memcpy(tail - (sizeof write_end - 1), " * 1.0) + 0.0;", sizeof write_end - 1);
                changed++;
            } else {
                changed += overwrite(start, "0.50000011920928955078125", "0.00000010000000000000000");
            }
        } else if (read && !strncmp(start, "float ", 6) && size > sizeof read_end &&
                   !strncmp(tail - (sizeof read_end - 1), read_end, sizeof read_end - 1)) {
            memcpy(read, " = (1.0 * tex", 13);
            memcpy(tail - (sizeof read_end - 1), ".x) - 0.0;", sizeof read_end - 1);
            reads++;
        } else if (reads) {
            overwrite(start, " <= (-1.0)) ? 1.0 : ", " <= ( 0.0)) ? 1.0 : ");
        }
        if (end) {
            *end = '\n';
        }
        line = end ? end + 1 : NULL;
    }
    return changed + reads;
}
