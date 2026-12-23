#version 430 core

layout(local_size_x = 16, local_size_y = 16) in;
layout(binding = 0, rgba32f) readonly uniform image2D u_height;
layout(binding = 1, rgba32f) readonly uniform image2D u_dx;
layout(binding = 2, rgba32f) readonly uniform image2D u_dz;
layout(binding = 3, rgba32f) writeonly uniform image2D u_output;
layout(binding = 4, rgba32f) writeonly uniform image2D u_displacement;
uniform int u_resolution;

void main()
{
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    float scale = 1.0 / float(u_resolution * u_resolution);
    float height = imageLoad(u_height, p).r * scale;
    float slopeX = imageLoad(u_dx, p).b * scale;
    float slopeZ = imageLoad(u_dz, p).b * scale;
    imageStore(u_output, p, vec4(normalize(vec3(-slopeX, 1.0, -slopeZ)), height));
    imageStore(u_displacement, p, vec4(imageLoad(u_dx, p).r * scale, 0.0,
                                      imageLoad(u_dz, p).r * scale, 0.0));
}
