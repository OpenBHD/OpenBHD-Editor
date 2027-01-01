#version 450

struct Triangle {
    vec4 a, b, c;
    vec2 uv;
    int tile, id;
    vec4 detail;
    uvec4 patchColor;
    vec4 heights;
};
layout(std140, set=0,binding=0) readonly buffer Geometry { Triangle triangles[]; };
layout(std140, set=1,binding=0) uniform Camera {
    vec2 scale;
    float distanceToTarget;
    int top;
    vec2 pixel;
    int stepSize, spacing;
};
layout(location=0) out vec3 uvDepth;
layout(location=1) flat out ivec2 material;
layout(location=2) flat out vec4 detail;
layout(location=3) flat out uvec4 patchColor;
layout(location=4) noperspective out vec3 bary;
layout(location=5) flat out vec4 heights;
void main() {
    Triangle t = triangles[gl_VertexIndex / 3];
    int n = gl_VertexIndex % 3;
    vec4 v = n == 0 ? t.a : n == 1 ? t.b : t.c;
    float w = top != 0 ? distanceToTarget : v.z;
    // Preserve the editor's integer pixel centres. Project top view linearly.
    float z = top != 0 ? (0.5 + v.z / 65536.0) * w : v.z - 0.1;
    gl_Position = vec4(v.xy * scale + pixel * w, z, w);
    uvDepth = vec3(v.w, n == 0 ? t.uv.x : n == 1 ? t.uv.y : t.detail.w, v.z);
    material = ivec2(t.tile,t.id);
    detail = t.detail;
    patchColor = t.patchColor;
    heights = t.heights;
    bary = vec3(0);
    bary[n] = 1.0;
}
