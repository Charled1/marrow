// SPDX-License-Identifier: MPL-2.0
#include "render.h"
#include "gl.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_MESHES 32
#define MAX_VERTICES 65536
#define MAX_DRAWS 1024
#define MAX_POSES 8192
#define MAX_JOINTS 32 // the same as JOINTS in core/rig.blood

static struct { GLuint array; GLsizei count; } meshes[MAX_MESHES];
static uint32_t mesh_count;
static GLuint program;
static GLint u_clip, u_model, u_tint, u_eye, u_sun, u_sky, u_alpha, u_lit, u_skinned, u_joints;
static engine_rig_Rig rig;
static engine_space_Mat4 baked[MAX_POSES];
static size_t baked_count;
static const float SKY[3] = {0.62f, 0.76f, 0.88f};

static const char *VERTEX = SHADER_HEADER
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec3 color;\n"
    "layout(location=3) in vec4 bones; layout(location=4) in vec4 weights;\n"
    "uniform mat4 clip, model, joints[32]; uniform vec3 tint; uniform float skinned;\n"
    "out vec3 v_at, v_normal, v_color;\n"
    "void main() {\n"
    "  mat4 place = model;\n"
    "  if (skinned > 0.5) {\n"
    "    ivec4 b = ivec4(bones + 0.5);\n"
    "    place = model * (joints[b.x] * weights.x + joints[b.y] * weights.y + joints[b.z] * weights.z + joints[b.w] * weights.w);\n"
    "  }\n"
    "  vec4 world = place * vec4(at, 1.0);\n"
    "  v_at = world.xyz; v_normal = mat3(place) * normal; v_color = color * tint;\n"
    "  gl_Position = clip * world;\n"
    "}\n";
static const char *FRAGMENT = SHADER_HEADER
    "in vec3 v_at, v_normal, v_color; uniform vec3 eye, sun, sky; uniform float alpha, lit; out vec4 result;\n"
    "void main() {\n"
    "  if (lit < 0.5) { result = vec4(v_color, alpha); return; }\n"
    "  vec3 n = normalize(v_normal);\n"
    "  float light = max(dot(n, sun), 0.0) * 0.75 + mix(0.22, 0.38, n.y * 0.5 + 0.5);\n"
    "  float haze = smoothstep(18.0, 42.0, distance(eye, v_at));\n"
    "  result = vec4(mix(v_color * light, sky, haze), alpha);\n"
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
    // The model that has bones brings the animation along.
    int skinned = 0;
    for (int32_t i = 0; i < count && !skinned; i++) skinned = vertices[i].weights.x > 0;
    if (!trapped && skinned) {
        int32_t poses = engine_rig(file, bytes, &rig, baked, MAX_POSES);
        trapped = render_trapped(name, error, size);
        if (!trapped && poses <= 0) snprintf(error, size, "cannot use the animation in %s (%d)", name, (int)poses);
        trapped |= poses <= 0;
        baked_count = (size_t)(poses > 0 ? poses : 0);
    }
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
    u_alpha = glGetUniformLocation(program, "alpha");
    u_lit = glGetUniformLocation(program, "lit");
    u_skinned = glGetUniformLocation(program, "skinned");
    u_joints = glGetUniformLocation(program, "joints[0]");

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
        const size_t offsets[] = {offsetof(Vertex, at), offsetof(Vertex, normal), offsetof(Vertex, color),
                                  offsetof(Vertex, bones), offsetof(Vertex, weights)};
        for (GLuint i = 0; i < 5; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, i < 3 ? 3 : 4, GL_FLOAT, GL_FALSE, sizeof *vertices, (void *)offsets[i]);
        }
        meshes[mesh_count].count = count;
    }
    free(vertices);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return ok;
}

int render_frame(State *scene, float dt, int width, int height, char *error, int size) {
    static Draw draws[MAX_DRAWS];
    static View view;
    static engine_space_Mat4 joints[MAX_JOINTS];
    static const engine_space_Mat4 same = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    // After a pause, continue from where the scene stopped.
    uint32_t count = engine_frame(scene, dt > 0.1f ? 0.1f : dt, (float)width / (float)height, &rig, baked, baked_count, &view,
                                  joints, MAX_JOINTS, draws, MAX_DRAWS);
    if (render_trapped("engine_frame", error, size)) return 0;
    glViewport(0, 0, width, height);
    glDepthMask(GL_TRUE); // clearing the depth needs it
    glClearColor(SKY[0], SKY[1], SKY[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(program);
    if (rig.joints) glUniformMatrix4fv(u_joints, (GLsizei)rig.joints, GL_FALSE, &joints[0].a.x);
    glUniform3fv(u_eye, 1, &view.eye.x);
    glUniform3fv(u_sun, 1, &view.light.x);
    glUniform3fv(u_sky, 1, SKY);
    for (uint32_t i = 0; i < count; i++) {
        if (draws[i].mesh >= mesh_count) continue;
        int solid = draws[i].kind == 0, screen = draws[i].kind == 2;
        if (solid) glDisable(GL_BLEND); else glEnable(GL_BLEND);
        if (screen) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST);
        glDepthMask(solid ? GL_TRUE : GL_FALSE);
        glUniformMatrix4fv(u_clip, 1, GL_FALSE, screen ? &same.a.x : &view.clip.a.x);
        glUniform1f(u_alpha, draws[i].alpha);
        glUniform1f(u_lit, solid ? 1.0f : 0.0f);
        glUniform1f(u_skinned, draws[i].skinned ? 1.0f : 0.0f);
        glUniformMatrix4fv(u_model, 1, GL_FALSE, &draws[i].model.a.x);
        glUniform3fv(u_tint, 1, &draws[i].tint.x);
        glBindVertexArray(meshes[draws[i].mesh].array);
        glDrawArrays(GL_TRIANGLES, 0, meshes[draws[i].mesh].count);
    }
    return 1;
}
