VARYING vec2 waveCoordinates;
VARYING float waveFade;

void MAIN()
{
    waveCoordinates = VERTEX.xz / waveTileSize;
    float height = textureLod(oceanMap, waveCoordinates, 0.0).a;
    waveFade = UV0.y;
    float waveHeight = waveHeightLimit * tanh(height * waveStrength / waveHeightLimit) * waveFade;
    VERTEX.y += waveHeight;
    vec2 horizontal = textureLod(oceanDisplacementMap, waveCoordinates, 0.0).xz;
    VERTEX.xz += clamp(horizontal * waveStrength, vec2(-6.0), vec2(6.0)) * waveFade;
    POSITION = MODELVIEWPROJECTION_MATRIX * vec4(VERTEX, 1.0);
}
