#version 440

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform WaterUniforms {
    mat4 matrix;
    float opacity;
    float time;
    float pixelRatio;
} uniforms;

void main()
{
    vec2 p = gl_FragCoord.xy / max(uniforms.pixelRatio, 0.1);
    float wave = sin(p.x * 0.035 + sin(p.y * 0.022 + uniforms.time * 0.6) * 1.1 + uniforms.time * 0.9)
               * sin(p.y * 0.029 - p.x * 0.012 - uniforms.time * 0.43);
    float shimmer = pow(max(wave, 0.0), 6.0);
    vec3 color = vec3(0.05, 0.12, 0.25)
               + vec3(0.015, 0.05, 0.075) * (0.5 + 0.5 * wave)
               + vec3(0.025, 0.055, 0.07) * shimmer;
    fragColor = vec4(color * uniforms.opacity, uniforms.opacity);
}
