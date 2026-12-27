// SPDX-License-Identifier: MPL-2.0
#include "render.h"
#include "gl.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MESHES 256
#define MAX_VERTICES 65536
#define MAX_DRAWS 2048
#define MAX_QUADS 1024
#define MAX_GLYPHS 256
#define MAX_POSES 65536 // samples of all clips of all models
#define MAX_PICTURES 16 // the same as PICTURES in core/glb.blood
#define MAX_PARTS 32
#define MAX_JOINTS 72 // the same as JOINTS in core/rig.blood
#define MAX_POSED 4096 // joints of all characters in one picture

// A part is a run of vertices that share a picture.
typedef struct { GLint first; GLsizei count; GLuint picture; } Part;
// `centre` and `radius` are a ball around the mesh, to skip what is out of view.
static struct { GLuint array; GLsizei count; int parts; Part part[MAX_PARTS]; float centre[3], radius; } meshes[MAX_MESHES];
static GLuint white, pictures[MAX_PICTURES]; // the pictures of the model being loaded
static uint32_t mesh_count;
// `paint` draws the picture; `cast` only fills the shadow map with depth.
typedef struct { GLuint id; GLint clip, model, tint, eye, sun, sky, skinned, joints, shade, shadow, picture, haze_end; } Program;
static Program paint, cast;
static GLuint shadow_map, shadow_target;
static GLsizei shadow_size;
// `flat_program` draws the interface: rectangles and letters, all in one go.
typedef engine_ui_Quad Quad;
static GLuint flat_program, flat_array, flat_buffer, letters;
static GLint flat_screen, flat_letters;
static engine_font_Glyph glyphs[MAX_GLYPHS];
static size_t glyph_count;
static engine_rig_Rig rigs[MAX_MESHES]; // of each mesh; most have no joints
static engine_space_Mat4 baked[MAX_POSES], posed[MAX_POSED];
static size_t baked_count;
static const float SKY[3] = {0.62f, 0.76f, 0.88f};

static const char *VERTEX = SHADER_HEADER
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec3 color;\n"
    "layout(location=3) in vec4 bones; layout(location=4) in vec4 weights; layout(location=5) in vec2 uv;\n"
    "uniform mat4 clip, model, shade; uniform vec4 joints[216]; uniform vec3 tint; uniform float skinned;\n"
    "out vec3 v_at, v_normal, v_color, v_shade; out vec2 v_uv;\n"
    "void main() {\n"
    "  mat4 place = model;\n"
    "  if (skinned > 0.5) {\n"
    "    // Three rows for each joint, because a phone may have room for no more than 256 of them in all.\n"
    "    ivec4 b = ivec4(bones + 0.5) * 3;\n"
    "    vec4 row[3];\n"
    "    for (int i = 0; i < 3; i++) row[i] = joints[b.x + i] * weights.x + joints[b.y + i] * weights.y + joints[b.z + i] * weights.z + joints[b.w + i] * weights.w;\n"
    "    place = model * transpose(mat4(row[0], row[1], row[2], vec4(0.0, 0.0, 0.0, 1.0)));\n"
    "  }\n"
    "  vec4 world = place * vec4(at, 1.0);\n"
    "  v_at = world.xyz; v_normal = mat3(place) * normal; v_color = color * tint; v_uv = uv;\n"
    "  // Looking up the shadow a little outside the surface keeps it from shading itself.\n"
    "  v_shade = (shade * (world + vec4(normalize(v_normal) * 0.03, 0.0))).xyz * 0.5 + 0.5;\n"
    "  gl_Position = clip * world;\n"
    "}\n";
static const char *FRAGMENT = SHADER_HEADER
    "in vec3 v_at, v_normal, v_color, v_shade; in vec2 v_uv; uniform sampler2DShadow shadow; uniform sampler2D picture; uniform vec3 eye, sun, sky; uniform float haze_end; out vec4 result;\n"
    "float sunlight() {\n"
    "  vec2 edge = abs(v_shade.xy - 0.5) * 2.0;\n"
    "  float inside = 1.0 - smoothstep(0.85, 0.98, max(edge.x, edge.y));\n"
    "  if (inside <= 0.0 || v_shade.z >= 1.0) return 1.0;\n"
    "  vec2 step = 0.75 / vec2(textureSize(shadow, 0));\n"
    "  float sum = texture(shadow, v_shade + vec3(-step.x, -step.y, 0.0)) + texture(shadow, v_shade + vec3(step.x, -step.y, 0.0))\n"
    "            + texture(shadow, v_shade + vec3(-step.x, step.y, 0.0)) + texture(shadow, v_shade + vec3(step.x, step.y, 0.0));\n"
    "  return mix(1.0, sum * 0.25, inside);\n"
    "}\n"
    "void main() {\n"
    "  vec3 color = v_color * texture(picture, v_uv).rgb;\n"
    "  vec3 n = normalize(v_normal);\n"
    "  float light = max(dot(n, sun), 0.0) * sunlight() * 0.75 + mix(0.22, 0.38, n.y * 0.5 + 0.5);\n"
    "  float haze = smoothstep(haze_end * 0.43, haze_end, distance(eye, v_at));\n"
    "  result = vec4(mix(color * light, sky, haze), 1.0);\n"
    "}\n";

static const char *FLAT_VERTEX = SHADER_HEADER
    "layout(location=0) in vec4 box; layout(location=1) in vec4 find; layout(location=2) in vec4 color; layout(location=3) in vec3 kind;\n"
    "uniform vec2 screen; out vec2 v_at, v_uv; flat out vec2 v_half; flat out vec4 v_color; flat out vec3 v_kind;\n"
    "void main() {\n"
    "  vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
    "  // Everything below is in pixels, so edges are one pixel soft at any size.\n"
    "  v_half = box.zw * 0.5 * screen.y; v_at = (corner * 2.0 - 1.0) * v_half; v_uv = find.xy + find.zw * corner;\n"
    "  v_color = color; v_kind = vec3(kind.xy * screen.y, kind.z);\n"
    "  vec2 p = (box.xy + box.zw * corner) * screen.y / screen;\n"
    "  gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);\n"
    "}\n";
static const char *FLAT_FRAGMENT = SHADER_HEADER
    "in vec2 v_at, v_uv; flat in vec2 v_half; flat in vec4 v_color; flat in vec3 v_kind; uniform sampler2D letters; out vec4 result;\n"
    "void main() {\n"
    "  float cover;\n"
    "  vec2 across = fwidth(v_uv);\n"
    "  if (v_kind.z > 0.5) {\n"
    "    // The picture holds distances: 0.5 is the outline and one unit is ten texels.\n"
    "    float sharp = max(10.0 / (across.x * float(textureSize(letters, 0).x)), 1.0);\n"
    "    cover = clamp((texture(letters, v_uv).r - 0.5) * sharp + 0.5, 0.0, 1.0);\n"
    "  } else {\n"
    "    float radius = min(v_kind.x, min(v_half.x, v_half.y));\n"
    "    vec2 q = abs(v_at) - v_half + radius;\n"
    "    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;\n"
    "    cover = v_kind.y > 0.0 ? smoothstep(0.0, 1.0, -d / (2.0 * v_kind.y)) : clamp(0.5 - d, 0.0, 1.0);\n"
    "  }\n"
    "  result = vec4(v_color.rgb, v_color.a * cover);\n"
    "}\n";

static const char *DEPTH_ONLY = SHADER_HEADER "void main() {}\n";

int render_trapped(const char *where, char *error, int size) {
    int32_t code = blood_last_trap_code();
    if (code) snprintf(error, size, "trap %d in %s", (int)code, where);
    return code != 0;
}

static int attach(GLuint program, GLenum kind, const char *text, char *error, int size) {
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

static GLuint link(const char *vertex, const char *fragment, char *error, int size) {
    GLuint id = glCreateProgram();
    if (!attach(id, GL_VERTEX_SHADER, vertex, error, size) || !attach(id, GL_FRAGMENT_SHADER, fragment, error, size)) return 0;
    glLinkProgram(id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) glGetProgramInfoLog(id, size, NULL, error);
    return ok ? id : 0;
}

static int build(Program *p, const char *fragment, char *error, int size) {
    if (!(p->id = link(VERTEX, fragment, error, size))) return 0;
#define FIND(name) p->name = glGetUniformLocation(p->id, #name)
    FIND(clip); FIND(model); FIND(tint); FIND(eye); FIND(sun); FIND(sky); FIND(skinned); FIND(shade); FIND(shadow); FIND(picture); FIND(haze_end);
#undef FIND
    p->joints = glGetUniformLocation(p->id, "joints[0]");
    return 1;
}

static int make_shadow_map(char *error, int size) {
    shadow_size = (GLsizei)engine_shade_size();
    if (render_trapped("engine_shade_size", error, size)) return 0;
    glGenTextures(1, &shadow_map);
    glBindTexture(GL_TEXTURE_2D, shadow_map);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, shadow_size, shadow_size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadow_target);
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_target);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadow_map, 0);
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) snprintf(error, size, "this GPU cannot draw a %d shadow map", (int)shadow_size);
    return ok;
}

static GLuint make_picture(const unsigned char *pixels, int width, int height) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}

static int load_pictures(const unsigned char *file, size_t bytes, const char *name, char *error, int size) {
    for (uint32_t id = 0; id < MAX_PICTURES; id++) {
        engine_draw_Size area = {0};
        int32_t working = engine_picture_size(file, bytes, id, &area), done = working;
        if (render_trapped(name, error, size)) return 0;
        if (!working) return 1;
        if (working > 0) {
            size_t room = (size_t)area.width * area.height * 4;
            unsigned char *raw = malloc((size_t)working), *pixels = malloc(room);
            done = raw && pixels ? engine_picture(file, bytes, id, raw, (size_t)working, pixels, room) : -2;
            int trapped = render_trapped(name, error, size);
            if (!trapped && done > 0) pictures[id] = make_picture(pixels, (int)area.width, (int)area.height);
            free(raw);
            free(pixels);
            if (trapped) return 0;
        }
        if (done <= 0) { snprintf(error, size, "cannot use picture %u in %s (%d)", (unsigned)id, name, (int)done); return 0; }
    }
    return 1;
}

static int make_parts(int mesh, const Vertex *vertices, int count, char *error, int size) {
    int n = 0;
    for (int i = 0; i < count; i++) {
        if (i && vertices[i].image == vertices[i - 1].image) continue;
        if (n == MAX_PARTS) { snprintf(error, size, "a mesh changes its picture more than %d times", MAX_PARTS); return 0; }
        if (n) meshes[mesh].part[n - 1].count = i - meshes[mesh].part[n - 1].first;
        uint32_t image = vertices[i].image;
        meshes[mesh].part[n++] = (Part){i, count - i, image ? pictures[image - 1] : white};
    }
    meshes[mesh].parts = n;
    return 1;
}

static void measure(int mesh, const Vertex *vertices, int count) {
    float low[3] = {INFINITY, INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, -INFINITY}, most = 0;
    for (int i = 0; i < count; i++)
        for (int k = 0; k < 3; k++) {
            float x = (&vertices[i].at.x)[k];
            if (x < low[k]) low[k] = x;
            if (x > high[k]) high[k] = x;
        }
    float *centre = meshes[mesh].centre;
    for (int k = 0; k < 3; k++) centre[k] = (low[k] + high[k]) * 0.5f;
    for (int i = 0; i < count; i++) {
        float x = vertices[i].at.x - centre[0], y = vertices[i].at.y - centre[1], z = vertices[i].at.z - centre[2];
        if (x * x + y * y + z * z > most) most = x * x + y * y + z * z;
    }
    meshes[mesh].radius = sqrtf(most);
}

// Whether any of the mesh may lie inside the view `clip`. Bones can reach out, so a character counts as twice its size.
static int in_view(const engine_space_Mat4 *clip, const Draw *draw) {
    const float *m = &draw->model.a.x, *v = &clip->a.x, *c = meshes[draw->mesh].centre;
    float at[3], size = 0;
    for (int k = 0; k < 3; k++) at[k] = m[k] * c[0] + m[4 + k] * c[1] + m[8 + k] * c[2] + m[12 + k];
    // The longest stretch, squared: exact for even sizes, and never too small for a skewed matrix.
    for (int a = 0; a < 3; a++) {
        float sum = 0;
        for (int b = 0; b < 3; b++) sum += fabsf(m[a * 4] * m[b * 4] + m[a * 4 + 1] * m[b * 4 + 1] + m[a * 4 + 2] * m[b * 4 + 2]);
        if (sum > size) size = sum;
    }
    float radius = meshes[draw->mesh].radius * sqrtf(size) * (draw->skinned ? 2.0f : 1.001f);
    // Each side of the view is the last row of the matrix plus or minus one of the others.
    for (int side = 0; side < 6; side++) {
        float p[4], sign = side & 1 ? -1.0f : 1.0f;
        for (int k = 0; k < 4; k++) p[k] = v[k * 4 + 3] + sign * v[k * 4 + side / 2];
        float gap = p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + p[3];
        if (gap < -radius * sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2])) return 0;
    }
    return 1;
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
#ifdef MARROW_EDITOR
    // The editor learns its models from the level it opens. Its host is the scene.
    uint32_t length = engine_editor_asset(host, id - built_in, (uint8_t *)name, sizeof name - 1);
#else
    uint32_t length = engine_asset(id - built_in, (uint8_t *)name, sizeof name - 1);
#endif
    if (render_trapped("engine_asset", error, size)) return -1;
    if (!length) return 0;
    if (length >= sizeof name) { snprintf(error, size, "the name of model %u is longer than %d letters", (unsigned)(id - built_in), (int)sizeof name - 1); return -1; }
    if (id == MAX_MESHES) { snprintf(error, size, "the game has more than %d models", MAX_MESHES - (int)built_in); return -1; }
    name[length] = 0;
    size_t bytes = 0;
    unsigned char *file = read(host, name, &bytes);
    if (!file) { snprintf(error, size, "missing model %s", name); return -1; }
    int32_t count = engine_model(file, bytes, vertices, MAX_VERTICES);
    int trapped = render_trapped(name, error, size);
    int skinned = 0;
#ifndef MARROW_EDITOR
    // A model with bones brings its clips along. In the editor everything stands still.
    for (int32_t i = 0; i < count && !skinned; i++) skinned = vertices[i].weights.x > 0;
#endif
    if (!trapped && skinned) {
        int32_t poses = engine_rig(file, bytes, &rigs[id], baked + baked_count, MAX_POSES - baked_count);
        trapped = render_trapped(name, error, size);
        if (!trapped && poses < 0) snprintf(error, size, "cannot use the animation in %s (%d)", name, (int)poses);
        trapped |= poses < 0;
        // All models share one store, so the clips move to where theirs begins.
        for (uint32_t i = 0; i < rigs[id].count && !trapped; i++) rigs[id].clips[i].start += (uint32_t)baked_count;
        if (!trapped) baked_count += (size_t)poses;
    }
    if (!trapped && count > 0) trapped = !load_pictures(file, bytes, name, error, size);
    free(file);
    if (trapped) return -1;
    if (count <= 0) { snprintf(error, size, "cannot use model %s (%d)", name, (int)count); return -1; }
#ifdef MARROW_EDITOR
    engine_editor_ready(host, id - built_in, vertices, (size_t)count);
    if (render_trapped("engine_editor_ready", error, size)) return -1;
#endif
    return count;
}

static int open_flat(ReadAsset read, void *host, char *error, int size) {
    if (!(flat_program = link(FLAT_VERTEX, FLAT_FRAGMENT, error, size))) return 0;
    flat_screen = glGetUniformLocation(flat_program, "screen");
    flat_letters = glGetUniformLocation(flat_program, "letters");
    glGenVertexArrays(1, &flat_array);
    glBindVertexArray(flat_array);
    glGenBuffers(1, &flat_buffer);
    glBindBuffer(GL_ARRAY_BUFFER, flat_buffer);
    const size_t offsets[] = {offsetof(Quad, x), offsetof(Quad, u), offsetof(Quad, color), offsetof(Quad, radius)};
    for (GLuint i = 0; i < 4; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, i < 3 ? 4 : 3, GL_FLOAT, GL_FALSE, sizeof(Quad), (void *)offsets[i]);
        glVertexAttribDivisor(i, 1);
    }

    char name[64];
    letters = white;
    glyph_count = 0;
    uint32_t length = engine_font_asset((uint8_t *)name, sizeof name - 1), wide = engine_font_size();
    if (render_trapped("engine_font_asset", error, size)) return 0;
    if (!length) return 1; // a game without text
    if (length >= sizeof name) { snprintf(error, size, "the font's name is longer than %d letters", (int)sizeof name - 1); return 0; }
    name[length] = 0;
    size_t bytes = 0, room = (size_t)wide * wide;
    unsigned char *file = read(host, name, &bytes), *pixels = malloc(room);
    int32_t count = file && pixels ? engine_font(file, bytes, glyphs, MAX_GLYPHS, pixels, room) : -2;
    int trapped = render_trapped(name, error, size);
    if (!trapped && count > 0) {
        glyph_count = (size_t)count;
        glGenTextures(1, &letters);
        glBindTexture(GL_TEXTURE_2D, letters);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, (GLsizei)wide, (GLsizei)wide, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else if (!trapped) {
        snprintf(error, size, "cannot use font %s (%d)", name, (int)count);
    }
    free(file);
    free(pixels);
    return !trapped && count > 0;
}

int render_open(ReadAsset read, void *host, char *error, int size) {
    if (!load_gl()) { snprintf(error, size, "this computer has no OpenGL 3.3"); return 0; }
    if (!build(&paint, FRAGMENT, error, size) || !build(&cast, DEPTH_ONLY, error, size) || !make_shadow_map(error, size)) return 0;

    Vertex *vertices = malloc(MAX_VERTICES * sizeof *vertices);
    if (!vertices) { snprintf(error, size, "out of memory"); return 0; }
    const unsigned char blank[4] = {255, 255, 255, 255};
    white = make_picture(blank, 1, 1);
    int ok = 1;
    memset(rigs, 0, sizeof rigs);
    baked_count = 0;
    // One round more than there is room for, which must find nothing.
    for (mesh_count = 0; mesh_count <= MAX_MESHES; mesh_count++) {
        int count = fetch(mesh_count, vertices, read, host, error, size);
        if (count < 0) ok = 0;
        if (count > 0 && !make_parts((int)mesh_count, vertices, count, error, size)) ok = 0;
        if (count <= 0 || !ok) break;
        GLuint buffer;
        glGenVertexArrays(1, &meshes[mesh_count].array);
        glBindVertexArray(meshes[mesh_count].array);
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * sizeof *vertices), vertices, GL_STATIC_DRAW);
        const size_t offsets[] = {offsetof(Vertex, at), offsetof(Vertex, normal), offsetof(Vertex, color),
                                  offsetof(Vertex, bones), offsetof(Vertex, weights), offsetof(Vertex, uv)};
        const GLint lanes[] = {3, 3, 3, 4, 4, 2};
        for (GLuint i = 0; i < 6; i++) {
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i, lanes[i], GL_FLOAT, GL_FALSE, sizeof *vertices, (void *)offsets[i]);
        }
        meshes[mesh_count].count = count;
        measure((int)mesh_count, vertices, count);
    }
    free(vertices);
    ok = ok && open_flat(read, host, error, size);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return ok;
}

static void draw_mesh(const Program *p, const Draw *draw) {
    uint32_t joints = rigs[draw->mesh].joints;
    // A place outside the poses would show rubbish; the model stands still instead.
    int skinned = draw->skinned && joints && draw->skinned - 1 <= MAX_POSED - joints;
    glUniform1f(p->skinned, skinned ? 1.0f : 0.0f);
    if (skinned) {
        float rows[MAX_JOINTS * 12];
        for (uint32_t j = 0; j < joints; j++) {
            const float *m = &posed[draw->skinned - 1 + j].a.x;
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 4; c++) rows[j * 12 + (uint32_t)(r * 4 + c)] = m[c * 4 + r];
        }
        glUniform4fv(p->joints, (GLsizei)joints * 3, rows);
    }
    glUniformMatrix4fv(p->model, 1, GL_FALSE, &draw->model.a.x);
    glUniform3fv(p->tint, 1, &draw->tint.x);
    glBindVertexArray(meshes[draw->mesh].array);
    // Only the picture needs its parts one by one.
    if (p == &cast) { glDrawArrays(GL_TRIANGLES, 0, meshes[draw->mesh].count); return; }
    for (int i = 0; i < meshes[draw->mesh].parts; i++) {
        const Part *part = &meshes[draw->mesh].part[i];
        glBindTexture(GL_TEXTURE_2D, part->picture);
        glDrawArrays(GL_TRIANGLES, part->first, part->count);
    }
}

static void use(const Program *p, const engine_space_Mat4 *clip) {
    glUseProgram(p->id);
    glUniformMatrix4fv(p->clip, 1, GL_FALSE, &clip->a.x);
}

// Models that stand on the interface: no haze, no shadows, and always the same light.
static void draw_front(const View *view, const Draw *draws, uint32_t count) {
    static const engine_space_Mat4 unshaded = {.d = {9, 9, 9, 1}};
    const float sun[3] = {-0.35f, 0.75f, 0.56f};
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glClear(GL_DEPTH_BUFFER_BIT);
    use(&paint, &view->front);
    glUniformMatrix4fv(paint.shade, 1, GL_FALSE, &unshaded.a.x);
    glUniform3fv(paint.sun, 1, sun);
    glUniform1f(paint.haze_end, 1e9f);
    for (uint32_t i = 0; i < count; i++)
        if (draws[i].mesh < mesh_count) draw_mesh(&paint, &draws[i]);
}

int render_frame(State *scene, float dt, int width, int height, char *error, int size) {
    static Draw draws[MAX_DRAWS];
    static Quad quads[MAX_QUADS];
    static View view;
    // After a pause, continue from where the scene stopped.
    uint32_t count = engine_frame(scene, dt > 0.1f ? 0.1f : dt, (float)width / (float)height, rigs, MAX_MESHES, baked, baked_count,
                                  glyphs, glyph_count, &view, posed, MAX_POSED, draws, MAX_DRAWS, quads, MAX_QUADS);
    if (render_trapped("engine_frame", error, size)) return 0;
    if (count > MAX_DRAWS) count = MAX_DRAWS;
    if (view.quads > MAX_QUADS) view.quads = MAX_QUADS;
    uint32_t fronts = view.fronts < count ? view.fronts : count;
    count -= fronts;

    // First pass: what the sun sees. The slope offset hides the map's own steps.
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, shadow_target);
    glViewport(0, 0, shadow_size, shadow_size);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 2.0f);
    use(&cast, &view.shade);
    for (uint32_t i = 0; i < count; i++)
        if (draws[i].mesh < mesh_count && in_view(&view.shade, &draws[i])) draw_mesh(&cast, &draws[i]);
    glDisable(GL_POLYGON_OFFSET_FILL);

    // Second pass: the picture.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(SKY[0], SKY[1], SKY[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    use(&paint, &view.clip);
    glUniformMatrix4fv(paint.shade, 1, GL_FALSE, &view.shade.a.x);
    glUniform1i(paint.picture, 0);
    glUniform1i(paint.shadow, 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadow_map);
    glActiveTexture(GL_TEXTURE0);
    glUniform3fv(paint.eye, 1, &view.eye.x);
    glUniform3fv(paint.sun, 1, &view.light.x);
    glUniform3fv(paint.sky, 1, SKY);
    glUniform1f(paint.haze_end, view.haze);
    for (uint32_t i = 0; i < count; i++)
        if (!draws[i].hidden && draws[i].mesh < mesh_count && in_view(&view.clip, &draws[i])) draw_mesh(&paint, &draws[i]);

    // Third pass: the interface, in the order the scene wrote it.
    if (view.quads) {
        glEnable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUseProgram(flat_program);
        glUniform2f(flat_screen, (float)width, (float)height);
        glUniform1i(flat_letters, 0);
        glBindTexture(GL_TEXTURE_2D, letters);
        glBindVertexArray(flat_array);
        glBindBuffer(GL_ARRAY_BUFFER, flat_buffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(view.quads * sizeof(Quad)), quads, GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)view.quads);
        glEnable(GL_CULL_FACE);
    }
    if (fronts) draw_front(&view, draws + count, fronts);
    return 1;
}
