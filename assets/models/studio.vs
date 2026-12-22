#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
uniform mat4 mvp;
uniform mat4 matNormal;
out vec2 uv;
out vec3 worldN;
void main(){
    gl_Position=mvp*vec4(vertexPosition,1.0);
    worldN=normalize(mat3(matNormal)*vertexNormal);
    uv=vertexTexCoord;
}
