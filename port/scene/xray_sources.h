// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The mods' x-ray silhouette GLSL (scene/xray.cpp), shared by runtime drawing and build-time shader
// enumeration (tools/shader_compiler/renderer_recipes.cpp): without its recipe the Vulkan renderer
// has no packaged program for it and draws its error checkerboard over the whole frame instead.

#pragma once

namespace openrac::shader_sources::scene_xray {
// The silhouette's vertex stage: skinned like the scene's meshes, each vertex moved towards the eye.
inline constexpr const char* kVertex = R"glsl(#version 410 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 4) in mat4 model;
layout(location = 9) in float palette;
layout(location = 10) in uvec4 joints;
layout(location = 11) in vec4 weights;
uniform mat4 view_projection;
uniform vec3 eye;
uniform float eye_bias;
uniform sampler2D palette_texture;
out vec3 v_normal;
out vec3 v_to_eye;
const int kPaletteWidth = 1024;

mat4 joint_matrix(int index) {
    int texel = 4 * index;
    ivec2 at = ivec2(texel % kPaletteWidth, texel / kPaletteWidth);
    return mat4(
        texelFetch(palette_texture, at, 0),
        texelFetch(palette_texture, at + ivec2(1, 0), 0),
        texelFetch(palette_texture, at + ivec2(2, 0), 0),
        texelFetch(palette_texture, at + ivec2(3, 0), 0)
    );
}

void main() {
    vec4 p = vec4(position, 1.0);
    vec3 n = normal;
    float total = weights.x + weights.y + weights.z + weights.w;
    if (palette >= 0.0 && total > 0.0) {
        int base = int(palette + 0.5);
        mat4 skin = weights.x * joint_matrix(base + int(joints.x))
                    + weights.y * joint_matrix(base + int(joints.y))
                    + weights.z * joint_matrix(base + int(joints.z))
                    + weights.w * joint_matrix(base + int(joints.w));
        p = vec4((skin * p).xyz, 1.0);
        n = mat3(skin) * n;
    }
    vec4 world = model * p;
    vec3 to_eye = eye - world.xyz;
    float distance = length(to_eye);
    vec3 towards = distance > 1e-4 ? to_eye / distance : vec3(0.0);
    world.xyz += towards * min(eye_bias, distance * 0.5);
    v_normal = transpose(inverse(mat3(model))) * n;
    v_to_eye = towards;
    gl_Position = view_projection * world;
}
)glsl";

// Its flat colour, or the rim with OPENRAC_XRAY_OUTLINE; colourless while it only marks the stencil.
inline constexpr const char* kFragment = R"glsl(#version 410 core
in vec3 v_normal;
in vec3 v_to_eye;
uniform vec4 xray_colour;
uniform int xray_outline;
uniform int xray_mark_only;
layout(location = 0) out vec4 colour;

void main() {
    if (xray_mark_only != 0) {
        colour = vec4(0.0);
        return;
    }
    float alpha = xray_colour.a;
    if (xray_outline != 0) {
        float squared = dot(v_normal, v_normal);
        float facing = squared > 1e-12 ? abs(dot(v_normal * inversesqrt(squared), v_to_eye)) : 0.0;
        // The rim: strong where the surface turns away from the eye, clear where it faces it.
        alpha *= smoothstep(0.45, 0.9, 1.0 - facing);
        if (alpha <= 0.01) {
            discard;
        }
    }
    colour = vec4(xray_colour.rgb, alpha);
}
)glsl";

}  // namespace openrac::shader_sources::scene_xray
