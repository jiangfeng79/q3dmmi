#version 440

layout(location = 0) in vec2 vertex;
layout(location = 1) in vec4 color;

layout(std140, binding = 0) uniform WaterUniforms {
    mat4 matrix;
    float opacity;
    float time;
    float pixelRatio;
} uniforms;

void main()
{
    gl_Position = uniforms.matrix * vec4(vertex, 0.0, 1.0);
}
