void MAIN()
{
    vec3 normal = normalize(VAR_WORLD_NORMAL);
    float roof = smoothstep(0.65, 0.95, abs(normal.y));
    // Wall UVs reach 0 or 1 on facade boundaries; roof UVs stay at 0.5.
    vec2 distance = min(UV0, 1.0 - UV0) / max(fwidth(UV0), vec2(0.000001));
    float edge = 1.0 - smoothstep(0.5, 1.5, min(distance.x, distance.y));

    float floorPosition = VAR_WORLD_POSITION.y / 3.2;
    float footprint = fwidth(floorPosition);
    float floorDistance = abs(fract(floorPosition + 0.5) - 0.5);
    float floors = (1.0 - smoothstep(0.015, 0.015 + max(footprint, 0.001), floorDistance))
                   * (1.0 - smoothstep(0.1, 0.5, footprint));
    vec3 color = mix(wallColor.rgb, roofColor.rgb, roof);
    color = mix(color, edgeColor.rgb, (1.0 - roof) * max(edge * 0.55, floors * 0.16));
    BASE_COLOR = vec4(color, 1.0);
    ROUGHNESS = 0.85;
    METALNESS = 0.0;
}
