#version 430 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNorm;
layout (location = 2) in vec2 aTexCoord;

uniform mat4 projViewMat;
//uniform mat4 modelMat;
uniform int instanceOffset;

struct InstanceData {
    mat3x4 modelMatT;
    //mat3 normMat;
};

layout(std430, binding=0) readonly buffer instanceData {
     InstanceData instances[];
};

out vec2 TexCoord;
out vec3 Norm;
out vec3 FragPos;
// out mat3 NormMat;

void main()
{
    InstanceData instanceData = instances[gl_InstanceID + instanceOffset];
    mat4x3 ModelMat = transpose(instanceData.modelMatT);
    FragPos = ModelMat * vec4(aPos, 1.0f);
    gl_Position = projViewMat * vec4(FragPos, 1.0f);
    TexCoord = aTexCoord;
    
    // https://terathon.com/blog/transforming-normals.html
    mat3 Cof = mat3(
            cross(ModelMat[1], ModelMat[2]), 
            cross(ModelMat[2], ModelMat[0]), 
            cross(ModelMat[0], ModelMat[1])
        );
    float sign = sign(dot(ModelMat[0], Cof[0]));
    Norm = normalize(sign * (Cof * aNorm));
}