// Graphics functions with more than 8 arguments, called from ARM code. Everything is drawn into hidden buffers.
typedef unsigned int U; typedef unsigned char B;
int printf(const char *, ...); void exit(int); void *memset(void *, int, unsigned long);
int CGLChoosePixelFormat(const int *, void **, int *); int CGLCreateContext(void *, void *, void **); int CGLSetCurrentContext(void *);
void glGenFramebuffers(int, U *); void glBindFramebuffer(U, U); void glGenTextures(int, U *); void glBindTexture(U, U);
void glTexImage2D(U, int, int, int, int, int, U, U, const void *); void glTexSubImage2D(U, int, int, int, int, int, U, U, const void *);
void glTexImage3D(U, int, int, int, int, int, int, U, U, const void *); void glTexSubImage3D(U, int, int, int, int, int, int, int, U, U, const void *);
void glCopyTexSubImage3D(U, int, int, int, int, int, int, int, int); void glCompressedTexSubImage3D(U, int, int, int, int, int, int, int, U, int, const void *);
void glCompressedTexImage3D(U, int, U, int, int, int, int, int, const void *);
void glGetTexImage(U, int, U, U, void *); void glFramebufferTexture2D(U, U, U, U, int); void glTexParameteri(U, U, int);
void glBlitFramebuffer(int, int, int, int, int, int, int, int, U, U); void glClearBufferfv(U, int, const float *); void glClearBufferfi(U, int, float, int);
void glReadPixels(int, int, int, int, U, U, void *); U glGetError(void); void glFinish(void); U glCheckFramebufferStatus(U);
U glCreateShader(U); void glShaderSource(U, int, const char **, const int *); void glCompileShader(U); U glCreateProgram(void); void glAttachShader(U, U);
void glLinkProgram(U); void glUseProgram(U); int glGetUniformLocation(U, const char *); void glUniform1f(int, float); void glGetProgramiv(U, U, int *);
void glGenVertexArrays(int, U *); void glBindVertexArray(U); void glDrawArrays(U, int, int); void glEnable(U); void glDepthFunc(U); void glViewport(int, int, int, int);
static int passed, total;
static U program(const char *vertex, const char *fragment) {
    U p = glCreateProgram(), v = glCreateShader(0x8B31), f = glCreateShader(0x8B30); int ok = 0;
    glShaderSource(v, 1, &vertex, 0); glCompileShader(v); glShaderSource(f, 1, &fragment, 0); glCompileShader(f);
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p); glGetProgramiv(p, 0x8B82, &ok); return ok ? p : 0;
}
static void check(const char *name, int ok) { U e = glGetError(); total++; passed += ok && !e; printf("%s %s (error %x)\n", ok && !e ? "ok    " : "FAILED", name, e); }
static int is(const B *p, int r, int g, int b, int a) { return p[0] == r && p[1] == g && p[2] == b && p[3] == a; }
static B big[8 * 8 * 4 * 4], out[8 * 8 * 4 * 4];
int main(void) {
    int attributes[] = {99, 0x3200, 8, 24, 0}, n; void *format = 0, *context = 0;
    CGLChoosePixelFormat(attributes, &format, &n); CGLCreateContext(format, 0, &context); CGLSetCurrentContext(context);
    printf("context %d\n", context != 0); while (glGetError()) ;
    U t[2], f[2], a[2]; glGenTextures(2, t); glGenFramebuffers(2, f); glGenTextures(2, a);
    for (int i = 0; i < 2; i++) {
        glBindTexture(0x0DE1, t[i]); glTexImage2D(0x0DE1, 0, 0x8058, 8, 8, 0, 0x1908, 0x1401, 0); glTexParameteri(0x0DE1, 0x2801, 0x2600);
        glBindFramebuffer(0x8D40, f[i]); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, t[i], 0);
    }
    check("two pictures to draw into", glCheckFramebufferStatus(0x8D40) == 0x8CD5);
    float red[] = {1, 0, 0, 1}, blue[] = {0, 0, 1, 1};
    glBindFramebuffer(0x8D40, f[0]); glClearBufferfv(0x1800, 0, red); glBindFramebuffer(0x8D40, f[1]); glClearBufferfv(0x1800, 0, blue);
    glBindFramebuffer(0x8CA8, f[0]); glBindFramebuffer(0x8CA9, f[1]); glBlitFramebuffer(0, 0, 8, 8, 0, 0, 4, 4, 0x4000, 0x2600);
    glBindFramebuffer(0x8CA8, f[1]); glReadPixels(0, 0, 8, 8, 0x1908, 0x1401, out);
    check("glBlitFramebuffer copies a picture", is(out, 255, 0, 0, 255) && is(out + 4 * (8 * 7 + 7), 0, 0, 255, 255));
    memset(big, 77, sizeof big); glBindTexture(0x0DE1, t[0]); glTexSubImage2D(0x0DE1, 0, 2, 2, 4, 4, 0x1908, 0x1401, big); memset(out, 0, sizeof out); glGetTexImage(0x0DE1, 0, 0x1908, 0x1401, out);
    check("glTexSubImage2D", is(out, 255, 0, 0, 255) && is(out + 4 * (8 * 3 + 3), 77, 77, 77, 77));
    glBindTexture(0x8C1A, a[0]); memset(big, 9, sizeof big); glTexImage3D(0x8C1A, 0, 0x8058, 8, 8, 4, 0, 0x1908, 0x1401, big); memset(out, 0, sizeof out); glGetTexImage(0x8C1A, 0, 0x1908, 0x1401, out);
    check("glTexImage3D", is(out + 4 * (64 * 3 + 5), 9, 9, 9, 9));
    memset(big, 55, sizeof big); glTexSubImage3D(0x8C1A, 0, 0, 0, 2, 8, 8, 1, 0x1908, 0x1401, big); glGetTexImage(0x8C1A, 0, 0x1908, 0x1401, out);
    check("glTexSubImage3D changes one layer", is(out + 4 * 64, 9, 9, 9, 9) && is(out + 4 * 64 * 2, 55, 55, 55, 55) && is(out + 4 * 64 * 3, 9, 9, 9, 9));
    glBindFramebuffer(0x8CA8, f[1]); glCopyTexSubImage3D(0x8C1A, 0, 0, 0, 1, 0, 0, 8, 8); glGetTexImage(0x8C1A, 0, 0x1908, 0x1401, out);
    check("glCopyTexSubImage3D", is(out + 4 * 64, 255, 0, 0, 255) && is(out + 4 * 127, 0, 0, 255, 255));
    glBindTexture(0x8C1A, a[1]); memset(big, 0, sizeof big); glCompressedTexImage3D(0x8C1A, 0, 0x83F1, 8, 8, 2, 0, 64, big);
    check("glCompressedTexImage3D", 1);
    for (int i = 0; i < 32; i += 8) memset(big + i, 255, 4);  // opaque white
    glCompressedTexSubImage3D(0x8C1A, 0, 0, 0, 1, 8, 8, 1, 0x83F1, 32, big); glGetTexImage(0x8C1A, 0, 0x1908, 0x1401, out);
    check("glCompressedTexSubImage3D", is(out + 4 * 64, 255, 255, 255, 255) && !is(out, 255, 255, 255, 255));
    // Depth as Roblox stores it: 0.1 / distance, 32-bit floats, bigger is nearer. The nearer surface is drawn first.
    U depth, target, picture, vao; float d[64]; glGenTextures(1, &depth); glBindTexture(0x0DE1, depth);
    glTexImage2D(0x0DE1, 0, 0x8CAC, 8, 8, 0, 0x1902, 0x1406, 0); glTexParameteri(0x0DE1, 0x2801, 0x2600);
    glGenFramebuffers(1, &target); glBindFramebuffer(0x8D40, target); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, t[1], 0);
    glFramebufferTexture2D(0x8D40, 0x8D00, 0x0DE1, depth, 0); glGenVertexArrays(1, &vao); glBindVertexArray(vao); glViewport(0, 0, 8, 8);
    U p = program("#version 150\nuniform float far;\nvoid main() { vec2 a = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4.0 - 1.0; gl_Position = vec4(a * far, 0.1, far); }\n",
                  "#version 150\nuniform float far;\nout vec4 color;\nvoid main() { color = vec4(far < 2000.0 ? 1.0 : 0.0, 0.0, 0.0, 1.0); }\n");
    float none = 0; glClearBufferfv(0x1801, 0, &none); glEnable(0x0B71); glDepthFunc(0x206); glUseProgram(p);
    glUniform1f(glGetUniformLocation(p, "far"), 1999.9f); glDrawArrays(4, 0, 3); glUniform1f(glGetUniformLocation(p, "far"), 2000.0f); glDrawArrays(4, 0, 3);
    glReadPixels(0, 0, 8, 8, 0x1908, 0x1401, out); glReadPixels(0, 0, 8, 8, 0x1902, 0x1406, d); printf("depth %.9f, color %d\n", d[27], out[27 * 4]);
    check("surfaces 0.1 apart at distance 2000 stay in order", p && out[27 * 4] == 255 && d[27] > 0.0000499f && d[27] < 0.0000501f);
    U w = program("#version 150\nvoid main() { gl_Position = vec4(vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4.0 - 1.0, 0.0, 1.0); }\n",
                  "#version 150\nout vec4 color;\nvoid main()\n{\n    color = vec4(1.0);\n    gl_FragDepth = (clamp(0.25, 0.0, 1.0) * 0.5) + 0.5;\n}\n");
    glDepthFunc(0x207); glUseProgram(w); glDrawArrays(4, 0, 3); glReadPixels(0, 0, 8, 8, 0x1902, 0x1406, d);
    check("a shader that writes depth", w && d[27] == 0.25f);
    glBindFramebuffer(0x8D40, f[0]); glBindTexture(0x0DE1, depth); glDepthFunc(0x207);
    U r = program("#version 150\nvoid main() { gl_Position = vec4(vec2(gl_VertexID & 1, gl_VertexID >> 1) * 4.0 - 1.0, 0.0, 1.0); }\n",
                  "#version 150\nuniform sampler2D T;\nout vec4 color;\nvoid main()\n{\n    float _1 = (2.0 * texture(T, vec2(0.5)).x) - 1.0;\n    color = vec4((_1 <= (-1.0)) ? 1.0 : _1);\n}\n");
    glUseProgram(r); glDrawArrays(4, 0, 3); glReadPixels(0, 0, 8, 8, 0x1908, 0x1401, out);
    check("a shader that reads depth", r && out[27 * 4] == 64);
    printf("%d of %d checks passed\n", passed, total); exit(passed != total);
}
