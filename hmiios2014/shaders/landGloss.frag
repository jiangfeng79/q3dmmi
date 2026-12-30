void MAIN()
{
    BASE_COLOR = baseColor;
    ROUGHNESS = glossRoughness;
}

// The built-in highlight does not dim with specularAmount at low viewing angles, so scale it here.
void SPECULAR_LIGHT()
{
    vec3 normal = normalize(NORMAL);
    vec3 halfway = normalize(TO_LIGHT_DIR + VIEW_VECTOR);
    float nl = max(dot(normal, TO_LIGHT_DIR), 0.0);
    float nv = max(dot(normal, VIEW_VECTOR), 0.001);
    float nh = max(dot(normal, halfway), 0.0);
    float a2 = pow(glossRoughness, 4.0);
    float spread = nh * nh * (a2 - 1.0) + 1.0;
    float distribution = a2 / (3.141592653589793 * spread * spread);
    float visibility = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 0.001);
    float fresnel = 0.064 + 0.936 * pow(1.0 - max(dot(TO_LIGHT_DIR, halfway), 0.0), 5.0);
    SPECULAR += LIGHT_COLOR * SHADOW_CONTRIB * (sunGloss * nl * distribution * visibility * fresnel);
}
