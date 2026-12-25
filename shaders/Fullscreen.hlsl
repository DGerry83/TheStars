float4 main(uint vertexID : SV_VertexID) : SV_POSITION
{
    const float2 uv = float2((vertexID << 1) & 2, vertexID & 2);
    return float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
}
