#version 330
in vec2 uv;
in vec3 worldN;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;
void main(){
    vec3 n=normalize(worldN);
    float key=max(0.0,dot(n,normalize(vec3(-0.45,0.83,-0.48))));
    float kick=max(0.0,dot(n,normalize(vec3(0.85,0.43,0.52))));
    float sky=clamp(0.5+0.5*n.y,0.0,1.0);
    vec3 light=mix(vec3(.48,.50,.53),vec3(.69,.73,.77),sky)+key*vec3(.32,.29,.25)+kick*vec3(.12,.15,.18);
    vec4 texel=texture(texture0,uv)*colDiffuse;
    finalColor=vec4(texel.rgb*light,texel.a);
}
