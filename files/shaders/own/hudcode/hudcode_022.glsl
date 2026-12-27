// generated from OpenCE port/assets/hud/svg/hud_xbox_order__bitmaps__combined__hud_ammo_meters.svg: do not edit
// hud_ammo_meters__0, cell 5 (map texels [105, 62, 210, 75]): code 22; its table: xbox360/graphics/xenon_hudcode.h
uniform vec4 hud[10];
#define AA 1.0
vec4 hudcode(vec2 uv)
{
	vec2 h0 = uv * vec2(1024.0, 1024.0) + vec2(4.0, 0.0);
	float h1 = max(0.5 * (fwidth(h0).x + fwidth(h0).y) * AA, 0.05);
	vec2 h2 = h0 - vec2(0.0, -3.0);
	vec2 g4d, g4s;
	vec4 g4w0 = h2.xyxy - hud[0];
	vec4 g4q0 = g4w0 * hud[2];
	vec2 g4t0 = clamp(g4q0.xz + g4q0.yw, 0.0, 1.0);
	vec4 g4e0 = g4w0 - hud[1] * g4t0.xxyy;
	g4e0 = g4e0 * g4e0;
	g4d = g4e0.xz + g4e0.yw;
	vec2 g4y0 = h2.yy - hud[0].yw;
	vec2 g4c0 = abs(step(hud[0].yw, h2.yy) - step(hud[3].yw, h2.yy)) * step(h2.xx, g4y0 * hud[3].xz + hud[0].xz);
	g4s = g4c0;
	vec4 g4w2 = h2.xyxy - hud[4];
	vec4 g4q2 = g4w2 * hud[6];
	vec2 g4t2 = clamp(g4q2.xz + g4q2.yw, 0.0, 1.0);
	vec4 g4e2 = g4w2 - hud[5] * g4t2.xxyy;
	g4e2 = g4e2 * g4e2;
	g4d = min(g4d, g4e2.xz + g4e2.yw);
	vec2 g4y2 = h2.yy - hud[4].yw;
	vec2 g4c2 = abs(step(hud[4].yw, h2.yy) - step(hud[7].yw, h2.yy)) * step(h2.xx, g4y2 * hud[7].xz + hud[4].xz);
	g4s = g4s + g4c2;
	float h4 = sqrt(min(g4d.x, g4d.y)) * (1.0 - 2.0 * ((g4s.x + g4s.y) - 2.0 * floor((g4s.x + g4s.y) * 0.5)));
	float h5 = h4 / h1;
	float h6 = 0.5 - h5;
	float h7 = clamp(h6, 0.0, 1.0);
	vec2 h8 = h2 - vec2(0.0, 254.997);
	float h9 = dot(h8, vec2(0.0, 0.022726));
	float h10 = clamp(h9, 0.0, 1.0);
	float h11 = h10 - hud[8].x;
	float h12 = h11 * hud[8].y;
	float h13 = clamp(h12, 0.0, 1.0);
	float h14 = h13 * hud[8].z;
	float h15 = h14 + 0.784314;
	float h16 = h7 * h15;
	vec2 h17 = h2 - vec2(885.666, 400.595);
	float h18 = dot(h17, vec2(-0.001985, -0.000898));
	float h19 = clamp(h18, 0.0, 1.0);
	float h20 = h19 - hud[9].x;
	float h21 = h20 * hud[9].y;
	float h22 = clamp(h21, 0.0, 1.0);
	float h23 = h22 * hud[9].z;
	float h24 = h23 + 1.0;
	float h25 = h0.x;
	float h26 = 424.0 - h25;
	float h27 = h25 - 856.0;
	float h28 = max(h26, h27);
	float h29 = h0.y;
	float h30 = 248.0 - h29;
	float h31 = h29 - 300.0;
	float h32 = max(h30, h31);
	float h33 = max(h28, h32);
	float h34 = h33 / h1;
	float h35 = 0.5 - h34;
	float h36 = clamp(h35, 0.0, 1.0);
	vec4 h37 = vec4(0.0, h7, h24, h16);
	vec4 h38 = h37 * vec4(1.0, h36, 1.0, h36);
	return h38;
}
