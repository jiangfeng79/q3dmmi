VARYING vec2 waveCoordinates;
VARYING float waveFade;

void MAIN()
{
    vec4 wave = texture(oceanMap, waveCoordinates);
    float slopeScale = 512.0 / waveTileSize;
    vec3 n = normalize(vec3(wave.x * waveShadingStrength * slopeScale * waveFade, wave.y,
                            wave.z * waveShadingStrength * slopeScale * waveFade));
    vec3 light = normalize(vec3(0.35, 0.88, 0.30));
    float diffuse = max(dot(n, light), 0.0);
    float highlight = pow(max(dot(n, normalize(light + vec3(0.0, 1.0, 0.0))), 0.0), 24.0);
    float crest = smoothstep(-1.5, 1.5, wave.a * waveShadingStrength);
    float colorMix = mix(0.3, 0.1 + 0.4 * crest, waveFade);
    vec3 water = mix(vec3(0.012, 0.16, 0.26), vec3(0.035, 0.30, 0.40), colorMix)
                 * (0.75 + diffuse * 0.35);
    water += vec3(0.25, 0.40, 0.48) * highlight * 0.06;
    FRAGCOLOR = vec4(water, waterOpacity);
}
