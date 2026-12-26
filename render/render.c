// SPDX-License-Identifier: MPL-2.0
#include "render.h"
#include "gl.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_MESHES 32
#define MAX_VERTICES 65536
#define MAX_DRAWS 1024

static struct { GLuint array; GLsizei count; } meshes[MAX_MESHES];
static uint32_t mesh_count;
static GLuint program;
static GLint u_clip, u_model, u_tint, u_eye, u_sun, u_sky;
static const float SKY[3] = {0.62f, 0.76f, 0.88f};

static const char *VERTEX = SHADER_HEADER
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec3 color;\n"
    "uniform mat4 clip, model; uniform vec3 tint;\n"
    "out vec3 v_at, v_normal, v_color;\n"
    "void main() {\n"
    "  vec4 world = model * vec4(at, 1.0);\n"
    "  v_at = world.xyz; v_normal = mat3(model) * normal; v_color = color * tint;\n"
    "  gl_Position = clip * world;\n"
    "}\n";
static const char *FRAGMENT = SHADER_HEADER
    "in vec3 v_at, v_normal, v_color; uniform vec3 eye, sun, sky; out vec4 result;\n"
    "void main() {\n"
    "  vec3 n = normalize(v_normal);\n"
    "  float light = max(dot(n, sun), 0.0) * 0.75 + mix(0.22, 0.38, n.y * 0.5 + 0.5);\n"
    "  float haze = smoothstep(18.0, 42.0, distance(eye, v_at));\n"
    "  result = vec4(mix(v_color * light, sky, haze), 1.0);\n"
    "}\n";

int render_trapped(const char *where, char *error, int size) {
    int32_t code = blood_last_trap_code();
    if (code) snprintf(error, size, "trap %d in %s", (int)code, where);
    return code != 0;
}

static int attach(GLenum kind, const char *text, char *error, int size) {
    GLuint shader = glCreateShader(kind);
    glShaderSource(shader, 1, &text, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) glGetShaderInfoLog(shader, size, NULL, error);
    glAttachShader(program, shader);
    glDeleteShader(shader);
    return ok;
}

// Fills `vertices` with built-in mesh `id`, or with a model file once those run out.
// Returns the vertex count, 0 when nothing is left, or -1 after writing the reason to `error`.
static int fetch(uint32_t id, Vertex *vertices, ReadAsset read, void *host, char *error, int size) {
    static uint32_t built_in;
    if (id == 0) built_in = 0;
    if (id == built_in) {
        uint32_t count = engine_mesh(id, vertices, MAX_VERTICES);
        if (render_trapped("engine_mesh", error, size)) return -1;
        if (count) { built_in++; return (int)count; }
    }
    char name[64];
    uint32_t length = engine_asset(id - built_in, (uint8_t *)name, sizeof name - 1);
    if (render_trapped("engine_asset", error, size)) return -1;
    if (!length) return 0;
    name[length] = 0;
    size_t bytes = 0;
    unsigned char *file = read(host, name, &bytes);
    if (!file) { snprintf(error, size, "missing model %s", name); return -1; }
    int32_t count = engine_model(file, bytes, vertices, MAX_VERTICES);
    int trapped = render_trapped(name, error, size);
    free(file);
    if (trapped) return -1;
    if (count <= 0) { snprintf(error, size, "cannot use model %s (%d)", name, (int)count); return -1; }
    return count;
}

int render_open(ReadAsset read, void *host, char *error, int size) {
    if (!load_gl()) { snprintf(error, size, "this computer has no OpenGL 3.3"); return 0; }
    program = glCreateProgram();
    if (!attach(GL_VERTEX_SHADER, VERTEX, error, size) || !attach(GL_FRAGMENT_SHADER, FRAGMENT, error, size)) return 0;
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) { glGetProgramInfoLog(program, size, NULL, error); return 0; }
    u_clip = glGetUniformLocation(program, "clip");
    u_model = glGetUniformLocation(program, "model");
    u_tint = glGetUniformLocation(program, "tint");
    u_eye = glGetUniformLocation(program, "eye");
    u_sun = glGetUniformLocation(program, "sun");
    u_sky = glGetUniformLocation(program, "sky");

    Vertex *vertices = malloc(MAX_VERTICES * sizeof *vertices);
    if (!vertices) { snprintf(error, size, "out of memory"); return 0; }
    ok = 1;
    for (mesh_count = 0; mesh_count < MAX_MESHES; mesh_count++) {
        int count = fetch(mesh_count, vertices, read, host, error, size);
        if (count < 0) ok = 0;
        if (count <= 0) break;
        GLuint buffer;
        glGenVertexArrays(1, &meshes[mesh_count].array);
        glBindVertexArray(meshes[mesh_count].array);
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * sizeof *vertices), vertices, GL_STATIC_DRAW);
        const size_t offsets[] = {offsetof(Vertex, at), offsetof(Vertex, normal), offsetof(Vertex, color)};
        for (GLuint i = 0; i < 3; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof *vertices, (void *)offsets[i]);
        }
        meshes[mesh_count].count = count;
    }
    free(vertices);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    return ok;
}

int render_frame(State *scene, float dt, int width, int height, char *error, int size) {
    static Draw draws[MAX_DRAWS];
    static View view;
    // After a pause, continue from where the scene stopped.
    uint32_t count = engine_frame(scene, dt > 0.1f ? 0.1f : dt, (float)width / (float)height, &view, draws, MAX_DRAWS);
    if (render_trapped("engine_frame", error, size)) return 0;
    glViewport(0, 0, width, height);
    glClearColor(SKY[0], SKY[1], SKY[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    glUniformMatrix4fv(u_clip, 1, GL_FALSE, &view.clip.a.x);
    glUniform3fv(u_eye, 1, &view.eye.x);
    glUniform3fv(u_sun, 1, &view.light.x);
    glUniform3fv(u_sky, 1, SKY);
    for (uint32_t i = 0; i < count; i++) {
        if (draws[i].mesh >= mesh_count) continue;
        glUniformMatrix4fv(u_model, 1, GL_FALSE, &draws[i].model.a.x);
        glUniform3fv(u_tint, 1, &draws[i].tint.x);
        glBindVertexArray(meshes[draws[i].mesh].array);
        glDrawArrays(GL_TRIANGLES, 0, meshes[draws[i].mesh].count);
    }
    return 1;
}
