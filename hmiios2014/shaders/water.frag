#version 440

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform WaterUniforms {
    mat4 matrix;
    float opacity;
    float time;
    float pixelRatio;
} uniforms;

vec2 cellSeed(vec2 cell)
{
    vec2 seed = fract(cell * vec2(0.3183099, 0.3678794) + vec2(0.17, 0.43));
    seed += dot(seed, seed.yx + 17.13);
    return fract(vec2(seed.x * seed.y * 13.37, (seed.x + seed.y) * seed.x * 7.17));
}

void addRandomWave(vec2 p, float time, vec2 basis, float frequency, float amplitude,
                   vec2 seedOffset, inout float height, inout vec2 slope, inout vec3 curvature)
{
    vec2 perpendicular = vec2(-basis.y, basis.x);
    vec2 drift = sqrt(0.20 / frequency) * (vec2(0.94, 0.34) + 0.12 * perpendicular);
    vec2 position = p - time * drift;
    vec2 q = frequency * vec2(dot(position, basis), dot(position, perpendicular)) + seedOffset;
    vec2 cell = floor(q);
    vec2 local = fract(q);
    float a = cellSeed(cell).x;
    float b = cellSeed(cell + vec2(1.0, 0.0)).x;
    float c = cellSeed(cell + vec2(0.0, 1.0)).x;
    float d = cellSeed(cell + vec2(1.0, 1.0)).x;
    float crossTerm = a - b - c + d;

    // Quintic interpolation keeps both slope and curvature continuous between random cells.
    vec2 blend = local * local * local * (local * (local * 6.0 - 15.0) + 10.0);
    vec2 first = 30.0 * local * local * (local - 1.0) * (local - 1.0);
    vec2 second = 60.0 * local * (2.0 * local * local - 3.0 * local + 1.0);
    vec2 gradient = vec2(b - a + crossTerm * blend.y, c - a + crossTerm * blend.x);
    height += amplitude * (a + (b - a) * blend.x + (c - a) * blend.y
                           + crossTerm * blend.x * blend.y - 0.5);
    slope += amplitude * frequency * (gradient.x * first.x * basis
                                      + gradient.y * first.y * perpendicular);
    vec2 diagonal = gradient * second;
    float mixed = crossTerm * first.x * first.y;
    curvature += amplitude * frequency * frequency
                 * (diagonal.x * vec3(basis.x * basis.x, basis.y * basis.y, basis.x * basis.y)
                    + diagonal.y * vec3(perpendicular.x * perpendicular.x, perpendicular.y * perpendicular.y,
                                        perpendicular.x * perpendicular.y)
                    + mixed * vec3(2.0 * basis.x * perpendicular.x, 2.0 * basis.y * perpendicular.y,
                                   basis.x * perpendicular.y + basis.y * perpendicular.x));
}

void main()
{
    vec2 p = gl_FragCoord.xy / (max(uniforms.pixelRatio, 0.1) * 64.0);
    float time = uniforms.time;
    float height = 0.0;
    vec2 slope = vec2(0.0);
    vec3 curvature = vec3(0.0);
    addRandomWave(p, time, normalize(vec2(0.94, 0.34)), 1.6, 0.14, vec2(3.7, 11.2), height, slope, curvature);
    addRandomWave(p, time, normalize(vec2(-0.4, 0.916)), 3.7, 0.025, vec2(27.1, 4.3), height, slope, curvature);
    addRandomWave(p, time, normalize(vec2(0.87, -0.493)), 6.9, 0.007, vec2(8.6, 39.5), height, slope, curvature);
    addRandomWave(p, time, normalize(vec2(0.31, 0.95)), 11.8, 0.0025, vec2(51.3, 17.8), height, slope, curvature);
    addRandomWave(p, time, normalize(vec2(-0.85, -0.53)), 19.7, 0.0009, vec2(19.4, 63.1), height, slope, curvature);

    vec3 normal = normalize(vec3(-slope, 1.0));
    float sunlight = pow(max(dot(normal, normalize(vec3(0.18, -0.12, 1.0))), 0.0), 64.0);
    float reflection = clamp(0.45 + 2.2 * slope.x - 0.9 * slope.y + height, 0.0, 1.0);
    // The refraction Jacobian concentrates light where travelling waves focus it.
    vec3 refraction = 1.2 * curvature;
    float focus = abs((1.0 + refraction.x) * (1.0 + refraction.y) - refraction.z * refraction.z);
    float antialias = max(fwidth(focus), 0.002);
    float caustic = 1.0 - smoothstep(0.0, 0.16 + antialias * 0.5, focus);
    float glow = 1.0 - smoothstep(0.0, 0.45, focus);
    // Advect the sparse sun-glint samples with the surface and current.
    p += 0.65 * slope - time * vec2(0.18, 0.065);
    vec2 glintSeed = cellSeed(floor(p));
    vec2 glintOffset = 0.25 + 0.5 * glintSeed - fract(p);
    float illumination = 0.55 + 0.45 * sunlight;
    vec3 color = mix(vec3(0.027, 0.075, 0.153), vec3(0.063, 0.141, 0.259), reflection);
    color += vec3(0.008, 0.018, 0.035) * sunlight
             + vec3(0.002, 0.005, 0.012) * smoothstep(0.0, 0.075, height);
    color += (vec3(0.005, 0.025, 0.06) * glow
              + vec3(0.018, 0.075, 0.13) * caustic) * illumination;

    vec2 star = abs(vec2(glintOffset.x + glintOffset.y,
                        glintOffset.y - glintOffset.x) * 0.7071);
    float width = max(0.5 * (fwidth(p.x) + fwidth(p.y)), 0.006);
    float core = 1.0 - smoothstep(0.0, width * width * 4.0, dot(star, star));
    float ray = max(1.0 - max(star.x, star.y) / 0.16, 0.0);
    float arms = (1.0 - smoothstep(width * 0.2, width * 0.75, min(star.x, star.y)))
                 * ray * ray * ray;
    float pulse = smoothstep(0.15, 0.85, sunlight);
    float glint = smoothstep(0.90, 0.98, glintSeed.x) * pulse * (core + arms);
    color = mix(color, vec3(0.9, 1.0, 1.0), min(glint, 0.95));
    fragColor = vec4(clamp(color, 0.0, 1.0) * uniforms.opacity, uniforms.opacity);
}
