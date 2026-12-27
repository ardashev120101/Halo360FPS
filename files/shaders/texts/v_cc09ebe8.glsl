// vertex
#version 450 core
uniform vec4 c[192];
uniform vec4 viewport_scale;
uniform vec4 viewport_offset;
uniform float point_size;
uniform float screen_offset;
uniform vec4 height_fade;
uniform float depth_bias;
out vec4 xD0;
out vec4 xD1;
out vec4 xB0;
out vec4 xB1;
out vec4 xT0;
out vec4 xT1;
out vec4 xT2;
out vec4 xT3;
out float xFog;
invariant gl_Position;
vec4 unpack_normpacked3(uint p)
{
	int x = int(p << 21) >> 21;
	int y = int(p << 10) >> 21;
	int z = int(p) >> 22;
	return vec4(float(x) / 1023.0, float(y) / 1023.0, float(z) / 511.0, 1.0);
}
vec4 nv2a_rcc(float x)
{
	float r = 1.0 / x;
	if (r > 0.0) r = clamp(r, 5.42101e-20, 1.884467e+19);
	else r = clamp(r, -1.884467e+19, -5.42101e-20);
	return vec4(r);
}
vec4 nv2a_exp(float x)
{
	return vec4(exp2(floor(x)), fract(x), exp2(x), 1.0);
}
vec4 nv2a_log(float x)
{
	x = abs(x);
	if (x == 0.0) return vec4(-1.0e30, 1.0, -1.0e30, 1.0);
	float e = floor(log2(x));
	return vec4(e, x / exp2(e), log2(x), 1.0);
}
vec4 nv2a_lit(vec4 s)
{
	float specular = s.x > 0.0 ? pow(max(s.y, 0.0), clamp(s.w, -127.9961, 127.9961)) : 0.0;
	return vec4(1.0, max(s.x, 0.0), specular, 1.0);
}
layout(location = 0) in vec4 v0_in;
layout(location = 1) in uint v1_packed;
layout(location = 2) in uint v2_packed;
layout(location = 3) in uint v3_packed;
layout(location = 4) in vec4 v4_in;
layout(location = 5) in vec4 v5_in;
layout(location = 6) in vec4 v6_in;
layout(location = 7) in vec4 v7_in;
layout(location = 8) in vec4 v8_in;
layout(location = 9) in vec4 v9_in;
layout(location = 10) in vec4 v10_in;
layout(location = 11) in vec4 v11_in;
layout(location = 12) in vec4 v12_in;
layout(location = 13) in vec4 v13_in;
layout(location = 14) in vec4 v14_in;
layout(location = 15) in vec4 v15_in;
void main()
{
	vec4 v0 = v0_in;
	vec4 v1 = unpack_normpacked3(v1_packed);
	vec4 v2 = unpack_normpacked3(v2_packed);
	vec4 v3 = unpack_normpacked3(v3_packed);
	vec4 v4 = v4_in;
	vec4 v5 = v5_in;
	vec4 v6 = v6_in;
	vec4 v7 = v7_in;
	vec4 v8 = v8_in;
	vec4 v9 = v9_in;
	vec4 v10 = v10_in;
	vec4 v11 = v11_in;
	vec4 v12 = v12_in;
	vec4 v13 = v13_in;
	vec4 v14 = v14_in;
	vec4 v15 = v15_in;
	vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0), r3 = vec4(0.0);
	vec4 r4 = vec4(0.0), r5 = vec4(0.0), r6 = vec4(0.0), r7 = vec4(0.0);
	vec4 r8 = vec4(0.0), r9 = vec4(0.0), r10 = vec4(0.0), r11 = vec4(0.0);
	vec4 oPos = vec4(0.0, 0.0, 0.0, 1.0);
	vec4 oD0 = vec4(0.0, 0.0, 0.0, 1.0), oD1 = vec4(0.0, 0.0, 0.0, 1.0);
	vec4 oB0 = vec4(0.0, 0.0, 0.0, 1.0), oB1 = vec4(0.0, 0.0, 0.0, 1.0);
	vec4 oT0 = vec4(0.0, 0.0, 0.0, 1.0), oT1 = vec4(0.0, 0.0, 0.0, 1.0);
	vec4 oT2 = vec4(0.0, 0.0, 0.0, 1.0), oT3 = vec4(0.0, 0.0, 0.0, 1.0);
	vec4 oFog = vec4(1.0), oPts = vec4(point_size), oUnused = vec4(0.0);
	int a0 = 0;
	vec4 A, B, C, mac, ilu;
	vec4 clip_position = vec4(0.0);
	bool clip_captured = false;
	float reversed_z = 0.0;
	/* 0 */
	A = v5.xyzw;
	B = c[7].wwww;
	C = v5.xyzw;
	mac = A * B;
	r2.xy = mac.xy;
	/* 1 */
	A = r2.xxxx;
	B = v0.xyzw;
	C = v0.xyzw;
	mac = A;
	a0 = int(floor(mac.x + 0.001));
	/* 2 */
	A = v6.xxxx;
	B = c[clamp(a0 + 60, 0, 191)].xyzw;
	C = v6.xyzw;
	mac = A * B;
	r3.xyzw = mac.xyzw;
	/* 3 */
	A = v6.xxxx;
	B = c[clamp(a0 + 61, 0, 191)].xyzw;
	C = v6.xyzw;
	mac = A * B;
	r4.xyzw = mac.xyzw;
	/* 4 */
	A = v6.xxxx;
	B = c[clamp(a0 + 62, 0, 191)].xyzw;
	C = v6.xyzw;
	mac = A * B;
	r5.xyzw = mac.xyzw;
	/* 5 */
	A = r2.yyyy;
	B = v0.xyzw;
	C = v0.xyzw;
	mac = A;
	a0 = int(floor(mac.x + 0.001));
	/* 6 */
	A = v6.wwww;
	B = v6.xyzw;
	C = -v6.xxxx;
	mac = A + C;
	r6.x = mac.x;
	/* 7 */
	A = v4.xyzw;
	B = c[12].xyyy;
	C = v4.xyzw;
	mac = A * B;
	oT0.xy = mac.xy;
	/* 8 */
	A = r6.xxxx;
	B = c[clamp(a0 + 60, 0, 191)].xyzw;
	C = r3.xyzw;
	mac = A * B + C;
	r7.xyzw = mac.xyzw;
	/* 9 */
	A = r6.xxxx;
	B = c[clamp(a0 + 61, 0, 191)].xyzw;
	C = r4.xyzw;
	mac = A * B + C;
	r8.xyzw = mac.xyzw;
	/* 10 */
	A = r6.xxxx;
	B = c[clamp(a0 + 62, 0, 191)].xyzw;
	C = r5.xyzw;
	mac = A * B + C;
	r9.xyzw = mac.xyzw;
	/* 11 */
	A = v0.xyzw;
	B = r7.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	r10.x = mac.x;
	/* 12 */
	A = v0.xyzw;
	B = r8.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	r10.y = mac.y;
	/* 13 */
	A = v0.xyzw;
	B = r9.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	r10.z = mac.z;
	/* 14 */
	A = v1.xyzw;
	B = r7.xyzw;
	C = v1.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r11.x = mac.x;
	/* 15 */
	A = v1.xyzw;
	B = r8.xyzw;
	C = v1.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r11.y = mac.y;
	/* 16 */
	A = v1.xyzw;
	B = r9.xyzw;
	C = v1.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r11.z = mac.z;
	/* 17 */
	A = v2.xyzw;
	B = r7.xyzw;
	C = v2.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r3.x = mac.x;
	/* 18 */
	A = r11.xyzw;
	B = r11.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r0.w = mac.w;
	/* 19 */
	A = v2.xyzw;
	B = r9.xyzw;
	C = v2.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r3.z = mac.z;
	/* 20 */
	A = v2.xyzw;
	B = r8.xyzw;
	C = r0.wwww;
	mac = vec4(dot(A.xyz, B.xyz));
	ilu = vec4(inversesqrt(abs(C.x)));
	r3.y = mac.y;
	r1.w = ilu.w;
	/* 21 */
	A = v3.xyzw;
	B = r7.xyzw;
	C = v3.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r6.x = mac.x;
	/* 22 */
	A = r11.xyzw;
	B = r1.wwww;
	C = v0.xyzw;
	mac = A * B;
	r2.xyz = mac.xyz;
	/* 23 */
	A = r3.xyzw;
	B = r3.xyzw;
	C = r2.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	ilu = C;
	r4.w = mac.w;
	oT2.xyz = ilu.xyz;
	/* 24 */
	A = v3.xyzw;
	B = r9.xyzw;
	C = v3.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r6.z = mac.z;
	/* 25 */
	A = v3.xyzw;
	B = r8.xyzw;
	C = r4.wwww;
	mac = vec4(dot(A.xyz, B.xyz));
	ilu = vec4(inversesqrt(abs(C.x)));
	r6.y = mac.y;
	r1.w = ilu.w;
	/* 26 */
	A = -r10.xyzw;
	B = v0.xyzw;
	C = c[4].xyzw;
	mac = A + C;
	r9.xyz = mac.xyz;
	/* 27 */
	A = r3.xyzw;
	B = r1.wwww;
	C = v0.xyzw;
	mac = A * B;
	r5.xyz = mac.xyz;
	/* 28 */
	A = r6.xyzw;
	B = r6.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	r7.w = mac.w;
	/* 29 */
	A = r10.xyzw;
	B = c[0].xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	oPos.x = mac.x;
	/* 30 */
	A = r9.xyzw;
	B = r2.xyzw;
	C = r7.wwww;
	mac = vec4(dot(A.xyz, B.xyz));
	ilu = vec4(inversesqrt(abs(C.x)));
	r11.x = mac.x;
	r1.w = ilu.w;
	/* 31 */
	A = r10.xyzw;
	B = c[1].xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	oPos.y = mac.y;
	/* 32 */
	A = r6.xyzw;
	B = r1.wwww;
	C = v0.xyzw;
	mac = A * B;
	r8.xyz = mac.xyz;
	/* 33 */
	A = r11.xxxx;
	B = r2.xyzw;
	C = v0.xyzw;
	mac = A * B;
	r0.xyz = mac.xyz;
	/* 34 */
	A = r0.xyzz;
	B = c[4].wwww;
	C = -r9.xyzw;
	mac = A * B + C;
	r3.xyz = mac.xyz;
	/* 35 */
	A = r10.xyzw;
	B = c[2].xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	reversed_z = dot(A.xyz, c[3].xyz - c[2].xyz) + (c[3].w - c[2].w);
	oPos.z = mac.z;
	/* 36 */
	A = r10.xyzw;
	B = c[3].xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	oPos.w = mac.w;
	/* 37 */
	A = -c[5].xyzw;
	B = r8.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	oT1.x = mac.x;
	/* 38 */
	A = -c[5].xyzw;
	B = r5.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	oT1.y = mac.y;
	/* 39 */
	A = -c[5].xyzw;
	B = r2.xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz));
	oT1.z = mac.z;
	/* 40 */
	A = r10.xyzw;
	B = c[9].xyzw;
	C = r3.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	ilu = C;
	r2.x = mac.x;
	oT3.xyz = ilu.xyz;
	/* 41 */
	A = r10.xyzw;
	B = c[10].xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	r2.y = mac.y;
	/* 42 */
	A = r10.xyzw;
	B = c[8].xyzw;
	C = v0.xyzw;
	mac = vec4(dot(A.xyz, B.xyz) + B.w);
	r3.z = mac.z;
	/* 43 */
	A = v4.wwww;
	B = v4.xyzw;
	C = -r2.xyzw;
	mac = A + C;
	r3.xy = mac.xy;
	/* 44 */
	A = oPos.xyzw;
	B = c[58].xyzw;
	C = oPos.wwww;
	mac = A * B;
	ilu = nv2a_rcc(C.x);
	clip_position = oPos;
	clip_captured = true;
	r1.x = ilu.x;
	oPos.xyz = mac.xyz;
	/* 45 */
	A = r3.xyzw;
	B = v4.zzzz;
	C = v4.xyzw;
	mac = max(A, B);
	r4.xyz = mac.xyz;
	/* 46 */
	A = r4.xyzw;
	B = r4.xyzw;
	C = v0.xyzw;
	mac = A * B;
	r4.xy = mac.xy;
	/* 47 */
	A = r4.xyzw;
	B = v4.wwww;
	C = v4.xyzw;
	mac = min(A, B);
	r5.xyz = mac.xyz;
	/* 48 */
	A = r5.xxxx;
	B = v0.xyzw;
	C = r5.yyyy;
	mac = A + C;
	r6.x = mac.x;
	/* 49 */
	A = r5.zzzz;
	B = c[11].xxxx;
	C = v0.xyzw;
	mac = A * B;
	r11.z = mac.z;
	/* 50 */
	A = r6.xyzw;
	B = v4.wwww;
	C = v4.xyzw;
	mac = min(A, B);
	r5.x = mac.x;
	/* 51 */
	A = v4.wwww;
	B = v4.xyzw;
	C = -r5.xyzw;
	mac = A + C;
	r7.xy = mac.xy;
	/* 52 */
	A = oPos.xyzw;
	B = r1.xxxx;
	C = c[59].xyzw;
	mac = A * B + C;
	oPos.xyz = mac.xyz;
	/* 53 */
	A = r7.xyzw;
	B = r7.xyzw;
	C = v0.xyzw;
	mac = A * B;
	r8.xy = mac.xy;
	/* 54 */
	A = r8.yyyy;
	B = v0.xyzw;
	C = -r8.xxxx;
	mac = A + C;
	r9.y = mac.y;
	/* 55 */
	A = c[11].yyyy;
	B = r9.yyyy;
	C = r8.xxxx;
	mac = A * B + C;
	r10.w = mac.w;
	/* 56 */
	A = r10.wwww;
	B = c[11].zzzz;
	C = v0.xyzw;
	mac = A * B;
	r11.w = mac.w;
	/* 57 */
	A = -r11.xyzw;
	B = v4.xyzw;
	C = v4.wwww;
	mac = A + C;
	r0.zw = mac.zw;
	/* 58 */
	A = r0.zzzz;
	B = r0.wwww;
	C = v0.xyzw;
	mac = A * B;
	oD0.w = mac.w;
	if (height_fade.w != 0.0)
	{
		float faded = clamp((height_fade.y - (oT0.z - height_fade.z) / height_fade.w) * height_fade.x, 0.0, 1.0);
		oD0 *= faded;
		oD1 *= faded;
	}
	/* undo the screen-space conversion done with c[-38] and c[-37] */
	vec3 scale = vec3(viewport_scale.x != 0.0 ? viewport_scale.x : 1.0,
		viewport_scale.y != 0.0 ? viewport_scale.y : 1.0,
		viewport_scale.z != 0.0 ? viewport_scale.z : 1.0);
	vec4 position;
	if (clip_captured)
		position = vec4((clip_position.xyz * c[58].xyz + (c[59].xyz + vec3(0.5 + screen_offset, 0.5, 0.0)
			- viewport_offset.xyz) * clip_position.w) / scale, clip_position.w);
	else
	{
		vec3 ndc = (vec3(oPos.xy + vec2(0.5 + screen_offset, 0.5), oPos.z) - viewport_offset.xyz) / scale;
		position = vec4(ndc * oPos.w, oPos.w);
	}
	if (clip_captured)
		position.z = (reversed_z * c[58].z + (scale.z - c[58].z - c[59].z + viewport_offset.z) * clip_position.w)
			/ scale.z;
	else
		position.z = position.w - position.z;
	position.z += depth_bias * position.w;
	if (!(abs(position.w) > 0.0))
		position = vec4(0.0, 0.0, 0.0, -1.0);
	gl_Position = position;
	gl_PointSize = oPts.x;
	xD0 = clamp(oD0, 0.0, 1.0);
	xD1 = clamp(oD1, 0.0, 1.0);
	xB0 = clamp(oB0, 0.0, 1.0);
	xB1 = clamp(oB1, 0.0, 1.0);
	xT0 = oT0;
	xT1 = oT1;
	xT2 = oT2;
	xT3 = oT3;
	xFog = oFog.x;
}
