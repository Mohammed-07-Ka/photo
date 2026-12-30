Texture2D photo:register(t0);
SamplerState linearSampler:register(s0);
cbuffer Edit:register(b0) {
    float4 axes;
    float4 originStep;
    float4 light;
    float4 color;
    float4 detail;
}
float4 vs(uint id:SV_VertexID, out float2 uv:TEXCOORD0):SV_POSITION {
    uv=float2((id<<1)&2,id&2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
float4 ps(float4 pos:SV_POSITION,float2 uv:TEXCOORD0):SV_TARGET {
    float2 p=originStep.xy+axes.xy*uv.x+axes.zw*uv.y;
    float4 raw=photo.Sample(linearSampler,p);
    float3 c=raw.rgb;
    float2 dx=float2(originStep.z,0),dy=float2(0,originStep.w);
    if(detail.x!=0){
        float3 neighbors=photo.Sample(linearSampler,p+dx).rgb+photo.Sample(linearSampler,p-dx).rgb+
            photo.Sample(linearSampler,p+dy).rgb+photo.Sample(linearSampler,p-dy).rgb;
        c+=(4*c-neighbors)*detail.x;
    }
    float3 weights=float3(0.2126,0.7152,0.0722);
    float y=saturate(dot(c,weights));
    // Sepia print with a neutral black point and soft highlights.
    if(detail.z>0) c=y*float3(1.20,1.02,0.78)+y*y*float3(-0.20,-0.05,0.08);
    c=(c*exp2(light.y*2)-0.5)*(1+light.z)+0.5+light.x*0.5;
    c+=0.5*(light.w*y*y+color.x*(1-y)*(1-y));
    c=lerp(dot(c,weights).xxx,c,1+color.y);
    c+=float3(color.z+color.w,-color.w,-color.z+color.w)*0.2;
    c*=1-detail.y*smoothstep(0.12,0.72,length(uv-0.5));
    if(any(p<0)||any(p>1))return 0;
    return float4(saturate(c)*raw.a,raw.a);
}
