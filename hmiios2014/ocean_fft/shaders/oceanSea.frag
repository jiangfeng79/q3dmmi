VARYING vec2 waveCoordinates;
VARYING float waveFade;

void MAIN()
{
    vec4 wave = texture(oceanMap, waveCoordinates);
    float slopeScale = 512.0 / waveTileSize;
    vec3 waveNormal = normalize(vec3(wave.x * waveShadingStrength * slopeScale * waveFade,
                                     wave.y,
                                     wave.z * waveShadingStrength * slopeScale * waveFade));
    NORMAL = normalize(NORMAL_MATRIX * waveNormal);
    float crest = smoothstep(-1.5, 1.5, wave.a * waveShadingStrength);
    float colorMix = mix(0.3, 0.1 + 0.4 * crest, waveFade);
    vec3 color = mix(vec3(0.012, 0.16, 0.26), vec3(0.035, 0.30, 0.40), colorMix);
    // The original unshaded water colors are sRGB; shaded materials use linear colors.
    color = color * (color * (color * 0.305306011 + 0.682171111) + 0.012522878);
    BASE_COLOR = vec4(color, waterOpacity);
    ROUGHNESS = 0.36;
    SPECULAR_AMOUNT = 0.4;
}
