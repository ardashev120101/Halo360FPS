// pixel (from the console)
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
uniform sampler3D tex1;
uniform samplerCube tex2;
uniform samplerCube tex3;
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
	/* texture stage 1, mode 2 */
	t1 = texture(tex1, (vec4(xT1.xyz / (xT1.w != 0.0 ? xT1.w : 1.0), 1.0)).xyz);
	/* texture stage 2, mode 3 */
	t2 = texture(tex2, (xT2).xyz);
	/* texture stage 3, mode 3 */
	t3 = texture(tex3, (xT3).xyz);
	float fog_factor = xFog;
	vec4 fog = vec4(fog_color.rgb, clamp(fog_factor, 0.0, 1.0));
	vec4 r0 = vec4(0.0, 0.0, 0.0, t0.a);
	vec4 r1 = vec4(0.0);
	/* combiner stage 0 */
	{
		vec3 cA = (2.0 * max(t0.rgb, 0.0) - 1.0);
		vec3 cB = (2.0 * max(t2.rgb, 0.0) - 1.0);
		vec3 cC = max(vec4(0.0).rgb, 0.0);
		vec3 cD = max(vec4(0.0).rgb, 0.0);
		vec3 cAB = vec3(dot(cA, cB));
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = (2.0 * max(t3.b, 0.0) - 1.0);
		float aB = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aC = (2.0 * max(t3.b, 0.0) - 1.0);
		float aD = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB * 4.0), -1.0, 1.0);
		aCD = clamp((aCD * 4.0), -1.0, 1.0);
		aSUM = clamp((aSUM * 4.0), -1.0, 1.0);
		r0.rgb = cAB;
		v0.a = aSUM;
	}
	/* combiner stage 1 */
	{
		vec3 cA = (2.0 * max(t0.rgb, 0.0) - 1.0);
		vec3 cB = (r0.rgb);
		vec3 cC = (max(t2.rgb, 0.0) - 0.5);
		vec3 cD = (2.0 * max(vec4(0.0).rgb, 0.0) - 1.0);
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB * 2.0), -1.0, 1.0);
		cCD = clamp((cCD * 2.0), -1.0, 1.0);
		cSUM = clamp((cSUM * 2.0), -1.0, 1.0);
		float aA = (2.0 * max(t2.b, 0.0) - 1.0);
		float aB = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aC = (2.0 * max(t2.b, 0.0) - 1.0);
		float aD = (1.0 - clamp(vec4(0.0).b, 0.0, 1.0));
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB * 4.0), -1.0, 1.0);
		aCD = clamp((aCD * 4.0), -1.0, 1.0);
		aSUM = clamp((aSUM * 4.0), -1.0, 1.0);
		r1.rgb = cSUM;
		v1.a = aSUM;
	}
	/* combiner stage 2 */
	{
		vec3 cA = (r1.rgb);
		vec3 cB = (2.0 * max(t3.rgb, 0.0) - 1.0);
		vec3 cC = max(t0.rgb, 0.0);
		vec3 cD = max(t1.rgb, 0.0);
		vec3 cAB = vec3(dot(cA, cB));
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = (1.0 - clamp(r0.b, 0.0, 1.0));
		float aB = max(ps_c1[2].a, 0.0);
		float aC = max(r0.b, 0.0);
		float aD = max(ps_c0[2].a, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r1.rgb = cAB;
		r0.a = aSUM;
	}
	/* combiner stage 3 */
	{
		vec3 cA = (1.0 - clamp(r0.rgb, 0.0, 1.0));
		vec3 cB = max(ps_c1[3].rgb, 0.0);
		vec3 cC = max(r0.rgb, 0.0);
		vec3 cD = max(ps_c0[3].rgb, 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = max(r1.b, 0.0);
		float aB = max(r1.b, 0.0);
		float aC = max(v0.a, 0.0);
		float aD = max(v1.a, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r0.rgb = cSUM;
		r1.a = aAB;
		v1.a = aCD;
	}
	/* combiner stage 4 */
	{
		vec3 cA = max(r0.rgb, 0.0);
		vec3 cB = max(t1.rgb, 0.0);
		vec3 cC = max(vec3(r0.a), 0.0);
		vec3 cD = max(t1.rgb, 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = vec3(dot(cC, cD));
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB * 4.0), -1.0, 1.0);
		cCD = clamp((cCD * 4.0), -1.0, 1.0);
		cSUM = clamp((cSUM * 4.0), -1.0, 1.0);
		float aA = max(r1.a, 0.0);
		float aB = max(r1.a, 0.0);
		float aC = max(v1.a, 0.0);
		float aD = max(r0.a, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r0.rgb = cAB;
		r1.rgb = cCD;
		r1.a = aAB;
		v1.a = aCD;
	}
	/* combiner stage 5 */
	{
		vec3 cA = max(r0.rgb, 0.0);
		vec3 cB = max(vec3(v1.a), 0.0);
		vec3 cC = max(r1.rgb, 0.0);
		vec3 cD = max(vec3(r1.a), 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = vec3(dot(cC, cD));
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = max(r1.a, 0.0);
		float aB = max(r1.a, 0.0);
		float aC = max(vec4(0.0).b, 0.0);
		float aD = max(vec4(0.0).b, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r0.rgb = cAB;
		r1.rgb = cCD;
		r1.a = aAB;
	}
	/* combiner stage 6 */
	{
		vec3 cA = max(vec4(0.0).rgb, 0.0);
		vec3 cB = max(vec4(0.0).rgb, 0.0);
		vec3 cC = max(vec4(0.0).rgb, 0.0);
		vec3 cD = max(vec4(0.0).rgb, 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = max(r1.a, 0.0);
		float aB = max(r1.a, 0.0);
		float aC = max(vec4(0.0).b, 0.0);
		float aD = max(vec4(0.0).b, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r1.a = aAB;
	}
	/* combiner stage 7 */
	{
		vec3 cA = max(vec4(0.0).rgb, 0.0);
		vec3 cB = max(vec4(0.0).rgb, 0.0);
		vec3 cC = max(vec4(0.0).rgb, 0.0);
		vec3 cD = max(vec4(0.0).rgb, 0.0);
		vec3 cAB = cA * cB;
		vec3 cCD = cC * cD;
		vec3 cSUM = cAB + cCD;
		cAB = clamp((cAB), -1.0, 1.0);
		cCD = clamp((cCD), -1.0, 1.0);
		cSUM = clamp((cSUM), -1.0, 1.0);
		float aA = max(r1.a, 0.0);
		float aB = max(r1.a, 0.0);
		float aC = max(vec4(0.0).b, 0.0);
		float aD = max(vec4(0.0).b, 0.0);
		float aAB = aA * aB;
		float aCD = aC * aD;
		float aSUM = aAB + aCD;
		aAB = clamp((aAB), -1.0, 1.0);
		aCD = clamp((aCD), -1.0, 1.0);
		aSUM = clamp((aSUM), -1.0, 1.0);
		r1.a = aAB;
	}
	vec4 ef_product = vec4(clamp(vec3(r1.a), 0.0, 1.0) * (1.0 - clamp(vec4(0.0).rgb, 0.0, 1.0)), 0.0);
	vec4 v1r0_sum = vec4(clamp(v1.rgb, 0.0, 1.0) + clamp(r0.rgb, 0.0, 1.0), 0.0);
	vec3 fA = clamp(r0.rgb, 0.0, 1.0);
	vec3 fB = clamp(ef_product.rgb, 0.0, 1.0);
	vec3 fC = clamp(vec4(0.0).rgb, 0.0, 1.0);
	vec3 fD = clamp(vec4(0.0).rgb, 0.0, 1.0);
	float fG = clamp(r1.b, 0.0, 1.0);
	vec4 result = vec4(fA * fB + (1.0 - fA) * fC + fD, fG);
	if (!(floor(clamp(result.a, 0.0, 1.0) * 255.0 + 0.5) > alpha_reference)) discard;
	fragment_color = clamp(result, 0.0, 1.0);
}
