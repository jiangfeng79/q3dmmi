vec2 cellSeed(vec2 cell)
{
    vec2 seed = fract(cell * vec2(0.3183099, 0.3678794) + vec2(0.17, 0.43));
    seed += dot(seed, seed.yx + 17.13);
    return fract(vec2(seed.x * seed.y * 13.37, (seed.x + seed.y) * seed.x * 7.17));
}

void addWave(vec2 position, vec2 basis, float frequency, float amplitude,
             vec2 offset, inout float height, inout vec2 slope)
{
    vec2 perpendicular = vec2(-basis.y, basis.x);
    vec2 q = frequency * vec2(dot(position, basis), dot(position, perpendicular)) + offset;
    float footprint = max(fwidth(q.x), fwidth(q.y));
    amplitude *= 1.0 - smoothstep(0.35, 0.8, footprint);
    vec2 cell = floor(q);
    vec2 local = fract(q);
    float a = cellSeed(cell).x;
    float b = cellSeed(cell + vec2(1.0, 0.0)).x;
    float c = cellSeed(cell + vec2(0.0, 1.0)).x;
    float d = cellSeed(cell + vec2(1.0, 1.0)).x;
    float crossTerm = a - b - c + d;
    vec2 blend = local * local * local * (local * (local * 6.0 - 15.0) + 10.0);
    vec2 first = 30.0 * local * local * (local - 1.0) * (local - 1.0);
    vec2 gradient = vec2(b - a + crossTerm * blend.y, c - a + crossTerm * blend.x);
    height += amplitude * (a + (b - a) * blend.x + (c - a) * blend.y
                           + crossTerm * blend.x * blend.y - 0.5);
    slope += amplitude * frequency * (gradient.x * first.x * basis
                                      + gradient.y * first.y * perpendicular);
}

void MAIN()
{
    vec2 position = VAR_WORLD_POSITION.xz / 4000.0;
    float phase = uTime * (6.28318530718 / 120.0);
    vec2 drift = vec2(sin(phase), 1.0 - cos(phase));
    float height = 0.0;
    vec2 slope = vec2(0.0);
    addWave(position - drift * 1.4, normalize(vec2(0.94, 0.34)),
            1.6, 0.14, vec2(3.7, 11.2), height, slope);
    addWave(position - drift * 0.8, normalize(vec2(-0.4, 0.916)),
            3.7, 0.025, vec2(27.1, 4.3), height, slope);
    addWave(position - drift * 0.5, normalize(vec2(0.87, -0.493)),
            6.9, 0.007, vec2(8.6, 39.5), height, slope);

    NORMAL = normalize(vec3(-slope.x * 1.6, 1.0, -slope.y * 1.6));
    float highlight = clamp(0.45 + 1.8 * slope.x - 0.8 * slope.y + height, 0.0, 1.0);
    BASE_COLOR = vec4(mix(vec3(0.014, 0.038, 0.080), vec3(0.045, 0.105, 0.19), highlight), uOpacity);
    ROUGHNESS = 0.55;
    METALNESS = 0.0;
}
