#version 330 core
layout(location = 0) in vec4 posAttr;
layout(location = 1) in float opacityAttr;
uniform mat4 matrix;
out float vertexOpacity;
out float fade;
void main() {
    gl_Position = matrix * posAttr;
    vertexOpacity = opacityAttr;
    fade = 1.0;
}
