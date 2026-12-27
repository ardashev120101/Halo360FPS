// pixel
#version 450 core
in vec4 xD0;
in vec4 xD1;
in vec4 xB0;
in vec4 xB1;
in vec4 xT0;
in vec4 xT1;
in vec4 xT2;
in vec4 xT3;
in float xFog;
layout(location = 0) out vec4 fragment_color;
uniform vec4 ps_c0[8];
uniform vec4 ps_c1[8];
uniform vec4 ps_final_c0;
uniform vec4 ps_final_c1;
uniform vec4 fog_color;
uniform vec4 fog_parameters;
uniform float alpha_reference;
uniform vec4 bump_matrix[4];
uniform vec4 bump_luminance[4];
uniform vec4 texture_scale[4];
uniform sampler2D tex0;
uniform sampler2D tex1;
uniform sampler2D tex2;
uniform sampler2D tex3;
float signed_byte(float x)
{
	float b = floor(x * 255.0 + 0.5);
	return (b >= 128.0 ? b - 256.0 : b) / 127.0;
}
vec3 signed_bytes(vec3 x)
{
	return vec3(signed_byte(x.r), signed_byte(x.g), signed_byte(x.b));
}
void main()
{
	vec4 v0 = xD0;
	vec4 v1 = xD1;
	vec4 t0 = vec4(0.0), t1 = vec4(0.0), t2 = vec4(0.0), t3 = vec4(0.0);
	float dot0 = 0.0, dot1 = 0.0, dot2 = 0.0, dot3 = 0.0;
	/* texture stage 0, mode 1 */
	t0 = texture(tex0, (vec4(xT0.xyz / (xT0.w != 0.0 ? xT0.w : 1.0), 1.0)).xy * texture_scale[0].xy);
	{
		vec2 uv = (vec4(xT0.xyz / (xT0.w != 0.0 ? xT0.w : 1.0), 1.0)).xy * texture_scale[0].xy;
		ivec2 size = textureSize(tex0, 0);
		ivec2 pixel = clamp(ivec2(floor(uv * vec2(size))), ivec2(0), size - 1);
		float threshold = texelFetch(tex0, pixel, 0).r;
		if (threshold > 0.0) t0.rb = vec2(threshold);
	}
	if (t0.a == 0.0) discard;
	/* texture stage 1, mode 0 */
	t1 = vec4(0.0);
	/* texture stage 2, mode 0 */
	t2 = vec4(0.0);
	/* texture stage 3, mode 0 */
	t3 = vec4(0.0);
	float fog_factor = xFog;
	vec4 fog = vec4(fog_color.rgb, clamp(fog_factor, 0.0, 1.0));
	vec4 r0 = vec4(0.0, 0.0, 0.0, t0.a);
	vec4 r1 = vec4(0.0);
	/* combiner stage 0 */
	{
		vec3 cA = max(vec3(ps_c0[0].a), 0.0);
		vec3 cB = (1.0 - clamp(vec4(0.0).rgb, 0.0, 1.0));
		vec3 cC = (-t0.rgb);
		vec3 cD = (1.0 - clamp(vec4(0.0).rgb, 0.0, 1.0));
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB * 4.0), -1.0, 1.0);
		cCD = clamp((cCD * 4.0), -1.0, 1.0);
		cSUM = clamp((cSUM * 4.0), -1.0, 1.0);
		float aA = max(ps_c1[0].a, 0.0);
		float aB = max(t0.b, 0.0);
		float aC = max(ps_c1[0].a, 0.0);
		float aD = max(t0.b, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB * 4.0), -1.0, 1.0);
		aCD = clamp((aCD * 4.0), -1.0, 1.0);
		aSUM = clamp((aSUM * 4.0), -1.0, 1.0);
		r0.rgb = cSUM;
		r0.a = aSUM;
	}
	/* combiner stage 1 */
	{
		vec3 cA = (1.0 - clamp(vec3(r0.a), 0.0, 1.0));
		vec3 cB = max(ps_c0[1].rgb, 0.0);
		vec3 cC = max(vec3(r0.a), 0.0);
		vec3 cD = max(ps_c1[1].rgb, 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = (1.0 - 2.0 * max(r0.b, 0.0));
		float aB = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aC = max(vec4(0.0).b, 0.0);
		float aD = max(vec4(0.0).b, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r0.rgb = cSUM;
		r0.a = aAB;
	}
	/* combiner stage 2 */
	{
		vec3 cA = max(r0.rgb, 0.0);
		vec3 cB = (1.0 - clamp(vec4(0.0).rgb, 0.0, 1.0));
		vec3 cC = max(vec3(r0.a), 0.0);
		vec3 cD = max(ps_c1[2].rgb, 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = max(t0.b, 0.0);
		float aB = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aC = (0.5 - max(ps_c1[2].a, 0.0));
		float aD = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r0.rgb = cSUM;
		r0.a = aSUM;
	}
	/* combiner stage 3 */
	{
		vec3 cA = max(r0.rgb, 0.0);
		vec3 cB = (1.0 - clamp(vec4(0.0).rgb, 0.0, 1.0));
		vec3 cC = max(ps_c0[3].rgb, 0.0);
		vec3 cD = (1.0 - clamp(vec4(0.0).rgb, 0.0, 1.0));
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = r0.a >= 0.5 ? cCD : cAB;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = max(ps_c1[3].a, 0.0);
		float aB = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aC = max(ps_c0[3].a, 0.0);
		float aD = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = r0.a >= 0.5 ? aCD : aAB;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r0.rgb = cSUM;
		r0.a = aSUM;
	}
	vec4 ef_product = vec4(clamp(vec4(0.0).rgb, 0.0, 1.0) * clamp(vec4(0.0).rgb, 0.0, 1.0), 0.0);
	vec4 v1r0_sum = vec4(clamp(v1.rgb, 0.0, 1.0) + clamp(r0.rgb, 0.0, 1.0), 0.0);
	vec3 fA = clamp(r0.rgb, 0.0, 1.0);
	vec3 fB = clamp(vec3(t0.a), 0.0, 1.0);
	vec3 fC = clamp(vec4(0.0).rgb, 0.0, 1.0);
	vec3 fD = clamp(vec4(0.0).rgb, 0.0, 1.0);
	float fG = clamp(r0.a, 0.0, 1.0);
	vec4 result = vec4(fA * fB + (1.0 - fA) * fC + fD, fG);
	result.a = mix(1.0, result.a, t0.g);
	fragment_color = clamp(result, 0.0, 1.0);
}
