struct VertexIn {
  float3 position : POSITION;
  float3 normal : NORMAL;
  float2 uv : TEXCOORD0;
};

struct VertexOut {
  float4 sv_position : SV_Position;
  float3 worldNormal : NORMAL;
  float2 uv : TEXCOORD0;
  float3 worldPos : TEXCOORD1;
};

struct ShaderData {
  float4x4 projection;
  float4x4 view;
  float4x4 model;
};

struct MaterialData {
  float4 texMulFactor;
  float4 texAddFactor;

  float4 toonTexMulFactor;
  float4 toonTexAddFactor;

  float4 sphereTexMulFactor;
  float4 sphereTexAddFactor;

  float4 lightPos;
  float3 eyePos;
  float specularPower;
  float3 diffuse;
  float alpha;
  float4 ambient;
  float4 specular;
}

[shader("vertex")]

VertexOut main(VertexIn vin, uniform ShaderData *shaderData) {
  float4x4 mvp =
      mul(shaderData.projection, mul(shaderData.view, shaderData.model));

  VertexOut vout;
  vout.worldPos = mul(shaderData.model, float4(vin.position, 1.0)).xyz;
  vout.sv_position = mul(mvp, float4(vin.position, 1.0));
  vout.worldNormal = normalize(mul((float3x3)shaderData.model, vin.normal));
  vout.uv = vin.uv;
  return vout;
}

[[vk::binding(0, 0)]]
Sampler2D texture;
[[vk::binding(0, 1)]]
Sampler2D toonTex;
[[vk::binding(0, 2)]]
Sampler2D sphTex;

float3 ComputeTexMulFactor(float3 texColor, float4 factor) {
  float3 ret = texColor * factor.rgb;
  return lerp(float3(1.0, 1.0, 1.0), ret, factor.a);
}

float3 ComputeTexAddFactor(float3 texColor, float4 factor) {
  float3 ret = texColor + (texColor - float3(1.0)) * factor.a;
  ret = clamp(ret, float3(0.0), float3(1.0)) + factor.rgb;
  return ret;
}

[shader("fragment")]
float4 main(VertexOut pin, uniform ShaderData *sd, uniform MaterialData *md)
    : SV_Target {
  float3 lightColor = float3(1.0);
  float3 eyeDir = normalize(-pin.worldPos);
  float3 lightDir = normalize(-md.lightPos).xyz;
  float3 nor = normalize(pin.worldNormal);
  float ln = dot(nor, lightDir);
  ln = clamp(ln + 0.5, 0.0, 1.0);
  float3 color = float3(0.0);
  float3 diffuseColor = md.diffuse * lightColor;
  color = diffuseColor;
  color += md.ambient.rgb;
  color = saturate(color);

  float4 texColor = texture.Sample(float2(pin.uv.x, 1.0 - pin.uv.y));
  texColor.rgb = ComputeTexMulFactor(texColor.rgb, md.texMulFactor);
  texColor.rgb = ComputeTexAddFactor(texColor.rgb, md.texAddFactor);
  color *= texColor.rgb;

  if (md.alpha == 0)
    discard;

  float2 sphUV = float2(0.0);
  sphUV.x = nor.x * 0.5 + 0.5;
  sphUV.y = nor.y * 0.5 + 0.5;
  float3 sphColor = sphTex.Sample(sphUV).rgb;
  sphColor = ComputeTexMulFactor(sphColor, md.sphereTexMulFactor);
  sphColor = ComputeTexAddFactor(sphColor, md.sphereTexAddFactor);
  color *= (1.0 + sphColor * 0.1);

  float3 toonColor = toonTex.Sample(float2(0.0, 1.0 - ln)).rgb;
  toonColor = ComputeTexMulFactor(toonColor, md.toonTexMulFactor);
  toonColor = ComputeTexAddFactor(toonColor, md.toonTexAddFactor);
  color *= toonColor;

  float3 specular = float3(0.0);
  if (md.specularPower > 0) {
    float3 halfVec = normalize(lightDir + eyeDir);
    float3 specularColor = md.specular.rgb * lightColor;
    specular +=
        pow(max(0.0, dot(halfVec, nor)), md.specularPower) * specularColor;
  }

  color += specular;
  return float4(color, md.alpha * texColor.a);
}
