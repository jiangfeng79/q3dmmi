float facadeEdge(float barycentric, vec3 dx, vec3 dy)
{
    vec3 tangent = dx * dFdy(barycentric) - dy * dFdx(barycentric);
    float vertical = abs(tangent.y) / max(length(tangent), 0.000001);
    // Omit diagonal triangulation edges while outlining facade boundaries.
    float axisAligned = max(1.0 - smoothstep(0.01, 0.10, vertical),
                            smoothstep(0.99, 0.999, vertical));
    float distance = barycentric / max(fwidth(barycentric), 0.000001);
    return axisAligned * (1.0 - smoothstep(0.5, 1.5, distance));
}

void MAIN()
{
    vec3 normal = normalize(VAR_WORLD_NORMAL);
    float roof = smoothstep(0.65, 0.95, abs(normal.y));
    vec3 dx = dFdx(VAR_WORLD_POSITION);
    vec3 dy = dFdy(VAR_WORLD_POSITION);
    vec3 barycentric = vec3(UV0, 1.0 - UV0.x - UV0.y);
    float edge = max(facadeEdge(barycentric.x, dx, dy),
                     max(facadeEdge(barycentric.y, dx, dy),
                         facadeEdge(barycentric.z, dx, dy)));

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
