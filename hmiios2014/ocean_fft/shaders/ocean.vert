VARYING vec2 waveCoordinates;
VARYING float waveHeight;
VARYING float waveFade;

void MAIN()
{
    waveCoordinates = VERTEX.xz / 1024.0;
    float height = textureLod(oceanMap, waveCoordinates, 0.0).a;
    waveFade = UV0.y;
    waveHeight = clamp(height * waveStrength, -1.0, 1.0) * waveFade;
    VERTEX.y += waveHeight;
    vec2 horizontal = textureLod(oceanDisplacementMap, waveCoordinates, 0.0).xz;
    VERTEX.xz += clamp(horizontal * waveStrength, vec2(-6.0), vec2(6.0)) * waveFade;
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}
