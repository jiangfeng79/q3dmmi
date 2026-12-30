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
}

// Replaces the built-in highlight: SPECULAR_AMOUNT cannot fade out its reflection at low viewing angles.
void SPECULAR_LIGHT()
{
    vec3 normal = normalize(NORMAL);
    vec3 halfway = normalize(TO_LIGHT_DIR + VIEW_VECTOR);
    float nl = max(dot(normal, TO_LIGHT_DIR), 0.0);
    float nv = max(dot(normal, VIEW_VECTOR), 0.001);
    float nh = max(dot(normal, halfway), 0.0);
    float a2 = pow(0.36, 4.0);
    float spread = nh * nh * (a2 - 1.0) + 1.0;
    float distribution = a2 / (3.141592653589793 * spread * spread);
    float visibility = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 0.001);
    float fresnel = 0.016 + 0.984 * pow(1.0 - max(dot(TO_LIGHT_DIR, halfway), 0.0), 5.0);
    SPECULAR += LIGHT_COLOR * SHADOW_CONTRIB * (sunGloss * nl * distribution * visibility * fresnel);
}
