// SPDX-License-Identifier: MPL-2.0
#include "render.h"
#include "gl.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_MESHES 1024
#define MAX_VERTICES 65536
#define MAX_DRAWS 8192
#define MAX_QUADS 4096
#define MAX_PUFFS 1024
#define MAX_CLEARS 1024 // see-through parts in one picture
#define MAX_GLYPHS 256
#define MAX_POSES 65536 // samples of all clips of all models
#define MAX_PICTURES 16 // the same as PICTURES in core/glb.blood
#define MAX_PARTS 32
#define MAX_SHARED 32 // pictures that lie beside the models
#define MAX_JOINTS 72 // the same as JOINTS in core/rig.blood
#define MAX_LAMPS 8 // that light one thing; the 8 in FRAGMENT
#define ALL_LAMPS 32 // the same as LAMPS in core/draw.blood; three rows for each in FRAGMENT
#define MAX_POSED 4096 // joints of all characters in one picture, the same as POSED in core/rig.blood
#define JOINT_ROW 64 // joints in one row of their picture, as in VERTEX

// What can be seen through, as in core/draw.blood, and sets of these.
enum { SOLID, CUT, CLEAR, WATER, KINDS };
#define ONLY(kind) (1u << (kind))
// Other marks of a corner and of a thing, the same as there.
enum { WRAP = 1, SIDES = 2, FINISH = 256 };
enum { UNSHADED = 1, SHELTERED = 2 };

// A part is a run of corners that share a picture, one of the kinds above and a look. `centre` is its middle. Only with `fine` does its
// surface gloss or have bumps or a grain; `bumps` and `map` are the pictures of its finish, or zero.
typedef struct { GLint first; GLsizei count; GLuint picture; uint32_t kind, look; float centre[3]; int fine; engine_draw_Finish finish; GLuint bumps, map; } Part;
// `centre` and `radius` are a ball around the mesh, to skip what is out of view. `looks` has every mark that one of its parts has.
static struct { GLuint array, buffer, index; GLsizei count; int parts, skinned, fine; unsigned kinds, looks; Part part[MAX_PARTS]; float centre[3], radius; } meshes[MAX_MESHES];
// What differs between two copies of a mesh; copies are drawn together. `lamps` has the numbers of those that reach it, a byte for each, and 255 for none.
typedef struct { engine_space_Mat4 model; engine_space_V3 tint; float skinned, fade, glow, open, unused; uint32_t lamps[MAX_LAMPS / 4]; } Copy;
static GLuint copies;
static struct { char name[64]; GLuint id; } shared[MAX_SHARED];
static int shared_count;
static GLuint white, pictures[MAX_PICTURES]; // the pictures of the model being loaded
static uint32_t mesh_count;
// `paint` draws the picture; `cast` only fills the shadow map with depth. Both have a twin with holes, as a phone
// draws whatever may have holes more slowly. `veil` draws what is see-through.
typedef struct { GLuint id; GLint clip, eye, sun, sky, joints, shade, shadow, picture, haze_end, kind, sun_color, air, lamps, soft, wrap, time, ground, strength, clear, shine, real, leaves, roof, snow, wet, mist, bumps, map, coating, grain, pale, deep; } Program;
static Program paint, paint_cut, cast, cast_cut, veil, sea;
// The twins of `paint` and `veil` for surfaces with a finish. They cost more, so nothing else is drawn with them.
static Program paint_fine, veil_fine;
static GLuint shadow_map, shadow_target;
static GLsizei shadow_size;
static int window_samples; // for smooth edges; negative until it is known
// A lighter finish draws into `small_target`, gathers its samples in `small_picture` and stretches that over the window.
static GLuint small_target, small_color, small_depth, small_gathered, small_picture, stretch_program, stretch_array, sky_program;
static GLsizei small_width, small_height;
unsigned render_pace;
static GLuint target; // what the picture goes to: zero for the window, or the one of `render_aside`
float render_hour = -1;
long render_later;
long long render_time;
// `flat_program` draws the interface: rectangles and letters, all in one go.
typedef engine_ui_Quad Quad;
static GLuint flat_program, flat_array, flat_buffer, letters, sheet;
static GLint flat_screen, flat_letters, flat_sheet;
// `puff_program` draws particles, also all in one go.
typedef engine_puff_Puff Puff;
static Program puff;
static GLuint puff_array, puff_buffer;
static GLint puff_light;
static engine_font_Glyph glyphs[MAX_GLYPHS];
static size_t glyph_count;
static engine_rig_Rig rigs[MAX_MESHES]; // of each mesh; most have no joints
static engine_space_Mat4 baked[MAX_POSES], posed[MAX_POSED];
static GLuint joint_picture; // holds the joints, three points for each
static size_t baked_count;
static uint32_t own_meshes; // those of the game itself come first
static uint32_t built_in; // and of these, the shapes that need no file
#ifndef MARROW_EDITOR
// The models of the scene in `engine.stage`, by the number of their mesh. `mark` tells a changed file from the old one, and
// is zero for a mesh that is free. `from` and `poses` are its stretch of `baked`.
static struct { char name[64]; uint64_t mark; size_t from, poses; engine_set_Model model; } staged[MAX_MESHES];
#endif

// One triangle that covers the window.
static const char *STRETCH_VERTEX =
    "out vec2 at;\n"
    "void main() { at = vec2(gl_VertexID == 1 ? 2.0 : 0.0, gl_VertexID == 2 ? 2.0 : 0.0); gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0); }\n";
static const char *STRETCH_FRAGMENT =
    "in vec2 at; uniform sampler2D picture; out vec4 color;\n"
    "void main() { color = vec4(texture(picture, at).rgb, 1.0); }\n";
// The sky and its clouds, for `real` 2 in core/draw.blood.
static const char *SKY_VERTEX =
    "out vec3 ray;\n"
    "uniform mat4 clip;\n"
    "uniform vec3 eye;\n"
    "void main() {\n"
    "  vec2 xy = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);\n"
    "  vec4 point = inverse(clip) * vec4(xy, 0.0, 1.0);\n"
    "  ray = point.xyz - eye * point.w;\n"
    "  gl_Position = vec4(xy, 0.999999, 1.0);\n"
    "}\n";
static const char *SKY_FRAGMENT =
    "in vec3 ray;\n"
    "out vec4 result;\n"
    "uniform vec3 haze, sky, light;\n"
    "uniform float time, strength;\n"
    "float seed(vec2 p) {\n"
    "  vec3 a = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));\n"
    "  a += dot(a, a.yzx + 33.33);\n"
    "  return fract((a.x + a.y) * a.z);\n"
    "}\n"
    "float billow(vec2 p) {\n"
    "  vec2 i = floor(p), f = fract(p);\n"
    "  f = f*f*(3.0-2.0*f);\n"
    "  return mix(mix(seed(i), seed(i+vec2(1,0)), f.x),\n"
    "             mix(seed(i+vec2(0,1)), seed(i+vec2(1,1)), f.x), f.y);\n"
    "}\n"
    "void main() {\n"
    "  vec3 v = normalize(ray);\n"
    "  float y = max(0.0, v.y);\n"
    "  float air = 1.0-smoothstep(0.48,0.85,strength);\n"
    "  float night = 1.0-smoothstep(0.035,0.29,haze.g);\n"
    "  float gold = smoothstep(0.12,0.66,light.r-light.b);\n"
    "  vec3 top = mix(sky * vec3(0.45,0.94,1.21), vec3(0.25,0.21,0.47), gold);\n"
    "  top = mix(top, vec3(0.008,0.016,0.061),night);\n"
    "  vec3 c = mix(haze,top,(1.0-exp(-8.0*y))*(1.0-0.62*air));\n"
    "  // Project a drifting layer above the horizon. A second scale scallops the edges.\n"
    "  vec2 uv = v.xz / (y+0.135);\n"
    "  vec2 p = uv*1.62 + vec2(14.7-time*0.023, 9.3+time*0.007);\n"
    "  float d = 0.65*billow(p)+0.25*billow(2.17*p+4.2)+0.10*billow(4.8*p);\n"
    "  float cloud = smoothstep(0.52,0.63,d+0.15*air);\n"
    "  vec3 base = mix(haze*0.72,sky,0.40);\n"
    "  vec3 rim = mix(vec3(1.0,0.97,0.89),vec3(1.0,0.72,0.46),gold);\n"
    "  rim = mix(rim,sky*0.48,night);\n"
    "  vec3 cotton = mix(rim,base,smoothstep(0.55,0.79,d+0.16*air));\n"
    "  if (night > 0.0) {\n"
    "    vec2 grid = v.xy * 95.0;\n"
    "    float key = seed(floor(grid));\n"
    "    float star = 1.0-smoothstep(0.025,0.16,length(fract(grid)-vec2(0.25+0.5*key,0.5)));\n"
    "    c += star*step(0.96,key)*night*(1.0-air)*0.55*smoothstep(0.015,0.10,y);\n"
    "  }\n"
    "  c = mix(c,cotton,cloud*smoothstep(0.0,0.065,y)*0.90);\n"
    "  result = vec4(pow(max(c,vec3(0.0)),vec3(1.0/2.2)),1.0);\n"
    "}\n";
static const char *VERTEX =
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec3 color;\n"
    "layout(location=3) in vec4 bones; layout(location=4) in vec4 weights; layout(location=5) in vec2 uv; layout(location=6) in vec3 extra; layout(location=7) in vec3 glow;\n"
    "layout(location=8) in mat4 model; layout(location=12) in vec4 tint; layout(location=13) in vec3 own; layout(location=14) in uvec2 reached;\n"
    "uniform mat4 clip, shade; uniform highp sampler2D joints; uniform float time;\n"
    "out vec3 v_at, v_normal, v_color, v_shade, v_glow; out vec2 v_uv; out float v_alpha, v_shine; flat out float v_fade, v_open; flat out uvec2 v_lit;\n"
    "mat4 joint(int i) {\n"
    "  ivec2 p = ivec2(i % 64 * 3, i / 64);\n"
    "  return transpose(mat4(texelFetch(joints, p, 0), texelFetch(joints, p + ivec2(1, 0), 0), texelFetch(joints, p + ivec2(2, 0), 0), vec4(0.0, 0.0, 0.0, 1.0)));\n"
    "}\n"
    "#ifdef FINE\n"
    "out vec3 v_own;\n"
    "#endif\n"
    "void main() {\n"
    "#ifdef FINE\n"
    "  v_own = at;\n"
    "#endif\n"
    "  mat4 place = model;\n"
    "  if (tint.w > 0.5) {\n"
    "    ivec4 b = ivec4(bones + 0.5) + int(tint.w + 0.5) - 1;\n"
    "    place = model * (joint(b.x) * weights.x + joint(b.y) * weights.y + joint(b.z) * weights.z + joint(b.w) * weights.w);\n"
    "  }\n"
    "  vec4 world = place * vec4(at, 1.0);\n"
    "  // Wind. The clock starts it gently, and without one nothing moves.\n"
    "  float gust = sin(time * 0.7 + world.x * 0.12 + world.z * 0.09) * 0.5 + 0.5;\n"
    "  world.xz += extra.y * min(time, 1.0) * (0.35 + gust) * vec2(sin(time * 1.9 + world.x * 0.8 + world.y), cos(time * 1.6 + world.z * 0.9));\n"
    "  v_at = world.xyz; v_normal = mat3(place) * normal; v_color = color * tint.rgb; v_uv = uv; v_alpha = extra.x; v_shine = extra.z; v_glow = glow * own.y;\n"
    "  v_fade = own.x; v_open = own.z; v_lit = reached;\n"
    "  // Looking up the shadow a little outside the surface keeps it from shading itself.\n"
    "  v_shade = (shade * (world + vec4(normalize(v_normal) * 0.03, 0.0))).xyz * 0.5 + 0.5;\n"
    "  gl_Position = clip * world;\n"
    "}\n";
// Haze and mist, and the way from light to a colour of the screen. Before every picture of the world.
#define AIR \
    "uniform vec3 eye, sky; uniform float haze_end, clear, real, mist, time;\n" \
    "float haze_at(vec3 at) {\n" \
    "  float far = distance(eye, at);\n" \
    "  float h = real > 0.5 ? clamp((far - clear) / (haze_end - clear), 0.0, 1.0) : smoothstep(haze_end * 0.43, haze_end, far);\n" \
    "  if (mist > 0.0) {\n" \
    "    // Banks that drift over the low ground; two waves that bend each other never look like a pattern.\n" \
    "    vec2 q = at.xz * 0.11; float t = time * 0.09;\n" \
    "    float bank = 0.5 + 0.3 * sin(q.x * 1.3 + t + 1.9 * sin(q.y * 0.9 - t * 0.7)) + 0.2 * sin(q.y * 2.3 - t * 1.3 + 2.1 * sin(q.x * 1.6 + t * 0.4));\n" \
    "    h = 1.0 - (1.0 - h) * (1.0 - mist * (0.08 + 0.56 * bank) * exp(-0.34 * max(at.y - 0.3, 0.0)));\n" \
    "  }\n" \
    "  return h;\n" \
    "}\n" \
    "// Light above what a screen can show comes closer and closer to white instead of being cut off. Below `KNEE` nothing\n" \
    "// changes. Each colour bends by itself, so strong lamplight turns from orange to gold, as it does for the eye.\n" \
    "vec3 tame(vec3 color) {\n" \
    "  const float KNEE = 0.6, ROOM = 1.0 - KNEE;\n" \
    "  vec3 over = max(color - KNEE, 0.0);\n" \
    "  return min(color, KNEE) + ROOM * over / (over + ROOM);\n" \
    "}\n" \
    "vec3 counted(vec3 color) { return real > 0.5 ? pow(color, vec3(2.2)) : color; }\n" \
    "vec3 shown(vec3 color) { return real > 0.5 ? pow(tame(color), vec3(1.0 / 2.2)) : color; }\n" \
    "vec3 finish(vec3 color, vec3 at) { return real > 0.5 ? pow(mix(tame(color), sky, haze_at(at)), vec3(1.0 / 2.2)) : mix(color, sky, haze_at(at)); }\n"
static const char *FRAGMENT =
    AIR
    "in vec3 v_at, v_normal, v_color, v_shade, v_glow; in vec2 v_uv; in float v_alpha, v_shine; flat in float v_fade, v_open; flat in uvec2 v_lit; out vec4 result;\n"
    "uniform sampler2DShadow shadow; uniform sampler2D picture; uniform vec3 sun, sun_color, air, ground; uniform vec4 lamps[96], leaves, roof;\n"
    "uniform float kind, soft, wrap, strength, shine, snow, wet;\n"
    "float sunlight() {\n"
    "  vec2 edge = abs(v_shade.xy - 0.5) * 2.0;\n"
    "  float inside = 1.0 - smoothstep(0.85, 0.98, max(edge.x, edge.y));\n"
    "  if (inside <= 0.0 || v_shade.z >= 1.0) return 1.0;\n"
    "  vec2 step = 0.75 / vec2(textureSize(shadow, 0));\n"
    "  float sum = texture(shadow, v_shade + vec3(-step.x, -step.y, 0.0)) + texture(shadow, v_shade + vec3(step.x, -step.y, 0.0))\n"
    "            + texture(shadow, v_shade + vec3(-step.x, step.y, 0.0)) + texture(shadow, v_shade + vec3(step.x, step.y, 0.0));\n"
    "  return mix(1.0, sum * 0.25, inside * strength);\n"
    "}\n"
    "// Broad shadows of the clouds, which move over the land and the water.\n"
    "float clouds() {\n"
    "  if (real < 1.5) return 1.0;\n"
    "  vec2 q = v_at.xz * 0.135 + vec2(-time * 0.053, time * 0.016);\n"
    "  float cover = smoothstep(0.16, 1.36, sin(q.x + 0.76 * sin(q.y)) + 0.58 * sin(q.y * 1.82 - q.x * 0.45));\n"
    "  return 1.0 - 0.27 * cover * strength;\n"
    "}\n"
    "#ifdef SEA\n"
    "void main() {\n"
    "  vec2 p = v_at.xz; float t = time, d = v_color.r;\n"
    "  vec3 light = 0.75 * sun_color, above = 0.38 * air;\n"
    "  // Four waves with unrelated directions and lengths, bent by a slow swell, so no pattern repeats in sight.\n"
    "  vec2 q = p + 1.6 * vec2(sin(p.y * 0.23 + t * 0.2), sin(p.x * 0.19 - t * 0.17));\n"
    "  vec2 g = vec2(cos(q.x * 1.31 + q.y * 0.47 + t) + 0.6 * cos(q.x * 2.93 - q.y * 1.77 - t * 1.6), cos(q.y * 1.13 - q.x * 0.71 + t * 0.8) + 0.6 * cos(q.y * 3.37 + q.x * 2.11 + t * 1.4));\n"
    "  vec3 n = normalize(vec3(g.x * 0.07, 1.0, g.y * 0.07)), v = normalize(eye - v_at);\n"
    "  // Foam runs to the sand, thins out and starts again.\n"
    "  float wob = 0.02 * sin(p.x * 0.9 + p.y * 0.7) + 0.006 * sin(p.x * 1.7 - p.y * 1.4 + t);\n"
    "  float run = fract(t * 0.11 + 0.15 * sin(p.x * 0.13) + 0.15 * sin(p.y * 0.17)), line = d + wob - (1.0 - run) * 0.3 - 0.05;\n"
    "  float foam = (1.0 - smoothstep(0.0, 0.02, abs(line))) * clamp(0.55 + 0.35 * g.x, 0.0, 1.0) * smoothstep(0.0, 0.3, run) * (1.0 - smoothstep(0.8, 1.0, run)) * 0.5 + (1.0 - smoothstep(0.05, 0.10, d + wob)) * 0.2;\n"
    "  vec4 c = mix(vec4(0.50, 0.83, 0.84, 0.45), vec4(0.20, 0.55, 0.72, 1.0), smoothstep(0.08, 0.95, d));\n"
    "  c.rgb = counted(c.rgb);\n"
    "  float rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0), spark = pow(clamp(dot(n, normalize(v + sun)), 0.0, 1.0), 220.0);\n"
    "  vec3 color = c.rgb * (above + light * 0.55 * clouds()) + above * rim * 0.6 + light * spark * 1.4;\n"
    "  result = vec4(finish(mix(color, above + light * 0.6, foam), v_at), clamp(c.a + rim * 0.3 + spark + foam, 0.0, 1.0));\n"
    "  // In the snow the shore freezes over.\n"
    "  float ice = min(snow * 1.4, 1.0) * (1.0 - smoothstep(0.20, 0.27, d + wob * 2.0));\n"
    "  if (ice > 0.0) result = mix(result, vec4(finish(vec3(0.62, 0.76, 0.84) * (above + light * 0.6) + light * spark, v_at), 0.92), ice);\n"
    "}\n"
    "#else\n"
    "#ifdef FINE\n"
    "in vec3 v_own; uniform sampler2D bumps, map; uniform vec3 pale, deep;\n"
    "uniform vec4 coating; // how rough, how much of a metal, how deep the bumps are, and whether `map` counts\n"
    "uniform vec2 grain; // which pattern, and how many patches to a metre\n"
    "float lot(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y) * p.z); }\n"
    "float patches(vec3 p) {\n"
    "  vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); vec2 o = vec2(0.0, 1.0);\n"
    "  return mix(mix(mix(lot(i), lot(i + o.yxx), f.x), mix(lot(i + o.xyx), lot(i + o.yyx), f.x), f.y),\n"
    "             mix(mix(lot(i + o.xxy), lot(i + o.yxy), f.x), mix(lot(i + o.xyy), lot(i + o.yyy), f.x), f.y), f.z);\n"
    "}\n"
    "// What is finer than a pixel gives way to its mean, or it would flicker.\n"
    "float cloudy(vec3 p, float pixel) {\n"
    "  float sum = 0.0, part = 0.5;\n"
    "  for (int i = 0; i < 4; i++) { sum += part * mix(patches(p), 0.5, smoothstep(0.4, 1.2, pixel)); p = p * 2.03 + vec3(1.7, 9.2, 3.1); pixel *= 2.03; part *= 0.5; }\n"
    "  return sum / 0.9375;\n"
    "}\n"
    "// From 0 for `pale` to 1 for `deep`. Seen in the model's own space, with its height in z.\n"
    "float grained() {\n"
    "  vec3 p = vec3(v_own.x, -v_own.z, v_own.y) * grain.y + 0.0001234;\n"
    "  float pixel = max(length(dFdx(p)), length(dFdy(p)));\n"
    "  if (grain.x < 1.5) return cloudy(p, pixel);\n"
    "  if (grain.x < 2.5) {\n"
    "    // Rings around an axis along x, beside the thing, as in a board. Each darkens slowly and ends at once; fibres run along.\n"
    "    float ring = (length(vec2(p.y + 3.7, p.z * 1.6 + 2.3)) + 0.8 * cloudy(p * vec3(0.35, 0.7, 0.7), pixel * 0.7)) * 8.0, late = fract(ring);\n"
    "    late = late * late * late * smoothstep(1.0, 0.9, late) * (0.4 + 0.6 * lot(vec3(floor(ring), 5.0, 9.0)));\n"
    "    float fibre = mix(patches(p * vec3(0.8, 24.0, 24.0)), 0.5, smoothstep(0.4, 1.2, pixel * 24.0));\n"
    "    return clamp(0.75 * mix(late, 0.2, smoothstep(0.4, 1.2, pixel * 8.0)) + 0.55 * (fibre - 0.25), 0.0, 1.0);\n"
    "  }\n"
    "  if (grain.x < 3.5) return pow(1.0 - abs(sin(p.x * 0.6 + p.z * 0.4 + 6.0 * cloudy(p * 0.8, pixel * 0.8))), 6.0) * 0.85 + 0.15 * cloudy(p * 3.0, pixel * 3.0);\n"
    "  if (grain.x < 4.5) {\n"
    "    // Bricks are two patches long and lie in every other row half a brick further.\n"
    "    float row = p.z * 1.6, off = mod(floor(row), 2.0) * 0.5;\n"
    "    vec3 facing = abs(normalize(cross(dFdx(v_own), dFdy(v_own)))), in_brick = fract(vec3(p.x * 0.5 + off, p.y * 0.5 + off, row));\n"
    "    float soft = pixel * 0.5, joint = 0.0;\n"
    "    if (facing.x < 0.9) joint = max(joint, 1.0 - smoothstep(0.06 - soft, 0.06 + soft, in_brick.x));\n"
    "    if (facing.z < 0.9) joint = max(joint, 1.0 - smoothstep(0.06 - soft, 0.06 + soft, in_brick.y));\n"
    "    if (facing.y < 0.9) joint = max(joint, 1.0 - smoothstep(0.12 - soft, 0.12 + soft, in_brick.z));\n"
    "    return mix(mix(0.15 * cloudy(p * 3.0, pixel * 3.0), 1.0, joint), 0.24, smoothstep(0.5, 1.5, pixel));\n"
    "  }\n"
    "  return mix(mod(floor(p.x) + floor(p.y) + floor(p.z), 2.0), 0.5, smoothstep(0.5, 1.5, pixel));\n"
    "}\n"
    "// The normal with the bumps of a picture on it. Which way the picture lies comes from the corners around, so a model needs no tangents.\n"
    "vec3 bumped(vec3 n) {\n"
    "  vec3 a = dFdx(v_at), b = dFdy(v_at); vec2 s = dFdx(v_uv), t = dFdy(v_uv);\n"
    "  vec3 c = cross(b, n), d = cross(n, a), right = c * s.x + d * t.x, up = c * s.y + d * t.y;\n"
    "  float size = max(dot(right, right), dot(up, up));\n"
    "  if (!(size > 0.0)) return n;\n"
    "  // The rows of a picture run down, so its up is against `v`.\n"
    "  vec3 k = texture(bumps, v_uv).xyz * 2.0 - 1.0; k.xy *= coating.z;\n"
    "  return normalize((right * k.x - up * k.y) * inversesqrt(size) + n * max(k.z, 0.05));\n"
    "}\n"
    "// What a mirror would show: no picture of the world, only its sky, its brighter rim and the ground.\n"
    "vec3 around(vec3 way, float rough) {\n"
    "  float wide = 0.06 + rough;\n"
    "  // Half grey, for the clouds and walls that are not there; a plain blue sky would take the colour out of gold.\n"
    "  vec3 tone = mix(sky, vec3(dot(sky, vec3(0.3, 0.6, 0.1))), 0.65);\n"
    "  vec3 above = tone * mix(1.15, 0.72, smoothstep(-0.2 * rough, 0.5 + rough, way.y)), below = (real > 0.5 ? 0.16 : 0.42) * ground * air + (real > 0.5 ? 0.04 : 0.1) * sun_color;\n"
    "  return mix(below, above, smoothstep(-wide, wide, way.y));\n"
    "}\n"
    "#endif\n"
    "void main() {\n"
    "  vec3 n = normalize(v_normal);\n"
    "  vec2 where = v_uv;\n"
    "  if (wrap > 0.5) { vec3 w = abs(n); where = 0.55 * (w.y > max(w.x, w.z) ? v_at.xz : w.x > w.z ? v_at.zy : v_at.xy); }\n"
    "  vec4 skin = texture(picture, where);\n"
    "  float alpha = 1.0;\n"
    "#ifdef CUT\n"
    "  alpha = skin.a * v_alpha;\n"
    "  // Where the picture has several samples a pixel, the edge covers some of them.\n"
    "  if (soft > 0.5) alpha = clamp((alpha - 0.5) / max(fwidth(alpha), 0.0001) + 0.5, 0.0, 1.0);\n"
    "  if (alpha < (soft > 0.5 ? 0.05 : 0.5)) discard;\n"
    "#endif\n"
    "#ifdef VEIL\n"
    "  if (kind > 0.5) alpha = skin.a * v_alpha;\n"
    "  if (kind < 1.5 && alpha < 0.5) discard;\n"
    "  if (kind < 1.5) alpha = 1.0;\n"
    "#endif\n"
    "#ifdef FINE\n"
    "  vec3 color = counted(v_color * skin.rgb * (grain.x > 0.5 ? mix(pale, deep, grained()) : vec3(1.0)));\n"
    "  float rough = coating.x, metal = coating.y;\n"
    "  if (coating.w > 0.5) { vec3 m = texture(map, v_uv).rgb; rough *= m.g; metal *= m.b; }\n"
    "  if (coating.z != 0.0) n = bumped(n);\n"
    "  float edge = max(rough * rough, 0.004), tight = clamp(2.0 / (edge * edge), 2.0, 600.0);\n"
    "#else\n"
    "  const float tight = 90.0;\n"
    "  vec3 color = counted(v_color * skin.rgb);\n"
    "#endif\n"
    "  // No weather comes in under the roof.\n"
    "  float open = v_open * (all(lessThan(abs(v_at.xz - roof.xy), roof.zw)) ? 0.0 : 1.0), up = smoothstep(0.25, 0.8, n.y) * open;\n"
    "#ifdef VEIL\n"
    "  if (kind > 1.5) open = up = 0.0;\n"
    "#endif\n"
    "  if (open > 0.5 && leaves.a + snow + wet > 0.0) {\n"
    "    float most = max(color.g, 0.001), green = clamp((color.g - max(color.r, color.b)) / most * 7.0, 0.0, 1.0);\n"
    "    vec3 turned = leaves.rgb * most;\n"
    "#ifdef CUT\n"
    "    // Blossom gives way to leaves, and no two trees turn quite alike.\n"
    "    float pink = clamp((color.b - color.g) / max(color.r, 0.001) * 6.0, 0.0, 1.0) * step(color.b, color.r) * leaves.a;\n"
    "    color = mix(color, color.r * vec3(0.30, 0.52, 0.13), pink); green = max(green, pink);\n"
    "    float other = 0.5 + 0.5 * sin(v_at.x * 0.55 + 2.0 * sin(v_at.z * 0.47));\n"
    "    // Pines, whose green is nearer to blue, keep it when the others turn.\n"
    "    if (leaves.r > leaves.g) green *= 1.0 - 0.9 * smoothstep(0.20, 0.30, color.b / most) * (1.0 - pink);\n"
    "    turned = leaves.rgb * max(color.g, 0.001) * mix(vec3(1.0), vec3(1.05, 0.62, 0.7), other * clamp(leaves.r - leaves.g, 0.0, 1.0));\n"
    "#endif\n"
    "    // Grass turns less than leaves do.\n"
    "#ifndef CUT\n"
    "    turned = mix(turned, vec3(0.92, 0.74, 0.30) * most, clamp(leaves.r - leaves.g, 0.0, 1.0));\n"
    "#endif\n"
    "    color = mix(color, turned, green * leaves.a * (wrap < 0.5 ? 1.0 : smoothstep(0.9, 0.97, n.y)));\n"
    "    // Snow lies on what looks up: thick on grass, thin on paths and tilled earth.\n"
    "    float drift = 0.5 + 0.5 * sin(v_at.x * 1.1 + 1.7 * sin(v_at.z * 0.8)) * sin(v_at.z * 0.9 + 1.3 * sin(v_at.x * 0.6));\n"
    "#ifdef CUT\n"
    "    float lies = 0.72;\n"
    "#else\n"
    "    float lies = wrap > 0.5 ? 0.86 : mix(0.30 + 0.25 * drift, 0.80 + 0.16 * drift, green);\n"
    "#endif\n"
    "    color = mix(color * (1.0 - 0.3 * wet * up), vec3(0.76, 0.83, 0.92), snow * up * lies * (1.0 - clamp(v_shine, 0.0, 1.0)));\n"
    "  }\n"
    "  float facing = dot(n, sun), bright = real > 0.5 ? clamp((facing + 0.25) / 1.25, 0.0, 1.0) : max(facing, 0.0);\n"
    "#ifdef CUT\n"
    "  // The sun shines through leaves.\n"
    "  if (real > 0.5) bright = bright * 0.8 + 0.2 * clamp(dot(normalize(v_at - eye), sun) * 0.5 + 0.5, 0.0, 1.0);\n"
    "#endif\n"
    "  float sunny = sunlight() * clouds();\n"
    "  vec3 light = bright * sunny * 0.75 * sun_color + mix(0.22 * ground, vec3(0.38), n.y * 0.5 + 0.5) * air;\n"
    "  vec3 look = normalize(eye - v_at), sparkle = vec3(0.0);\n"
    "  for (int i = 0; i < 8; i++) {\n"
    "    int id = int((i < 4 ? v_lit.x : v_lit.y) >> uint(i % 4 * 8) & 255u);\n"
    "    if (id == 255) break;\n"
    "    // Three rows for each lamp: place and reach, colour and edge, way.\n"
    "    vec4 place = lamps[id * 3], tone = lamps[id * 3 + 1];\n"
    "    vec3 way = place.xyz - v_at;\n"
    "    float far = length(way), near = clamp(1.0 - far / place.w, 0.0, 1.0);\n"
    "    if (near <= 0.0) continue;\n"
    "    way /= max(far, 0.001);\n"
    "    float k = far * far / (place.w * place.w), falls = real > 0.5 ? (1.0 - k * k) * (1.0 - k * k) / max(far * far, 0.01) : near * near;\n"
    "    vec3 beam = tone.rgb * falls * smoothstep(tone.w, mix(tone.w, 1.0, 0.35), dot(-way, lamps[id * 3 + 2].xyz));\n"
    "    light += beam * (real > 0.5 ? clamp(dot(n, way) * 0.7 + 0.3, 0.0, 1.0) : max(dot(n, way) * 0.85 + 0.15, 0.0));\n"
    "    sparkle += beam * pow(max(dot(reflect(-way, n), look), 0.0), tight);\n"
    "  }\n"
    "#ifdef FINE\n"
    "  // Every smooth surface mirrors a little, more so from the side; a metal mirrors in its own colour and does nothing else. What is not a\n"
    "  // metal loses it on the way to half rough, where surfaces without a finish begin.\n"
    "  vec3 halfway = normalize(look + sun), head = mix(vec3(real > 0.5 ? 0.04 : 0.08), color, metal);\n"
    "  float slant = 1.0 - clamp(dot(n, look), 0.0, 1.0), spread = pow(max(dot(n, halfway), 0.0), 2.0) * (edge * edge - 1.0) + 1.0;\n"
    "  vec3 share = (head + max(vec3(1.0 - rough) - head, 0.0) * pow(slant, 5.0)) * max(metal, clamp((0.5 - rough) * 4.0, 0.0, 1.0));\n"
    "  float spot = min(edge * edge / (12.57 * spread * spread), 12.0) * clamp(facing * 4.0, 0.0, 1.0) * sunny;\n"
    "  // What stands around it is not known, but stands in the same light, so that metal shines in the lamplight too.\n"
    "  vec3 mirrored = share * (mix(around(reflect(-look, n), rough), light, 0.3 + 0.5 * rough) + sun_color * spot + sparkle * min(tight * 0.1, 6.0));\n"
    "  color = color * (light + v_shine * shine) * (1.0 - metal) * (1.0 - share) + counted(v_glow);\n"
    "#ifdef VEIL\n"
    "  if (kind < 1.5) color += mirrored;\n"
    "#else\n"
    "  color += mirrored;\n"
    "#endif\n"
    "#else\n"
    "  color = color * (light + v_shine * shine) + counted(v_glow);\n"
    "#endif\n"
    "  // Wet ground gives back some of the sky.\n"
    "  if (wet > 0.0) color += wet * up * (air * 0.133 * pow(1.0 - max(dot(n, look), 0.0), 2.0) + sun_color * 0.1875 * pow(max(dot(n, normalize(look + sun)), 0.0), 30.0));\n"
    "#ifdef VEIL\n"
    "#ifdef FINE\n"
    "  if (kind > 1.5) {\n"
    "    // What glass mirrors lies over what shines through it.\n"
    "    float covers = clamp(max(max(mirrored.r, mirrored.g), mirrored.b), 0.0, 1.0), all = alpha + (1.0 - alpha) * covers;\n"
    "    color = (color * alpha + mirrored) / max(all, 0.001); alpha = all;\n"
    "  }\n"
    "#else\n"
    "  if (kind > 1.5) {\n"
    "    // Seen from the side, glass and water show the sky, and somewhere the sun.\n"
    "    float rim = 0.75 * pow(1.0 - max(dot(n, look), 0.0), 4.0);\n"
    "    float glint = pow(max(dot(reflect(-sun, n), look), 0.0), 180.0) * sunny;\n"
    "    color = mix(mix(color, sky, rim), sun_color, glint) + sparkle;\n"
    "    alpha = max(alpha + (1.0 - alpha) * rim, max(glint, min(max(sparkle.r, sparkle.g), 1.0)));\n"
    "  }\n"
    "#endif\n"
    "  alpha *= v_fade;\n"
    "#endif\n"
    "  result = vec4(finish(color, v_at), alpha);\n"
    "}\n"
    "#endif\n";

// `box` is the place and the size, `kind` how soft and how glowing.
static const char *PUFF_VERTEX =
    "layout(location=0) in vec4 box; layout(location=1) in vec4 color; layout(location=2) in vec2 kind;\n"
    "uniform mat4 clip; uniform vec3 eye; out vec2 v_corner; out vec3 v_at; flat out vec4 v_color; flat out vec2 v_kind;\n"
    "void main() {\n"
    "  v_corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;\n"
    "  vec3 back = normalize(eye - box.xyz);\n"
    "  vec3 right = normalize(cross(abs(back.y) > 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0), back));\n"
    "  v_at = box.xyz + (right * v_corner.x + cross(back, right) * v_corner.y) * box.w * 0.5;\n"
    "  v_color = color; v_kind = kind; gl_Position = clip * vec4(v_at, 1.0);\n"
    "}\n";
static const char *PUFF_FRAGMENT =
    AIR
    "in vec2 v_corner; in vec3 v_at; flat in vec4 v_color; flat in vec2 v_kind; uniform vec3 light; out vec4 result;\n"
    "void main() {\n"
    "  float cover = v_color.a * (1.0 - smoothstep(1.0 - clamp(v_kind.x, 0.03, 1.0), 1.0, length(v_corner)));\n"
    "  float haze = haze_at(v_at);\n"
    "  // Glowing ones add their light, so haze takes it away; others are as bright as the day and turn into haze.\n"
    "  result = vec4(shown(mix(counted(v_color.rgb) * mix(light, vec3(1.0), v_kind.y), sky, haze * (1.0 - v_kind.y)) * (1.0 - haze * v_kind.y)) * cover, cover * (1.0 - v_kind.y));\n"
    "}\n";

static const char *FLAT_VERTEX =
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
static const char *FLAT_FRAGMENT =
    "in vec2 v_at, v_uv; flat in vec2 v_half; flat in vec4 v_color; flat in vec3 v_kind; uniform sampler2D letters, sheet; out vec4 result;\n"
    "void main() {\n"
    "  // A piece of the picture with the buttons and icons.\n"
    "  if (v_kind.z > 1.5) { result = texture(sheet, v_uv) * v_color; return; }\n"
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
    "    // A soft edge, a ring, or a filled shape.\n"
    "    cover = v_kind.y < 0.0 ? clamp(0.5 - d, 0.0, 1.0) * clamp(0.5 + d - v_kind.y, 0.0, 1.0) : v_kind.y > 0.0 ? smoothstep(0.0, 1.0, -d / (2.0 * v_kind.y)) : clamp(0.5 - d, 0.0, 1.0);\n"
    "  }\n"
    "  result = vec4(v_color.rgb, v_color.a * cover);\n"
    "}\n";

static const char *DEPTH_ONLY =
    "#ifdef CUT\n"
    "in vec2 v_uv; in float v_alpha; uniform sampler2D picture;\n"
    "void main() { if (texture(picture, v_uv).a * v_alpha < 0.5) discard; }\n"
    "#else\n"
    "void main() {}\n"
    "#endif\n";

int render_trapped(const char *where, char *error, int size) {
    int32_t code = blood_last_trap_code();
    if (code) snprintf(error, size, "trap %d in %s", (int)code, where);
    return code != 0;
}

static int attach(GLuint program, GLenum kind, const char *define, const char *text, char *error, int size) {
    GLuint shader = glCreateShader(kind);
    const char *pieces[] = {SHADER_HEADER, define, text};
    glShaderSource(shader, 3, pieces, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) glGetShaderInfoLog(shader, size, NULL, error);
    glAttachShader(program, shader);
    glDeleteShader(shader);
    return ok;
}

static GLuint link(const char *define, const char *vertex, const char *fragment, char *error, int size) {
    GLuint id = glCreateProgram();
    if (!attach(id, GL_VERTEX_SHADER, define, vertex, error, size) || !attach(id, GL_FRAGMENT_SHADER, define, fragment, error, size)) return 0;
    glLinkProgram(id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) glGetProgramInfoLog(id, size, NULL, error);
    return ok ? id : 0;
}

static int build(Program *p, const char *define, const char *vertex, const char *fragment, char *error, int size) {
    if (!(p->id = link(define, vertex, fragment, error, size))) return 0;
#define FIND(name) p->name = glGetUniformLocation(p->id, #name)
    FIND(clip); FIND(eye); FIND(sun); FIND(sky); FIND(joints); FIND(shade); FIND(shadow); FIND(picture); FIND(haze_end); FIND(kind); FIND(sun_color); FIND(air);
    FIND(soft); FIND(wrap); FIND(time); FIND(ground); FIND(strength); FIND(clear); FIND(shine); FIND(real); FIND(leaves); FIND(roof); FIND(snow); FIND(wet); FIND(mist);
    FIND(bumps); FIND(map); FIND(coating); FIND(grain); FIND(pale); FIND(deep);
#undef FIND
    p->lamps = glGetUniformLocation(p->id, "lamps[0]");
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
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    if (!ok) snprintf(error, size, "this GPU cannot draw a %d shadow map", (int)shadow_size);
    return ok;
}

// Makes room for a picture of this size. Returns 0 when the GPU cannot, and then the full picture is drawn.
static int make_small(GLsizei width, GLsizei height) {
    if (!stretch_program) return 0;
    if (small_width == width && small_height == height) return 1;
    if (!small_target) {
        glGenFramebuffers(1, &small_target);
        glGenFramebuffers(1, &small_gathered);
        glGenRenderbuffers(1, &small_color);
        glGenRenderbuffers(1, &small_depth);
        glGenTextures(1, &small_picture);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, small_color);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, small_depth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, width, height);
    glBindTexture(GL_TEXTURE_2D, small_picture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, small_gathered);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, small_picture, 0);
    int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, small_target);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, small_color);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, small_depth);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    small_width = ok ? width : 0;
    small_height = ok ? height : 0;
    if (!ok) stretch_program = 0; // do not try again every picture
    return ok;
}

// Gathers the samples of the small picture and stretches it over the window.
static void stretch(int width, int height) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, small_target);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, small_gathered);
    glBlitFramebuffer(0, 0, small_width, small_height, 0, 0, small_width, small_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
#ifdef __ANDROID__
    // Tells the phone's GPU that it need not carry these to memory.
    const GLenum used[] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, used);
#endif
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(stretch_program);
    glUniform1i(glGetUniformLocation(stretch_program, "picture"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, small_picture);
    glBindVertexArray(stretch_array);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_CULL_FACE);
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

// Unpacks picture `id` of a model, or a whole PNG file when `id` is negative. Returns 0 past the last picture, which leaves
// `error` empty, or after writing the reason there.
static GLuint open_picture(const unsigned char *file, size_t bytes, int id, const char *name, char *error, int size) {
    engine_draw_Size area = {0};
    int32_t working = id < 0 ? engine_image_size(file, bytes, &area) : engine_picture_size(file, bytes, (uint32_t)id, &area), done = working;
    if (render_trapped(name, error, size) || !working) return 0;
    GLuint made = 0;
    if (working > 0) {
        size_t room = (size_t)area.width * area.height * 4;
        unsigned char *raw = malloc((size_t)working), *pixels = malloc(room);
        done = !raw || !pixels ? -2 : id < 0 ? engine_image(file, bytes, raw, (size_t)working, pixels, room)
                                             : engine_picture(file, bytes, (uint32_t)id, raw, (size_t)working, pixels, room);
        if (!render_trapped(name, error, size) && done > 0) made = make_picture(pixels, (int)area.width, (int)area.height);
        free(raw);
        free(pixels);
    }
    if (!made && !error[0]) snprintf(error, size, "cannot use picture %d in %s (%d)", id < 0 ? 0 : id, name, (int)done);
    return made;
}

// A picture that several models share is read once.
static GLuint share(const char *name, ReadAsset read, void *host, char *error, int size) {
    for (int i = 0; i < shared_count; i++) if (!strcmp(shared[i].name, name)) return shared[i].id;
    if (shared_count == MAX_SHARED) { snprintf(error, size, "more than %d shared pictures", MAX_SHARED); return 0; }
    size_t bytes = 0;
    unsigned char *file = read(host, name, &bytes);
    if (!file) { snprintf(error, size, "missing picture %s", name); return 0; }
    GLuint id = open_picture(file, bytes, -1, name, error, size);
    free(file);
    if (!id) return 0;
    snprintf(shared[shared_count].name, sizeof shared[0].name, "%s", name);
    return shared[shared_count++].id = id;
}

static int load_pictures(const unsigned char *file, size_t bytes, const char *name, ReadAsset read, void *host, char *error, int size) {
    error[0] = 0;
    for (uint32_t id = 0; id < MAX_PICTURES; id++) {
        char other[64];
        int32_t length = engine_picture_name(file, bytes, id, (uint8_t *)other, sizeof other - 1);
        if (render_trapped(name, error, size)) return 0;
        if (length < 0) { snprintf(error, size, "cannot use picture %u in %s (%d)", (unsigned)id, name, (int)length); return 0; }
        other[length] = 0;
        pictures[id] = length ? share(other, read, host, error, size) : open_picture(file, bytes, (int)id, name, error, size);
        if (!pictures[id]) return !error[0];
    }
    return 1;
}

// Gives corners whose materials have the same finish the same number, so that they can be one part, and keeps the finishes by that number.
// Returns 0 after writing the reason to `error`.
static struct { uint32_t number; engine_draw_Finish finish; } finishes[MAX_PARTS];
static int finish_count;
static int load_finishes(const unsigned char *file, size_t bytes, Vertex *vertices, int count, const char *name, char *error, int size) {
    uint32_t last = 0, same = 0;
    finish_count = 0;
    for (int i = 0; i < count; i++) {
        uint32_t number = vertices[i].look / FINISH;
        if (number != last) {
            engine_draw_Finish found = {0};
            int32_t done = number ? engine_finish(file, bytes, number, &found) : 0;
            if (render_trapped(name, error, size)) return 0;
            if (done < 0) { snprintf(error, size, "cannot use material %u in %s (%d)", (unsigned)number - 1, name, (int)done); return 0; }
            last = number;
            same = 0;
            for (int k = 0; k < finish_count && done > 0 && !same; k++) if (!memcmp(&finishes[k].finish, &found, sizeof found)) same = finishes[k].number;
            // A model with more finishes than parts is refused for its parts.
            if (done > 0 && !same) { same = number; if (finish_count < MAX_PARTS) { finishes[finish_count].number = number; finishes[finish_count++].finish = found; } }
        }
        vertices[i].look = vertices[i].look % FINISH + same * FINISH;
    }
    return 1;
}

static void find_finish(Part *p) {
    for (int k = 0; k < finish_count; k++) {
        if (finishes[k].number != p->look / FINISH) continue;
        p->fine = 1;
        p->finish = finishes[k].finish;
        p->bumps = p->finish.bumps && p->finish.bumps <= MAX_PICTURES ? pictures[p->finish.bumps - 1] : 0;
        p->map = p->finish.map && p->finish.map <= MAX_PICTURES ? pictures[p->finish.map - 1] : 0;
    }
}

static int make_parts(int mesh, const Vertex *vertices, int count, char *error, int size) {
    int n = 0;
    meshes[mesh].kinds = meshes[mesh].looks = 0;
    meshes[mesh].skinned = meshes[mesh].fine = 0;
    for (int i = 0; i < count; i++) {
        meshes[mesh].skinned |= vertices[i].weights.x > 0;
        if (i && vertices[i].image == vertices[i - 1].image && vertices[i].clear == vertices[i - 1].clear && vertices[i].look == vertices[i - 1].look) continue;
        if (n == MAX_PARTS) { snprintf(error, size, "a mesh changes its material more than %d times", MAX_PARTS); return 0; }
        if (n) meshes[mesh].part[n - 1].count = i - meshes[mesh].part[n - 1].first;
        uint32_t image = vertices[i].image;
        meshes[mesh].part[n++] = (Part){i, count - i, image ? pictures[image - 1] : white, vertices[i].clear < KINDS ? vertices[i].clear : SOLID, vertices[i].look, .fine = 0};
        if (vertices[i].look >= FINISH) find_finish(&meshes[mesh].part[n - 1]);
        meshes[mesh].fine |= meshes[mesh].part[n - 1].fine;
        meshes[mesh].kinds |= ONLY(meshes[mesh].part[n - 1].kind);
        meshes[mesh].looks |= vertices[i].look;
    }
    for (int k = 0; k < n; k++) {
        Part *p = &meshes[mesh].part[k];
        for (int i = p->first; i < p->first + p->count; i++)
            for (int a = 0; a < 3; a++) p->centre[a] += (&vertices[i].at.x)[a] / (float)p->count;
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

// The ball around a thing where it stands: writes its middle and returns its radius. Bones can reach out, so a
// character counts as twice its size.
static float ball(const Draw *draw, float *at) {
    const float *m = &draw->model.a.x, *c = meshes[draw->mesh].centre;
    float size = 0;
    for (int k = 0; k < 3; k++) at[k] = m[k] * c[0] + m[4 + k] * c[1] + m[8 + k] * c[2] + m[12 + k];
    // The longest stretch, squared: exact for even sizes, and never too small for a skewed matrix.
    for (int a = 0; a < 3; a++) {
        float sum = 0;
        for (int b = 0; b < 3; b++) sum += fabsf(m[a * 4] * m[b * 4] + m[a * 4 + 1] * m[b * 4 + 1] + m[a * 4 + 2] * m[b * 4 + 2]);
        if (sum > size) size = sum;
    }
    return meshes[draw->mesh].radius * sqrtf(size) * (draw->skinned ? 2.0f : 1.001f);
}

// Whether any of the mesh may lie inside the view `clip`.
static int in_view(const engine_space_Mat4 *clip, const Draw *draw) {
    // Where a game moves the bones itself, nobody knows how far they reach.
    if (draw->skinned && !rigs[draw->mesh].joints) return 1;
    const float *v = &clip->a.x;
    float at[3], radius = ball(draw, at);
    // Each side of the view is the last row of the matrix plus or minus one of the others.
    for (int side = 0; side < 6; side++) {
        float p[4], sign = side & 1 ? -1.0f : 1.0f;
        for (int k = 0; k < 4; k++) p[k] = v[k * 4 + 3] + sign * v[k * 4 + side / 2];
        float gap = p[0] * at[0] + p[1] * at[1] + p[2] * at[2] + p[3];
        if (gap < -radius * sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2])) return 0;
    }
    return 1;
}

// Reads a model file as mesh `id`. Returns the vertex count, or -1 after writing the reason to `error`.
static int unpack(uint32_t id, const char *name, const unsigned char *file, size_t bytes, Vertex *vertices, ReadAsset read, void *host, char *error, int size) {
    int32_t count = engine_model(file, bytes, vertices, MAX_VERTICES);
    int trapped = render_trapped(name, error, size);
    int skinned = 0;
#ifndef MARROW_EDITOR
    // A model with bones may bring clips along; without them the game moves the bones itself. In the editor everything stands still.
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
    finish_count = 0;
    if (!trapped && count > 0) trapped = !load_pictures(file, bytes, name, read, host, error, size) || !load_finishes(file, bytes, vertices, count, name, error, size);
    if (trapped) return -1;
    if (count <= 0) { snprintf(error, size, "cannot use model %s (%d)", name, (int)count); return -1; }
    return count;
}

// Fills `vertices` with built-in mesh `id`, or with a model file once those run out.
// Returns the vertex count, 0 when nothing is left, or -1 after writing the reason to `error`.
static int fetch(uint32_t id, Vertex *vertices, ReadAsset read, void *host, char *error, int size) {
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
    int count = unpack(id, name, file, bytes, vertices, read, host, error, size);
    free(file);
    if (count < 0) return -1;
#ifdef MARROW_EDITOR
    engine_editor_ready(host, id - built_in, vertices, (size_t)count);
    if (render_trapped("engine_editor_ready", error, size)) return -1;
#endif
    return count;
}

static int open_flat(ReadAsset read, void *host, char *error, int size) {
    if (!(flat_program = link("", FLAT_VERTEX, FLAT_FRAGMENT, error, size))) return 0;
    flat_screen = glGetUniformLocation(flat_program, "screen");
    flat_letters = glGetUniformLocation(flat_program, "letters");
    flat_sheet = glGetUniformLocation(flat_program, "sheet");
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
    sheet = white;
    uint32_t called = engine_sheet_asset((uint8_t *)name, sizeof name - 1);
    if (render_trapped("engine_sheet_asset", error, size)) return 0;
    if (called >= sizeof name) { snprintf(error, size, "the sheet's name is longer than %d letters", (int)sizeof name - 1); return 0; }
    name[called] = 0;
    if (called && !(sheet = share(name, read, host, error, size))) return 0;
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

static int open_puffs(char *error, int size) {
    if (!build(&puff, "", PUFF_VERTEX, PUFF_FRAGMENT, error, size)) return 0;
    puff_light = glGetUniformLocation(puff.id, "light");
    glGenVertexArrays(1, &puff_array);
    glBindVertexArray(puff_array);
    glGenBuffers(1, &puff_buffer);
    glBindBuffer(GL_ARRAY_BUFFER, puff_buffer);
    const size_t offsets[] = {offsetof(Puff, at), offsetof(Puff, color), offsetof(Puff, soft)};
    for (GLuint i = 0; i < 3; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, i < 2 ? 4 : 2, GL_FLOAT, GL_FALSE, sizeof(Puff), (void *)offsets[i]);
        glVertexAttribDivisor(i, 1);
    }
    return 1;
}

// Hands the triangles of mesh `id` to the GPU, where corners that are the same are kept once. Changes `vertices`.
static void upload(uint32_t id, Vertex *vertices, int count) {
    enum { SLOTS = 1 << 17 };
    static int32_t slots[SLOTS];
    static uint16_t index[MAX_VERTICES];
    int kept = 0;
    meshes[id].count = count;
    measure((int)id, vertices, count);
    memset(slots, -1, sizeof slots);
    for (int i = 0; i < count; i++) {
        const Vertex v = vertices[i];
        uint32_t hash = 2166136261u, words[sizeof v / 4];
        memcpy(words, &v, sizeof words);
        for (size_t k = 0; k < sizeof words / sizeof *words; k++) hash = (hash ^ words[k]) * 16777619u, hash ^= hash >> 15;
        uint32_t at = hash % SLOTS;
        while (slots[at] >= 0 && memcmp(&vertices[slots[at]], &v, sizeof v)) at = (at + 1) % SLOTS;
        if (slots[at] < 0) { slots[at] = kept; vertices[kept++] = v; }
        index[i] = (uint16_t)slots[at];
    }
    glGenVertexArrays(1, &meshes[id].array);
    glBindVertexArray(meshes[id].array);
    glGenBuffers(1, &meshes[id].buffer);
    glBindBuffer(GL_ARRAY_BUFFER, meshes[id].buffer);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)kept * sizeof *vertices), vertices, GL_STATIC_DRAW);
    glGenBuffers(1, &meshes[id].index);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, meshes[id].index);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * sizeof *index), index, GL_STATIC_DRAW);
    const size_t offsets[] = {offsetof(Vertex, at), offsetof(Vertex, normal), offsetof(Vertex, color),
                              offsetof(Vertex, bones), offsetof(Vertex, weights), offsetof(Vertex, uv), offsetof(Vertex, alpha), offsetof(Vertex, glow)};
    const GLint lanes[] = {3, 3, 3, 4, 4, 2, 3, 3};
    for (GLuint i = 0; i < 8; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, lanes[i], GL_FLOAT, GL_FALSE, sizeof *vertices, (void *)offsets[i]);
    }
    for (GLuint i = 8; i < 15; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
}

// Makes the two programs for surfaces with a finish once a model has one, so that a game without any does not wait for them.
static int make_fine(char *error, int size) {
    int fine = 0;
    for (uint32_t i = 0; i < mesh_count && i < MAX_MESHES; i++) fine |= meshes[i].fine;
    if (!fine || veil_fine.id) return 1;
    return build(&paint_fine, "#define FINE\n", VERTEX, FRAGMENT, error, size) && build(&veil_fine, "#define FINE\n#define VEIL\n", VERTEX, FRAGMENT, error, size);
}

int render_open(ReadAsset read, void *host, char *error, int size) {
    if (!load_gl()) { snprintf(error, size, "this computer has no OpenGL 3.3"); return 0; }
    if (!build(&paint, "", VERTEX, FRAGMENT, error, size) || !build(&paint_cut, "#define CUT\n", VERTEX, FRAGMENT, error, size) ||
        !build(&veil, "#define VEIL\n", VERTEX, FRAGMENT, error, size) || !build(&sea, "#define SEA\n", VERTEX, FRAGMENT, error, size) ||
        !build(&cast, "", VERTEX, DEPTH_ONLY, error, size) || !build(&cast_cut, "#define CUT\n", VERTEX, DEPTH_ONLY, error, size) ||
        !(sky_program = link("", SKY_VERTEX, SKY_FRAGMENT, error, size)) || !open_puffs(error, size) || !make_shadow_map(error, size)) return 0;

    // The window may have been lost with everything on the GPU.
    small_target = target = 0;
    paint_fine.id = veil_fine.id = 0;
    small_width = small_height = 0;
    window_samples = -1;
    shared_count = 0;
    glGenVertexArrays(1, &stretch_array);
    // Without it the game goes on, only never smaller than the window.
    if (!(stretch_program = link("", STRETCH_VERTEX, STRETCH_FRAGMENT, error, size)) && size > 0) error[0] = 0;
    glGenBuffers(1, &copies);
    glGenTextures(1, &joint_picture);
    glBindTexture(GL_TEXTURE_2D, joint_picture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, JOINT_ROW * 3, MAX_POSED / JOINT_ROW, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    Vertex *vertices = malloc(MAX_VERTICES * sizeof *vertices);
    if (!vertices) { snprintf(error, size, "out of memory"); return 0; }
    const unsigned char blank[4] = {255, 255, 255, 255};
    white = make_picture(blank, 1, 1);
    int ok = 1;
    memset(rigs, 0, sizeof rigs);
    memset(meshes, 0, sizeof meshes); // what was on the GPU before went with it
#ifndef MARROW_EDITOR
    memset(staged, 0, sizeof staged);
#endif
    baked_count = 0;
    // One round more than there is room for, which must find nothing.
    for (mesh_count = 0; mesh_count <= MAX_MESHES; mesh_count++) {
        int count = fetch(mesh_count, vertices, read, host, error, size);
        if (count < 0) ok = 0;
        if (count > 0 && !make_parts((int)mesh_count, vertices, count, error, size)) ok = 0;
        if (count <= 0 || !ok) break;
        upload(mesh_count, vertices, count);
    }
    own_meshes = mesh_count;
    free(vertices);
    ok = ok && make_fine(error, size) && open_flat(read, host, error, size);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return ok;
}

int render_aside(int width, int height) {
    GLuint parts[2];
    glGenFramebuffers(1, &target);
    glGenRenderbuffers(2, parts);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    const GLenum kinds[] = {GL_RGBA8, GL_DEPTH_COMPONENT24}, places[] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    for (int i = 0; i < 2; i++) {
        glBindRenderbuffer(GL_RENDERBUFFER, parts[i]);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, 0, kinds[i], width, height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, places[i], GL_RENDERBUFFER, parts[i]);
    }
    window_samples = -1;
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

#ifndef MARROW_EDITOR
// Gives back a picture that only one model used. A name that is gone is skipped.
static void forget(GLuint picture) {
    for (int i = 0; i < shared_count; i++) if (shared[i].id == picture) return;
    if (picture && picture != white) glDeleteTextures(1, &picture);
}

// Takes a model of the scene off the GPU. The clips of those after it move up.
static void drop(uint32_t id) {
    for (int k = 0; k < meshes[id].parts; k++) {
        const Part *part = &meshes[id].part[k];
        forget(part->picture);
        forget(part->bumps);
        forget(part->map);
    }
    glDeleteBuffers(1, &meshes[id].buffer);
    glDeleteBuffers(1, &meshes[id].index);
    glDeleteVertexArrays(1, &meshes[id].array);
    memset(&meshes[id], 0, sizeof meshes[id]);
    size_t from = staged[id].from, poses = staged[id].poses;
    memmove(baked + from, baked + from + poses, (baked_count - from - poses) * sizeof *baked);
    baked_count -= poses;
    for (uint32_t i = own_meshes; i < MAX_MESHES && poses; i++) {
        if (i == id || !staged[i].mark || staged[i].from < from) continue;
        staged[i].from -= poses;
        for (uint32_t k = 0; k < rigs[i].count; k++) rigs[i].clips[k].start -= (uint32_t)poses;
    }
    memset(&rigs[id], 0, sizeof rigs[id]);
    memset(&staged[id], 0, sizeof staged[id]);
}

// The mesh of a model file, which is read unless it is there already. Returns 0 after writing the reason to `error`.
static uint32_t stage_model(const char *name, ReadAsset read, void *host, Vertex *vertices, char *error, int size) {
    size_t bytes = 0;
    unsigned char *file = read(host, name, &bytes);
    if (!file) { snprintf(error, size, "missing model %s", name); return 0; }
    uint64_t mark = 14695981039346656037u;
    for (size_t i = 0; i < bytes; i++) mark = (mark ^ file[i]) * 1099511628211u;
    mark |= 1;
    uint32_t id = 0;
    for (uint32_t i = MAX_MESHES; i-- > own_meshes;) {
        if (staged[i].mark == mark && !strcmp(staged[i].name, name)) { free(file); return i; }
        if (!staged[i].mark) id = i;
    }
    if (!id) { snprintf(error, size, "the game and its scene have more than %d models", MAX_MESHES); free(file); return 0; }
    size_t from = baked_count;
    memset(pictures, 0, sizeof pictures);
    int count = unpack(id, name, file, bytes, vertices, read, host, error, size);
    free(file);
    int ok = count > 0 && make_parts((int)id, vertices, count, error, size);
    if (ok) {
        // Pictures that no triangle uses would stay for ever.
        for (int i = 0; i < MAX_PICTURES; i++) {
            int seen = 0;
            for (int k = 0; k < meshes[id].parts; k++) seen |= meshes[id].part[k].picture == pictures[i] || meshes[id].part[k].bumps == pictures[i] || meshes[id].part[k].map == pictures[i];
            if (!seen) forget(pictures[i]);
        }
        engine_stage_measure(vertices, (size_t)count, &staged[id].model);
        upload(id, vertices, count);
        ok = !render_trapped(name, error, size);
    }
    snprintf(staged[id].name, sizeof staged[id].name, "%s", name);
    staged[id].mark = mark;
    staged[id].from = from;
    staged[id].poses = baked_count - from;
    staged[id].model.mesh = id;
    if (id >= mesh_count) mesh_count = id + 1;
    if (ok) return id;
    // A file that failed halfway leaves pictures without a mesh.
    if (!meshes[id].parts) for (int i = 0; i < MAX_PICTURES; i++) forget(pictures[i]);
    drop(id);
    return 0;
}

int render_stage(State *scene, ReadAsset read, void *host, char *error, int size) {
    static engine_set_Model models[MAX_MESHES];
    static char files[MAX_MESHES * 64], why[4096];
    char name[64];
    uint32_t length = engine_stage_asset((uint8_t *)name, sizeof name - 1);
    if (render_trapped("engine_stage_asset", error, size)) return 0;
    if (!length) return 1;
    if (length >= sizeof name) { snprintf(error, size, "the scene's name is longer than %d letters", (int)sizeof name - 1); return 0; }
    name[length] = 0;
    size_t bytes = 0;
    unsigned char *text = read(host, name, &bytes);
    if (!text) { snprintf(error, size, "missing scene %s", name); return 0; }
    length = engine_stage_wrong(text, bytes, (uint8_t *)why, sizeof why);
    int ok = !render_trapped(name, error, size);
    if (ok && length) { snprintf(error, size, "%s: %.*s", name, (int)length, why); ok = 0; }
    if (ok) length = engine_stage_files(text, bytes, (uint8_t *)files, sizeof files - 1);
    ok = ok && !render_trapped(name, error, size);
    Vertex *vertices = ok ? malloc(MAX_VERTICES * sizeof *vertices) : NULL;
    if (ok && !vertices) { snprintf(error, size, "out of memory"); ok = 0; }
    unsigned char used[MAX_MESHES] = {0};
    size_t count = 0;
    files[ok && length < sizeof files ? length : 0] = 0;
    for (char *file = files, *end; ok && (end = strchr(file, '\n')); file = end + 1) {
        *end = 0;
        uint32_t id = stage_model(file, read, host, vertices, error, size);
        if (!id) { ok = 0; break; }
        used[id] = 1;
        models[count++] = staged[id].model;
    }
    free(vertices);
    ok = ok && make_fine(error, size);
    if (ok) {
        engine_stage_open(scene, text, bytes, models, count);
        ok = !render_trapped("engine_stage_open", error, size);
    }
    free(text);
    // The old scene stays whole when the new one fails, so its models may only go now.
    for (uint32_t id = own_meshes; ok && id < MAX_MESHES; id++) if (staged[id].mark && !used[id]) drop(id);
    return ok;
}
#endif

// Where the eye is, and the light a program of the picture works with. `lamps` are sorted, the nearest to the eye first.
typedef struct {
    const engine_space_Mat4 *clip, *shade;
    const float *eye, *sun, *sun_color, *air, *sky;
    float haze_end;
    const engine_draw_Lamp *lamps;
    uint32_t lit;
    const engine_draw_Mood *mood;
} Light;

// The first joint of a character, plus one, or zero for what has no bones. A place outside the poses would show rubbish, so the model
// stands still instead. So does one whose clips are not played.
static uint32_t bones_of(const Draw *draw) {
    uint32_t joints = rigs[draw->mesh].joints ? rigs[draw->mesh].joints : MAX_JOINTS;
    return meshes[draw->mesh].skinned && draw->skinned && draw->skinned - 1 <= MAX_POSED - joints ? draw->skinned : 0;
}

// Sends the joints that are in use to the GPU. A joint goes without its last row, which is always the same.
static void send_joints(const Draw *draws, uint32_t count) {
    static float rows[MAX_POSED * 12];
    uint32_t used = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t first = draws[i].mesh < mesh_count ? bones_of(&draws[i]) : 0, joints = first ? rigs[draws[i].mesh].joints : 0;
        uint32_t end = first ? first - 1 + (joints ? joints : MAX_JOINTS) : 0;
        if (end > used) used = end;
    }
    if (!used) return;
    for (uint32_t i = 0; i < used; i++)
        for (int k = 0; k < 12; k++) rows[i * 12 + (uint32_t)k] = (&posed[i].a.x)[k % 4 * 4 + k / 4];
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, joint_picture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, JOINT_ROW * 3, (GLsizei)((used + JOINT_ROW - 1) / JOINT_ROW), GL_RGBA, GL_FLOAT, rows);
    glActiveTexture(GL_TEXTURE0);
}

static int fades(const Draw *draw) { return !(draw->alpha >= 1); }

static Copy copy_of(const Light *l, const Draw *draw) {
    Copy c = {draw->model, draw->tint, (float)bones_of(draw), draw->alpha < 1 ? draw->alpha : 1, draw->glow, 1, 0, {~0u, ~0u}};
    if (c.skinned > 0 || draw->marks & SHELTERED) c.open = 0;
    // The lamps that reach it.
    float at[3], radius = l->lit ? ball(draw, at) : 0;
    if (c.skinned > 0 && !rigs[draw->mesh].joints) radius = INFINITY; // where a game moves the bones itself, it may stand anywhere
    int n = 0;
    for (uint32_t i = 0; i < l->lit && n < MAX_LAMPS; i++) {
        const engine_draw_Lamp *lamp = &l->lamps[i];
        float x = lamp->at.x - at[0], y = lamp->at.y - at[1], z = lamp->at.z - at[2], room = lamp->reach + radius;
        if (!(lamp->reach > 0) || !(x * x + y * y + z * z < room * room)) continue;
        c.lamps[n / 4] ^= (255u ^ i) << n % 4 * 8;
        n++;
    }
    return c;
}

// Where the copies of this pass lie in `copies`. Those of mesh `m` begin at `from[m]` and end where the next begin. Things that fade come
// after all others, as each is drawn alone; `place` finds them. Zero in `place` means that a thing is not drawn, and one the first copy.
static GLsizei from[MAX_MESHES + 1];
static uint16_t place[MAX_DRAWS];

// Chooses what to draw and sends it. With `cull` what is not in view stays out. With `casting` it is for the shadow map, and things whose
// radius is under `least` stay out too.
static void gather(const Light *l, const Draw *draws, uint32_t count, int cull, int casting, float least) {
    static Copy sorted[MAX_DRAWS];
    static GLsizei next[MAX_MESHES];
    memset(next, 0, sizeof next);
    for (uint32_t i = 0; i < count; i++) {
        const Draw *d = &draws[i];
        float at[3];
        place[i] = d->mesh < mesh_count && (casting ? !(d->marks & UNSHADED) : !d->hidden && d->alpha != 0) && (!cull || in_view(l->clip, d)) &&
                   !(least > 0 && !d->skinned && ball(d, at) < least);
        if (place[i] && (casting || !fades(d))) next[d->mesh]++;
    }
    GLsizei total = 0;
    for (uint32_t m = 0; m < MAX_MESHES; m++) {
        GLsizei own = next[m];
        from[m] = next[m] = total;
        total += own;
    }
    from[MAX_MESHES] = total;
    for (uint32_t i = 0; i < count; i++) {
        if (!place[i]) continue;
        GLsizei slot = casting || !fades(&draws[i]) ? next[draws[i].mesh]++ : total++;
        sorted[slot] = copy_of(l, &draws[i]);
        place[i] = (uint16_t)(slot + 1);
    }
    glBindBuffer(GL_ARRAY_BUFFER, copies);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)total * sizeof *sorted), sorted, GL_STREAM_DRAW);
}

// Hands the finish of a part to one of the two programs that draw it.
static void lay_finish(const Program *p, const Part *part) {
    const engine_draw_Finish *f = &part->finish;
    glUniform4fv(p->coating, 1, (const float[]){f->rough, f->metal, part->bumps ? f->depth : 0, part->map ? 1.0f : 0.0f});
    glUniform2f(p->grain, (float)f->grain, f->scale);
    glUniform3fv(p->pale, 1, &f->pale.x);
    glUniform3fv(p->deep, 1, &f->deep.x);
    if (!part->bumps && !part->map) return;
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, part->bumps ? part->bumps : white);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, part->map ? part->map : white);
    glActiveTexture(GL_TEXTURE0);
}

// Draws the parts of a mesh that are of these kinds, or only part `one` unless it is negative, for `many` copies from `slot` on. The programs
// of the picture leave out what their twins draw; depth alone has none of this.
enum { ALL = -1, BOTH = -2 };
static void draw_parts(const Program *p, uint32_t mesh, GLsizei slot, GLsizei many, unsigned kinds, int one) {
    const int fine = p == &paint_fine || p == &veil_fine, both = p == &cast || p == &cast_cut || one == BOTH;
    if (!many || !(meshes[mesh].kinds & kinds) || (fine && !meshes[mesh].fine)) return;
    glBindVertexArray(meshes[mesh].array);
    glBindBuffer(GL_ARRAY_BUFFER, copies);
    size_t start = (size_t)slot * sizeof(Copy);
    for (GLuint i = 0; i < 6; i++) glVertexAttribPointer(8 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Copy), (void *)(start + i * 16));
    glVertexAttribIPointer(14, 2, GL_UNSIGNED_INT, sizeof(Copy), (void *)(start + offsetof(Copy, lamps)));
    // Plain shadows need no pictures, so most things are done in one go.
    if (p == &cast && meshes[mesh].kinds == ONLY(SOLID) && !(meshes[mesh].looks & SIDES)) {
        glDrawElementsInstanced(GL_TRIANGLES, meshes[mesh].count, GL_UNSIGNED_SHORT, NULL, many);
        return;
    }
    for (int i = one < 0 ? 0 : one; i < (one < 0 ? meshes[mesh].parts : one + 1); i++) {
        const Part *part = &meshes[mesh].part[i];
        if (!(ONLY(part->kind) & kinds) || (!both && part->fine != fine)) continue;
        if (fine) lay_finish(p, part);
        glUniform1f(p->kind, (float)part->kind);
        glUniform1f(p->wrap, part->look & WRAP ? 1.0f : 0.0f);
        glBindTexture(GL_TEXTURE_2D, part->picture);
        if (part->look & SIDES) glDisable(GL_CULL_FACE);
        glDrawElementsInstanced(GL_TRIANGLES, part->count, GL_UNSIGNED_SHORT, (void *)((size_t)part->first * sizeof(uint16_t)), many);
        if (part->look & SIDES) glEnable(GL_CULL_FACE);
    }
}

// Draws everything of one kind that was gathered and does not fade.
static void draw_kind(const Program *p, int kind) {
    for (uint32_t m = 0; m < mesh_count; m++) draw_parts(p, m, from[m], from[m + 1] - from[m], ONLY(kind), -1);
}

static void use(const Program *p, const Light *l) {
    const engine_draw_Mood *mood = l->mood;
    glUseProgram(p->id);
    glUniformMatrix4fv(p->clip, 1, GL_FALSE, &l->clip->a.x);
    glUniform1i(p->picture, 0);
    glUniform1i(p->joints, 2);
    glUniform1f(p->time, mood->time);
    if (!l->shade) return;
    glUniformMatrix4fv(p->shade, 1, GL_FALSE, &l->shade->a.x);
    glUniform1i(p->shadow, 1);
    glUniform1i(p->bumps, 3);
    glUniform1i(p->map, 4);
    glUniform3fv(p->eye, 1, l->eye);
    glUniform3fv(p->sun, 1, l->sun);
    glUniform3fv(p->sky, 1, l->sky);
    glUniform3fv(p->sun_color, 1, l->sun_color);
    glUniform3fv(p->air, 1, l->air);
    glUniform1f(p->haze_end, l->haze_end);
    glUniform3fv(p->ground, 1, &mood->ground.x);
    glUniform1f(p->strength, mood->strength);
    glUniform1f(p->clear, mood->clear);
    glUniform1f(p->shine, mood->glow);
    glUniform1f(p->real, (float)mood->real);
    glUniform4fv(p->leaves, 1, &mood->leaves.x);
    glUniform4fv(p->roof, 1, &mood->roof.x);
    glUniform1f(p->snow, mood->snow);
    glUniform1f(p->wet, mood->wet);
    glUniform1f(p->mist, mood->mist);
    if (!l->lit || p->lamps < 0) return;
    float rows[ALL_LAMPS * 12] = {0};
    for (uint32_t i = 0; i < l->lit; i++) memcpy(rows + i * 12, &l->lamps[i], 11 * sizeof(float));
    glUniform4fv(p->lamps, (GLsizei)l->lit * 3, rows);
}

// Switches programs only where things lie in such an order that it must.
static const Program *put_on(const Program *now, const Program *p, const Light *l) {
    if (now != p) use(p, l);
    return p;
}

static void draw_sky(const Light *l) {
    glUseProgram(sky_program);
    float above[3], light[3];
    for (int k = 0; k < 3; k++) { above[k] = l->air[k] * 0.38f; light[k] = l->sun_color[k] * 0.75f; }
    glUniformMatrix4fv(glGetUniformLocation(sky_program, "clip"), 1, GL_FALSE, &l->clip->a.x);
    glUniform3fv(glGetUniformLocation(sky_program, "eye"), 1, l->eye);
    glUniform3fv(glGetUniformLocation(sky_program, "haze"), 1, l->sky);
    glUniform3fv(glGetUniformLocation(sky_program, "sky"), 1, above);
    glUniform3fv(glGetUniformLocation(sky_program, "light"), 1, light);
    glUniform1f(glGetUniformLocation(sky_program, "time"), l->mood->time);
    glUniform1f(glGetUniformLocation(sky_program, "strength"), l->mood->strength);
    glDepthMask(GL_FALSE);
    glBindVertexArray(stretch_array);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthMask(GL_TRUE);
}

// One see-through part, or a whole thing that fades, for which `part` is negative.
typedef struct { uint32_t mesh; GLsizei slot; int part; float gap; } Clear;

static int farther(const void *a, const void *b) {
    float x = ((const Clear *)a)->gap, y = ((const Clear *)b)->gap;
    return (x < y) - (x > y);
}

static void remember(Clear *list, int *n, const Draw *draw, GLsizei slot, int part, const float *centre, const float *eye) {
    if (*n == MAX_CLEARS) return;
    const float *m = &draw->model.a.x;
    float gap = 0;
    for (int k = 0; k < 3; k++) {
        float d = m[k] * centre[0] + m[4 + k] * centre[1] + m[8 + k] * centre[2] + m[12 + k] - eye[k];
        gap += d * d;
    }
    list[(*n)++] = (Clear){draw->mesh, slot, part, gap};
}

// Draws what is solid first, then the sky and open water, then what is see-through from the farthest to the nearest. With
// `cull` it leaves out what is not in view. `samples` is how many the picture has for each pixel.
static void draw_all(const Light *l, const Draw *draws, uint32_t count, int cull, int samples) {
    static Clear clears[MAX_CLEARS];
    int n = 0, fine = 0;
    unsigned kinds = 0;
    gather(l, draws, count, cull, 0, 0);
    for (uint32_t i = 0; i < count; i++) {
        const Draw *d = &draws[i];
        if (!place[i]) continue;
        if (fades(d)) { remember(clears, &n, d, place[i] - 1, -1, meshes[d->mesh].centre, l->eye); continue; }
        kinds |= meshes[d->mesh].kinds;
        fine |= meshes[d->mesh].fine;
        if (meshes[d->mesh].kinds & ONLY(CLEAR))
            for (int k = 0; k < meshes[d->mesh].parts; k++)
                if (meshes[d->mesh].part[k].kind == CLEAR) remember(clears, &n, d, place[i] - 1, k, meshes[d->mesh].part[k].centre, l->eye);
    }
    use(&paint, l);
    draw_kind(&paint, SOLID);
    if (fine) {
        use(&paint_fine, l);
        draw_kind(&paint_fine, SOLID);
    }
    if (kinds & ONLY(CUT)) {
        use(&paint_cut, l);
        glUniform1f(paint_cut.soft, samples > 1 ? 1.0f : 0.0f);
        if (samples > 1) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
        draw_kind(&paint_cut, CUT);
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    }
    // What is solid covers most of the picture by now.
    if (l->mood->real == 2) draw_sky(l);
    if (kinds & ONLY(WATER)) {
        use(&sea, l);
        glEnable(GL_BLEND);
        glDepthMask(GL_FALSE);
        draw_kind(&sea, WATER);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    if (!n) return;
    qsort(clears, (size_t)n, sizeof *clears, farther);
    const Program *now = NULL;
    glEnable(GL_BLEND);
    glDepthFunc(GL_LEQUAL);
    for (int i = 0; i < n; i++) {
        const Clear *c = &clears[i];
        if (c->part < 0) {
            // Depth alone first, so that only the skin nearest to the eye is seen, not the insides.
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            now = put_on(now, &veil, l);
            draw_parts(&veil, c->mesh, c->slot, 1, ONLY(SOLID) | ONLY(CUT), BOTH);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            draw_parts(&veil, c->mesh, c->slot, 1, ONLY(SOLID) | ONLY(CUT), ALL);
            if (meshes[c->mesh].fine) {
                now = put_on(now, &veil_fine, l);
                draw_parts(&veil_fine, c->mesh, c->slot, 1, ONLY(SOLID) | ONLY(CUT), ALL);
            }
        }
        glDepthMask(GL_FALSE);
        for (int k = 0; k < 2; k++) {
            const Program *p = k ? &veil_fine : &veil;
            if (c->part < 0 ? !(meshes[c->mesh].kinds & ONLY(CLEAR)) || (k && !meshes[c->mesh].fine) : meshes[c->mesh].part[c->part].fine != k) continue;
            now = put_on(now, p, l);
            draw_parts(p, c->mesh, c->slot, 1, ONLY(CLEAR), c->part);
        }
        glDepthMask(GL_TRUE);
    }
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
}

static float sort_eye[3]; // for the two sorts below, which can take no more than two things

static int puff_farther(const void *a, const void *b) {
    const float *p = &((const Puff *)a)->at.x, *q = &((const Puff *)b)->at.x;
    float x = 0, y = 0;
    for (int k = 0; k < 3; k++) {
        x += (p[k] - sort_eye[k]) * (p[k] - sort_eye[k]);
        y += (q[k] - sort_eye[k]) * (q[k] - sort_eye[k]);
    }
    return (x < y) - (x > y);
}

static void draw_puffs(const Light *l, Puff *puffs, uint32_t count) {
    qsort(puffs, count, sizeof *puffs, puff_farther);
    use(&puff, l);
    float light[3];
    for (int k = 0; k < 3; k++) light[k] = l->sun_color[k] * 0.6f + l->air[k] * 0.4f;
    glUniform3fv(puff_light, 1, light);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindVertexArray(puff_array);
    glBindBuffer(GL_ARRAY_BUFFER, puff_buffer);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(count * sizeof(Puff)), puffs, GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
}

// Models that stand on the interface: no haze, no shadows, and always the same light.
static void draw_front(const View *view, const Draw *draws, uint32_t count) {
    static const engine_space_Mat4 unshaded = {.d = {9, 9, 9, 1}};
    const float sun[3] = {-0.35f, 0.75f, 0.56f}, eye[3] = {0, 0, 1000}, white[3] = {1, 1, 1};
    static const engine_draw_Mood still = {.ground = {1, 1, 1}, .strength = 1};
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glClear(GL_DEPTH_BUFFER_BIT);
    draw_all(&(Light){&view->front, &unshaded, eye, sun, white, white, white, 1e9f, NULL, 0, &still}, draws, count, 0, window_samples);
}

static int lamp_farther(const void *a, const void *b) {
    const float *p = &((const engine_draw_Lamp *)a)->at.x, *q = &((const engine_draw_Lamp *)b)->at.x;
    float x = 0, y = 0;
    for (int k = 0; k < 3; k++) {
        x += (p[k] - sort_eye[k]) * (p[k] - sort_eye[k]);
        y += (q[k] - sort_eye[k]) * (q[k] - sort_eye[k]);
    }
    return (x > y) - (x < y);
}

// What the game wrote for the picture that is drawn next.
static Draw draws[MAX_DRAWS];
static Quad quads[MAX_QUADS];
static Puff puffs[MAX_PUFFS];
static View view;
static uint32_t draw_count;

int render_step(State *scene, float dt, float aspect, char *error, int size) {
    time_t seconds = render_time ? (time_t)render_time : time(NULL) + render_later;
    struct tm *clock = localtime(&seconds);
    engine_now(scene, (uint64_t)seconds, render_hour >= 0 ? render_hour : clock ? (float)clock->tm_hour + (float)clock->tm_min / 60 : 12);
    if (render_trapped("engine_now", error, size)) return 0;
    // After a pause, continue from where the scene stopped.
    draw_count = engine_frame(scene, dt > 0.1f ? 0.1f : dt, aspect, rigs, MAX_MESHES, baked, baked_count,
                              glyphs, glyph_count, &view, posed, MAX_POSED, draws, MAX_DRAWS, quads, MAX_QUADS, puffs, MAX_PUFFS);
    if (render_trapped("engine_frame", error, size)) return 0;
    if (draw_count > MAX_DRAWS) draw_count = MAX_DRAWS;
    if (view.quads > MAX_QUADS) view.quads = MAX_QUADS;
    if (view.puffs > MAX_PUFFS) view.puffs = MAX_PUFFS;
    render_pace = view.pace;
    return 1;
}

#ifndef MARROW_EDITOR
Seen render_seen(void) { return (Seen){draws, draw_count, quads, view.quads, glyphs, glyph_count, &view}; }

int render_name(uint32_t mesh, char *name, int size) {
    if (mesh >= own_meshes && mesh < MAX_MESHES && staged[mesh].mark) { snprintf(name, size, "%s", staged[mesh].name); return 1; }
    if (mesh >= own_meshes) return 0;
    if (mesh < built_in) { snprintf(name, size, "%s", mesh ? "ball" : "box"); return 1; }
    uint32_t length = engine_asset(mesh - built_in, (uint8_t *)name, (size_t)size - 1);
    if (blood_last_trap_code() || !length || length >= (uint32_t)size) return 0;
    name[length] = 0;
    return 1;
}
#endif

void render_draw(int width, int height) {
    const engine_draw_Mood *mood = &view.mood;
    uint32_t count = draw_count;
    uint32_t fronts = view.fronts < count ? view.fronts : count;
    send_joints(draws, count);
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
    const Light sun = {.clip = &view.shade, .mood = mood}; // no more than a view
    glActiveTexture(GL_TEXTURE0);
    gather(&sun, draws, count, 1, 1, view.finish > 1 ? 1.1f : 0);
    use(&cast, &sun);
    draw_kind(&cast, SOLID);
    use(&cast_cut, &sun);
    draw_kind(&cast_cut, CUT);
    glDisable(GL_POLYGON_OFFSET_FILL);

    // Second pass: the picture.
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    if (window_samples < 0) glGetIntegerv(GL_SAMPLES, &window_samples);
    const float part = view.finish > 1 ? 0.7f : 0.85f;
    const int small = view.finish && make_small((GLsizei)((float)width * part), (GLsizei)((float)height * part));
    glBindFramebuffer(GL_FRAMEBUFFER, small ? small_target : target);
    glViewport(0, 0, small ? small_width : width, small ? small_height : height);
    const float bend = mood->real ? 1.0f / 2.2f : 1.0f;
    glClearColor(powf(view.sky.x, bend), powf(view.sky.y, bend), powf(view.sky.z, bend), 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadow_map);
    glActiveTexture(GL_TEXTURE0);
    memcpy(sort_eye, &view.eye.x, sizeof sort_eye);
    const uint32_t room = (uint32_t)(sizeof view.lamps / sizeof *view.lamps), lit = view.lit < room ? view.lit : room;
    qsort(view.lamps, lit, sizeof *view.lamps, lamp_farther);
    const Light eye = {&view.clip, &view.shade, &view.eye.x, &view.light.x, &view.sunlight.x, &view.air.x, &view.sky.x, view.haze, view.lamps, lit, mood};
    draw_all(&eye, draws, count, 1, small ? 4 : window_samples);
    // Over glass and water. So a window does not colour the smoke behind it, which hardly shows.
    if (view.puffs) draw_puffs(&eye, puffs, view.puffs);
    if (small) stretch(width, height);

    // Third pass: the interface, always as sharp as the window, in the order the scene wrote it.
    if (view.quads) {
        glEnable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUseProgram(flat_program);
        glUniform2f(flat_screen, (float)width, (float)height);
        glUniform1i(flat_letters, 0);
        glUniform1i(flat_sheet, 1);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, sheet);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, letters);
        glBindVertexArray(flat_array);
        glBindBuffer(GL_ARRAY_BUFFER, flat_buffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(view.quads * sizeof(Quad)), quads, GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)view.quads);
        glEnable(GL_CULL_FACE);
    }
    if (fronts && view.quads) {
        // The picture with the buttons lies where the shadows were.
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, shadow_map);
        glActiveTexture(GL_TEXTURE0);
    }
    if (fronts) draw_front(&view, draws + count, fronts);
}

int render_frame(State *scene, float dt, int width, int height, char *error, int size) {
    if (!render_step(scene, dt, (float)width / (float)height, error, size)) return 0;
    render_draw(width, height);
    return 1;
}
