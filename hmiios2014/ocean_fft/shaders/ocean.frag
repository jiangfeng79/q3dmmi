VARYING vec2 waveCoordinates;
VARYING float waveHeight;
VARYING float waveFade;

void MAIN()
{
    vec4 wave = texture(oceanMap, waveCoordinates);
    // The 512 m FFT domain is stretched to a 1024 m world-space tile.
    vec3 n = normalize(vec3(wave.x * waveStrength * 0.5 * waveFade, wave.y,
                            wave.z * waveStrength * 0.5 * waveFade));
    vec3 light = normalize(vec3(0.35, 0.88, 0.30));
    float diffuse = max(dot(n, light), 0.0);
    float highlight = pow(max(dot(n, normalize(light + vec3(0.0, 1.0, 0.0))), 0.0), 48.0);
    vec3 water = mix(vec3(0.015, 0.11, 0.19), vec3(0.04, 0.24, 0.32),
                     smoothstep(-2.0, 4.0, waveHeight)) * (0.75 + diffuse * 0.35);
    water += vec3(0.25, 0.40, 0.48) * highlight * 0.2;
    FRAGCOLOR = vec4(water, waterOpacity);
}
