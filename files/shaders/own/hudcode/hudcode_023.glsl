// generated from OpenCE port/assets/hud/svg/hud_xbox_order__bitmaps__combined__hud_ammo_meters.svg: do not edit
// hud_ammo_meters__0, cell 6 (map texels [108, 45, 219, 62]): code 23; its table: xbox360/graphics/xenon_hudcode.h
uniform vec4 hud[8];
#define AA 1.0
vec4 hudcode(vec2 uv)
{
	vec2 h0 = uv * vec2(1024.0, 1024.0) + vec2(4.0, 0.0);
	float h1 = max(0.5 * (fwidth(h0).x + fwidth(h0).y) * AA, 0.05);
	float h2 = h0.x;
	float h3 = h0.y;
	float h4 = h3 - -2.0;
	float h5 = h4 - 216.0;
	float h6 = h5 * -0.465837;
	float h7 = h2 - h6;
	float h8 = h7 - 460.177111;
	float h9 = h8 * 0.048298;
	float h10 = h9 + 0.5;
	float h11 = floor(h10);
	float h12 = clamp(h11, 0.0, 19.0);
	float h13 = h2 - 0.0;
	float h14 = h12 * 20.705;
	float h15 = h13 - h14;
	float h16 = h3 - -2.0;
	vec2 h17 = vec2(h15, h16);
	vec2 g19d, g19s;
	vec4 g19w0 = h17.xyxy - hud[0];
	vec4 g19q0 = g19w0 * hud[2];
	vec2 g19t0 = clamp(g19q0.xz + g19q0.yw, 0.0, 1.0);
	vec4 g19e0 = g19w0 - hud[1] * g19t0.xxyy;
	g19e0 = g19e0 * g19e0;
	g19d = g19e0.xz + g19e0.yw;
	vec2 g19y0 = h17.yy - hud[0].yw;
	vec2 g19c0 = abs(step(hud[0].yw, h17.yy) - step(hud[3].yw, h17.yy)) * step(h17.xx, g19y0 * hud[3].xz + hud[0].xz);
	g19s = g19c0;
	vec4 g19w2 = h17.xyxy - hud[4];
	vec4 g19q2 = g19w2 * hud[6];
	vec2 g19t2 = clamp(g19q2.xz + g19q2.yw, 0.0, 1.0);
	vec4 g19e2 = g19w2 - hud[5] * g19t2.xxyy;
	g19e2 = g19e2 * g19e2;
	g19d = min(g19d, g19e2.xz + g19e2.yw);
	vec2 g19y2 = h17.yy - hud[4].yw;
	vec2 g19c2 = abs(step(hud[4].yw, h17.yy) - step(hud[7].yw, h17.yy)) * step(h17.xx, g19y2 * hud[7].xz + hud[4].xz);
	g19s = g19s + g19c2;
	float h19 = sqrt(min(g19d.x, g19d.y)) * (1.0 - 2.0 * ((g19s.x + g19s.y) - 2.0 * floor((g19s.x + g19s.y) * 0.5)));
	float h20 = h12 * 12.0;
	float h21 = h20 + 12.0;
	float h22 = h21 * 0.003922;
	float h23 = h19 / h1;
	float h24 = 0.5 - h23;
	float h25 = clamp(h24, 0.0, 1.0);
	float h26 = 436.0 - h2;
	float h27 = h2 - 880.0;
	float h28 = max(h26, h27);
	float h29 = 180.0 - h3;
	float h30 = h3 - 248.0;
	float h31 = max(h29, h30);
	float h32 = max(h28, h31);
	float h33 = h32 / h1;
	float h34 = 0.5 - h33;
	float h35 = clamp(h34, 0.0, 1.0);
	vec4 h36 = vec4(h22, h25, h22, h25);
	vec4 h37 = h36 * vec4(1.0, h35, 1.0, h35);
	return h37;
}
