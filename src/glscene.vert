#version 330 core
layout(location=0) in vec4 a;
layout(location=1) in vec4 b;
layout(location=2) in vec4 c;
layout(location=3) in vec2 uv;
layout(location=4) in ivec2 tileId;
layout(location=5) in vec4 info;
layout(location=6) in uvec4 colors;
layout(location=7) in vec4 waterDepth;
uniform vec4 camera;
uniform vec2 pixel;
out vec3 uvDepth;
flat out ivec2 material;
flat out vec4 detail;
flat out uvec4 patchColor;
noperspective out vec3 bary;
flat out vec4 heights;
void main() {
    int n = gl_VertexID;
    vec4 v = n == 0 ? a : n == 1 ? b : c;
    float w = camera.w != 0.0 ? camera.z : v.z;
    // OpenGL's clip depth is [-w,w]. Read the first row directly into the top of the canvas.
    float z = camera.w != 0.0 ? v.z * w / 32768.0 : v.z - 0.2;
    gl_Position = vec4(v.xy * camera.xy + pixel * w, z, w);
    uvDepth = vec3(v.w, n == 0 ? uv.x : n == 1 ? uv.y : info.w, v.z);
    material = tileId;
    detail = info;
    patchColor = colors;
    heights = waterDepth;
    bary = vec3(0);
    bary[n] = 1.0;
}
