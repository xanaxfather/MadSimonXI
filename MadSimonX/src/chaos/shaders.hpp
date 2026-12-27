#pragma once

//
// The screen effects, as GLSL. Every one of them is the body of
//
//     vec3 fx(vec2 uv)
//
// with these at hand: S(uv) reads the picture, P(uv) the previous frame and
// D(uv) the distance in units; hash, noise and lum are helpers; t is the time,
// res the size of the screen, a its width to height, p the parameters.
//
struct Shader_t
{
	const char *name;
	const char *body;
};

static const char c_prelude[] = R"(#version 120
uniform sampler2D tex, prv, dep, hnd;
uniform float two;
uniform vec2 res;
uniform float t, amt, seed, dt;
uniform vec4 p, proj;
uniform vec3 mul, add, fogc, ringc;
uniform vec4 spot, misc, dist;
uniform vec4 lpos[24], lcol[24];
uniform vec4 view;
uniform int lights;
uniform vec3 mx, my, mz, mt;
float a = res.x / res.y;
vec3 S(vec2 u) { return texture2D(tex, clamp(u, 0.001, 0.999)).rgb; }
vec3 P(vec2 u) { return texture2D(prv, clamp(u, 0.001, 0.999)).rgb; }
float D(vec2 u) {
	if (two > 0.5 && texture2D(hnd, clamp(u, 0.001, 0.999)).r < 0.9999) return 10.0;
	float d = (texture2D(dep, clamp(u, 0.001, 0.999)).r - proj.z) / (proj.w - proj.z);
	if (d < 0.3) return 10.0;
	return proj.y / (d * 2.0 - 1.0 + proj.x);
}
// Where this part of the picture is in the world.
vec3 W(vec2 u) {
	float d = D(u);
	vec3 q = vec3(((u * 2.0 - 1.0) + view.zw) * view.xy * d, -d) - mt;
	return vec3(dot(mx, q), dot(my, q), dot(mz, q));
}
float hash(vec2 v) { return fract(sin(dot(v, vec2(12.9898, 78.233)) + seed) * 43758.5453); }
float noise(vec2 v) {
	vec2 i = floor(v), f = fract(v); f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 v) { return noise(v) * 0.5 + noise(v * 2.1) * 0.3 + noise(v * 4.3) * 0.2; }
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 hue(float h) { return clamp(abs(fract(h + vec3(0.0, 0.667, 0.333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0); }
mat2 rot(float r) { float s = sin(r), c = cos(r); return mat2(c, -s, s, c); }
vec3 C() { return -vec3(dot(mx, mt), dot(my, mt), dot(mz, mt)); }
// Where a place of the world is in the picture. Behind the camera it is outside of it.
vec2 U(vec3 w) {
	vec3 q = mx * w.x + my * w.y + mz * w.z + mt;
	return q.z > -1.0 ? vec2(-1.0) : ((q.xy / -q.z) / view.xy - view.zw) * 0.5 + 0.5;
}
bool inside(vec2 u) { return u.x > 0.0 && u.y > 0.0 && u.x < 1.0 && u.y < 1.0; }
vec3 N(vec3 w) { return normalize(cross(dFdx(w), dFdy(w)) + vec3(0.0, 0.0, 1e-5)); }
// The two directions along a surface
void along(vec3 n, out vec3 s, out vec3 r) {
	vec3 k = abs(n);
	s = k.x > k.y && k.x > k.z ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
	r = k.z > k.x && k.z > k.y ? vec3(0.0, 1.0, 0.0) : vec3(0.0, 0.0, 1.0);
}
// The picture at another place of the same surface, or what is here if that is hidden.
vec3 T(vec3 w, vec3 n, vec3 to, vec3 c) {
	vec2 u = U(to);
	if (!inside(u)) return c;
	return D(u) < 11.0 || abs(dot(W(u) - w, n)) > 6.0 ? c : S(u);
}
bool is(float v) { return abs(p.x - v) < 0.5; }
float edge(vec2 u, float w) {
	vec2 e = vec2(w / res.x, w / res.y);
	float x = lum(S(u + vec2(e.x, 0))) - lum(S(u - vec2(e.x, 0)));
	float y = lum(S(u + vec2(0, e.y))) - lum(S(u - vec2(0, e.y)));
	return sqrt(x * x + y * y);
}
vec3 blur(vec2 u, float r) {
	vec3 c = vec3(0.0); float w = 0.0;
	for (int i = 0; i < 24; i++) {
		float k = float(i) + 0.5, l = sqrt(k / 24.0), g = k * 2.39996;
		c += S(u + vec2(cos(g) / a, sin(g)) * l * r); w += 1.0;
	}
	return c / w;
}
)";

static const char c_epilogue[] = R"(
void main() {
	vec2 uv = gl_TexCoord[0].st;
	gl_FragColor = vec4(mix(S(uv), clamp(fx(uv), 0.0, 1.0), amt), 1.0);
}
)";

static const Shader_t c_shaders[] = {
{ "copy", "return S(uv);" },

{ "mirror", R"(
	if (is(0.0)) uv.x = 1.0 - uv.x;
	else if (is(1.0)) uv.x = abs(uv.x - 0.5) + 0.5;
	else { uv = abs(uv - 0.5) + 0.5; uv.y = 1.0 - uv.y + 0.25; uv.x -= 0.25; }
	return S(uv);)" },

{ "oldfilm", R"(
	if (is(2.0)) uv += (vec2(hash(vec2(floor(t * 16.0), 1.0)), hash(vec2(floor(t * 16.0), 2.0))) - 0.5) * 0.006;
	float l = pow(lum(S(uv)), 0.8) * 1.15;
	if (is(0.0)) return vec3(l);
	vec3 c = vec3(l) * vec3(1.15, 0.95, 0.70);
	if (is(1.0)) return c;
	float f = floor(t * 16.0);
	l = l * 1.2 + (hash(uv * res + f) - 0.5) * 0.18;
	l *= 0.85 + 0.15 * hash(vec2(f, 3.0));
	float x = hash(vec2(f, 5.0));
	l += (1.0 - smoothstep(0.0, 0.0015, abs(uv.x - x))) * 0.4 * step(0.4, hash(vec2(f, 6.0)));
	vec2 d = vec2(hash(vec2(f, 7.0)), hash(vec2(f, 8.0)));
	l -= (1.0 - smoothstep(0.004, 0.012, length((uv - d) * vec2(a, 1.0)))) * 0.6;
	vec2 v = uv - 0.5;
	return vec3(l) * (1.0 - smoothstep(0.35, 0.8, length(v) * 1.15));)" },

{ "negative", R"(
	vec3 c = S(uv);
	if (is(0.0)) return 1.0 - c;
	if (is(1.0)) { c = pow(c, vec3(0.7)); return abs(sin(c * 9.0)); }
	return clamp((1.0 - c.gbr) * (1.0 - lum(c)) * 0.6 + c.brg * 1.4, 0.0, 1.0);)" },

{ "drunk", R"(
	vec2 w = vec2(sin(uv.y * 7.0 + t * 1.7), cos(uv.x * 6.0 + t * 1.3)) * 0.022;
	vec2 o = vec2(sin(t * 0.9), cos(t * 0.7) * 0.5) * 0.045;
	if (is(0.0)) return S(uv + w);
	if (is(1.0)) return (S(uv + o) + S(uv - o)) * 0.5;
	vec2 v = uv - 0.5; float r = length(v);
	v = rot(sin(t * 0.8) * 0.35 * (1.0 - r)) * v;
	uv = v + 0.5 + w * 1.4;
	return (S(uv + o) * vec3(1.1, 0.9, 1.0) + S(uv - o) * vec3(0.9, 1.1, 1.0)) * 0.5;)" },

{ "pixels", R"(
	vec2 g = floor(res / p.y);
	vec2 u = (floor(uv * g) + 0.5) / g;
	vec3 c = vec3(0.0);
	for (int x = -1; x <= 1; x++) for (int y = -1; y <= 1; y++) c += S(u + vec2(x, y) / g * 0.33);
	c = pow(c / 9.0, vec3(0.8));
	// More steps for the dark, there is a lot of it here.
	c = floor(sqrt(c) * p.z + 0.5) / p.z;
	return c * c;)" },

{ "vhs", R"(
	float l = floor(uv.y * 240.0);
	float j = (hash(vec2(l, floor(t * 20.0))) - 0.5) * 0.004;
	float band = 0.0;
	if (is(0.0)) { float y = fract(uv.y + t * 0.07); band = smoothstep(0.90, 0.95, y) * (1.0 - smoothstep(0.95, 1.0, y)); }
	else if (is(1.0)) { band = step(0.86, uv.y) * 0.8 + step(uv.y, 0.06) * 0.8; j += sin(t * 30.0) * 0.0015; }
	else { float y = fract(uv.y * 3.0 - t * 2.0); band = step(0.8, y); j *= 4.0; }
	uv.x += j + band * (noise(vec2(l * 0.3, t * 25.0)) - 0.5) * 0.12;
	vec3 c = vec3(S(uv + vec2(0.004, 0)).r, S(uv).g, S(uv - vec2(0.004, 0)).b);
	c = mix(vec3(lum(c)), c, 0.75) * 1.15 + 0.03;
	c += band * step(0.75, hash(vec2(floor(uv.x * 160.0), l + floor(t * 30.0)))) * 0.7;
	return c * (0.9 + 0.1 * sin(uv.y * res.y * 1.5)) + (hash(uv * res + fract(t)) - 0.5) * 0.06;)" },

{ "thermal", R"(
	float l = pow(lum(blur(uv, 0.004)), 0.45) * 1.25;
	if (is(1.0)) {
		l = pow(lum(S(uv)), 0.42) * 1.35 + (hash(uv * res + fract(t)) - 0.5) * 0.16;
		float v = 1.0 - smoothstep(0.42, 0.52, length((uv - 0.5) * vec2(a, 1.0)) * 0.9);
		return vec3(0.15, 1.0, 0.25) * l * v * (0.92 + 0.08 * sin(uv.y * res.y * 2.0));
	}
	vec3 c = mix(vec3(0.0, 0.0, 0.25), vec3(0.5, 0.0, 0.6), smoothstep(0.0, 0.3, l));
	c = mix(c, vec3(1.0, 0.25, 0.0), smoothstep(0.25, 0.55, l));
	c = mix(c, vec3(1.0, 0.9, 0.2), smoothstep(0.5, 0.8, l));
	c = mix(c, vec3(1.0), smoothstep(0.8, 1.0, l));
	return is(0.0) ? c : c.bgr * 0.9 + edge(uv, 1.0) * vec3(0.2, 1.0, 1.0);)" },

{ "kaleidoscope", R"(
	vec2 v = (uv - 0.5) * vec2(a, 1.0);
	float r = length(v), n = 6.28318 / p.y;
	float g = atan(v.y, v.x) + t * 0.12;
	g = abs(mod(g, n) - n * 0.5) + t * 0.05;
	v = vec2(cos(g), sin(g)) * r;
	vec2 u = v / vec2(a, 1.0) + 0.5;
	return S(abs(1.0 - abs(1.0 - u)));)" },

{ "ink", R"(
	float e = edge(uv, 1.5) * 9.0;
	if (is(0.0)) {
		float l = pow(lum(S(uv)), 0.5);
		vec2 g = rot(0.6) * uv * res / 5.0;
		float h = step(0.5 + 0.5 * sin(g.x), 1.0 - l * 1.6) * 0.35;
		return vec3(0.95, 0.92, 0.85) * (1.0 - clamp(e + h + step(l, 0.14) * 0.5, 0.0, 1.0));
	}
	if (is(1.0)) return hue(uv.x * 0.5 + uv.y * 0.3 + t * 0.1) * e * 1.4;
	vec2 g = abs(fract(uv * res / 48.0) - 0.5);
	return vec3(0.05, 0.16, 0.42) + e * vec3(0.8, 0.95, 1.0) + step(0.48, max(g.x, g.y)) * 0.06;)" },

{ "fisheye", R"(
	vec2 v = (uv - 0.5) * vec2(a, 1.0);
	float r = length(v);
	if (is(0.0)) v *= 0.45 + 1.3 * r * r;
	else if (is(1.0)) v *= 1.0 / (0.35 + 1.1 * r);
	else {
		if (r > 0.48) return S(uv) * 0.12;
		float z = sqrt(0.2304 - r * r);
		v = v / (z + 0.18) * 0.32;
		return S(v / vec2(a, 1.0) + 0.5) + pow(max(0.0, 1.0 - length((uv - vec2(0.42, 0.68)) * vec2(a, 1.0)) * 7.0), 2.0) * 0.5;
	}
	return S(v / vec2(a, 1.0) + 0.5);)" },

{ "tunnel", R"(
	vec2 v = (uv - 0.5) * vec2(a, 1.0);
	float m;
	if (is(0.0)) m = 1.0 - smoothstep(0.12, 0.34 + 0.03 * sin(t * 2.0), length(v));
	else if (is(1.0)) m = max(1.0 - smoothstep(0.17, 0.18, length(v - vec2(0, 0.08))), step(abs(v.x), 0.07 - v.y * 0.16) * step(v.y, 0.0) * step(-0.32, v.y));
	else m = 1.0 - smoothstep(0.30, 0.32, min(length(v - vec2(0.26, 0)), length(v + vec2(0.26, 0))));
	return S(is(2.0) ? (uv - 0.5) * 0.6 + 0.5 : uv) * m;)" },

{ "onecolor", R"(
	vec3 c = S(uv); float l = pow(lum(c), 0.75);
	vec3 k = is(0.0) ? vec3(1, 0, 0) : is(1.0) ? vec3(0, 1, 0.15) : vec3(0.1, 0.3, 1);
	float m = is(0.0) ? c.r - max(c.g, c.b) : is(1.0) ? c.g - max(c.r, c.b) : c.b - max(c.r, c.g);
	return mix(vec3(l) * 0.7 + k * l * 0.5, k * 1.6, clamp(m * 7.0, 0.0, 1.0) * l * 1.5);)" },

{ "split", R"(
	if (is(0.0)) return vec3(S(uv + vec2(0.010, 0)).r, S(uv - vec2(0.010, 0)).gb);
	float f = floor(t * 12.0);
	if (is(1.0)) {
		float b = step(0.55, hash(vec2(f, 9.0)));
		vec2 g = floor(uv * vec2(9.0, 22.0));
		float h = step(0.72, hash(g + f)) * b;
		uv += h * (vec2(hash(g + f + 1.0), hash(g + f + 2.0)) - 0.5) * 0.14;
		float s = 0.004 + 0.02 * b * hash(vec2(f, 1.0));
		vec3 c = vec3(S(uv + vec2(s, 0)).r, S(uv).g, S(uv - vec2(s, 0)).b);
		return h * step(0.9, hash(g * 3.0 + f)) > 0.5 ? c.brg * 2.0 : c;
	}
	float s = 0.012 + 0.01 * sin(t);
	vec2 d = vec2(cos(t * 0.8) / a, sin(t * 0.8)) * s * 2.0;
	return vec3(S(uv + d).r, S(uv + rot(2.09) * d).g, S(uv + rot(4.19) * d).b);)" },

{ "blur", R"(
	if (is(0.0)) return blur(uv, 0.016 + 0.008 * sin(t * 1.3));
	if (is(1.0)) return blur(uv, 0.03 * smoothstep(0.06, 0.45, length((uv - 0.5) * vec2(a, 1.0))));
	return blur(uv, 0.022 * smoothstep(80.0, 500.0, D(uv)));)" },

{ "trails", R"(
	vec3 c = S(uv), o = P(is(1.0) ? (uv - 0.5) * 0.985 + 0.5 : uv);
	// The same length of a trail at any frame rate
	if (is(2.0)) return max(c, o * exp(-dt * vec3(1.5, 3.2, 2.2)));
	return mix(c, o, exp(-dt * (is(0.0) ? 7.0 : 10.0)));)" },

{ "rainbow", R"(
	vec3 c = S(uv); float l = pow(lum(c), 0.6);
	if (is(0.0)) return l * hue(t * 0.15) * 1.3 + c * 0.25;
	if (is(1.0)) return l * hue(uv.x * 0.8 + uv.y * 0.4 - t * 0.25) * 1.5;
	return l * hue(l * 2.0 + noise(uv * 4.0 + t * 0.3) * 1.2 + t * 0.1) * 1.3;)" },

{ "oldpc", R"(
	float k = is(2.0) ? 5.0 : 4.0;
	vec2 g = floor(res / (k * res.y / 720.0));
	vec2 u = (floor(uv * g) + 0.5) / g;
	vec3 c = S(u); float l = pow(lum(c), 0.6) * 1.2;
	vec2 m = mod(floor(uv * g), 4.0);
	float b = mod(m.x * 2.0 + m.y * 3.0 + mod(m.x * m.y, 2.0) * 5.0, 8.0) / 8.0 - 0.45;
	if (is(0.0) || is(1.0)) {
		vec2 f = fract(uv * g) - 0.5;
		l = clamp(l + b * 0.25, 0.0, 1.0) * (1.0 - smoothstep(0.25, 0.75, length(f)));
		return l * (is(0.0) ? vec3(0.2, 1.4, 0.35) : vec3(1.5, 0.85, 0.15)) + 0.02;
	}
	l = clamp(floor((l + b * 0.28) * 4.0), 0.0, 3.0);
	if (is(2.0)) return l < 0.5 ? vec3(0.06, 0.22, 0.06) : l < 1.5 ? vec3(0.19, 0.38, 0.19) : l < 2.5 ? vec3(0.55, 0.67, 0.06) : vec3(0.61, 0.74, 0.06);
	return l < 0.5 ? vec3(0.0) : l < 1.5 ? vec3(0.33, 1.0, 1.0) * 0.8 : l < 2.5 ? vec3(1.0, 0.33, 1.0) : vec3(1.0);)" },

{ "liquid", R"(
	if (is(0.0)) {
		vec2 w = vec2(sin(uv.y * 16.0 + t * 2.0) + sin(uv.y * 7.0 - t), cos(uv.x * 12.0 + t * 1.6)) * 0.006;
		float c = pow(0.5 + 0.5 * sin((uv.x + uv.y * 0.5 + noise(uv * 5.0 + t * 0.4) * 0.6) * 22.0), 8.0) * 0.10;
		return S(uv + w) * vec3(0.45, 0.95, 1.15) * 1.3 + c * vec3(0.4, 0.9, 1.0) + vec3(0.0, 0.03, 0.06);
	}
	if (is(1.0)) {
		float h = noise(vec2(uv.x * 18.0, uv.y * 14.0 - t * 3.0)) - 0.5;
		return S(uv + vec2(h * 0.016, h * 0.006)) * vec3(1.25, 1.0, 0.75) + vec3(0.04, 0.015, 0.0);
	}
	vec2 g = uv * res / 14.0;
	vec2 o = vec2(hash(floor(g)), hash(floor(g) + 7.0)) - 0.5;
	return S(uv + o * 0.035) * vec3(0.95, 1.02, 1.1) + 0.02;)" },

{ "bouncing", R"(
	float k = 0.42;
	if (is(0.0)) {
		vec2 c = abs(fract(vec2(t * 0.061, t * 0.083) + 0.3) * 2.0 - 1.0) * (1.0 - k);
		vec2 u = (uv - c) / k;
		if (u.x < 0.0 || u.y < 0.0 || u.x > 1.0 || u.y > 1.0) return vec3(0.0);
		return S(u) * 1.15;
	}
	if (is(1.0)) {
		k = 0.5 + 0.42 * sin(t * 0.8); vec2 u = (uv - 0.5) / k + 0.5;
		if (u.x < 0.0 || u.y < 0.0 || u.x > 1.0 || u.y > 1.0) return vec3(0.0);
		return S(u);
	}
	vec2 u = uv; float f = 1.0;
	for (int i = 0; i < 6; i++) { vec2 v = (u - 0.5) / 0.72 + 0.5; if (v.x < 0.0 || v.y < 0.0 || v.x > 1.0 || v.y > 1.0) break; u = v; f *= 0.97; }
	return S(u) * f;)" },

{ "cctv", R"(
	float l, n = hash(uv * res + fract(t)) * 0.10;
	if (is(0.0)) {
		vec2 g = floor(uv * 2.0), u = fract(uv * 2.0);
		if (min(min(u.x, u.y), min(1.0 - u.x, 1.0 - u.y)) < 0.006) return vec3(0.0);
		float i = g.x + g.y * 2.0;
		if (i > 2.5) u.x = 1.0 - u.x; else if (i > 1.5) u = (u - 0.5) * 0.5 + 0.5; else if (i > 0.5) u = 1.0 - u;
		l = pow(lum(S(u)), 0.7);
		return vec3(0.8, 1.0, 0.85) * (l + n) * (0.9 + 0.1 * sin(uv.y * res.y * 1.5));
	}
	vec2 v = uv - 0.5; v *= 0.85 + 0.35 * dot(v, v);
	l = pow(lum(S(v + 0.5)), 0.7);
	return vec3(0.85, 1.0, 0.9) * (l + n) * (0.88 + 0.12 * sin(uv.y * res.y * 1.5)) * (1.0 - smoothstep(0.45, 0.75, length(uv - 0.5)));)" },

{ "jigsaw", R"(
	vec2 n = is(2.0) ? vec2(16.0, 1.0) : vec2(p.y, p.y * 0.75), g = floor(uv * n), u = fract(uv * n);
	float s = floor(t / p.z);
	if (is(0.0)) { g = mod(g + vec2(floor(hash(vec2(g.y, s)) * n.x), 0.0), n); g.y = mod(g.y + floor(hash(vec2(g.x, s + 9.0)) * n.y), n.y); }
	else if (is(1.0)) { float r = floor(hash(g + s) * 4.0); u -= 0.5; if (r > 2.5) u = u.yx * vec2(1, -1); else if (r > 1.5) u = -u; else if (r > 0.5) u = u.yx * vec2(-1, 1); u += 0.5; }
	else { uv.y += (mod(g.x, 2.0) * 2.0 - 1.0) * 0.12 * sin(t * 1.5); return S(uv); }
	float b = min(min(u.x, u.y), min(1.0 - u.x, 1.0 - u.y));
	return S((g + u) / n) * smoothstep(0.0, 0.02, b);)" },

{ "static", R"(
	float f = floor(t * 24.0);
	if (is(0.0)) { float s = fract(t * 0.35); uv.y = fract(uv.y + smoothstep(0.6, 1.0, s) * 2.0); vec3 c = S(uv); return c * step(0.03, uv.y) + (hash(uv * res + f) - 0.5) * 0.15; }
	float n = hash(floor(uv * res / 2.0) + f);
	if (is(1.0)) { float b = smoothstep(0.55, 0.75, noise(vec2(t * 1.4, 3.0))); uv.x += (hash(vec2(floor(uv.y * 120.0), f)) - 0.5) * 0.08 * b; return mix(S(uv), vec3(n), b * 0.85); }
	return mix(pow(S(uv), vec3(0.8)), vec3(n), 0.42);)" },

{ "painting", R"(
	if (is(0.0)) {
		vec3 m[4]; float best = 1e9; vec3 o = vec3(0.0); vec2 e = 1.6 * (res.y / 720.0) / res;
		for (int q = 0; q < 4; q++) {
			vec2 d = vec2(q == 0 || q == 2 ? -1.0 : 1.0, q < 2 ? -1.0 : 1.0); vec3 s = vec3(0.0), v = vec3(0.0);
			for (int x = 0; x < 4; x++) for (int y = 0; y < 4; y++) { vec3 c = S(uv + vec2(x, y) * d * e); s += c; v += c * c; }
			s /= 16.0; v = abs(v / 16.0 - s * s); float w = v.r + v.g + v.b;
			if (w < best) { best = w; o = s; }
		}
		return pow(o, vec3(0.8)) * 1.2;
	}
	vec3 c = pow(S(uv), vec3(0.65));
	if (is(1.0)) { float l = lum(c); c = floor(c * 4.0 + 0.5) / 4.0; return mix(vec3(lum(c)), c, 2.2) * (1.0 - step(0.12, edge(uv, 1.5))); }
	float l = lum(c); vec2 g = uv * res / (res.y / 720.0); float h = 1.0;
	if (l < 0.75) h *= 0.55 + 0.45 * step(0.35, fract((g.x + g.y) / 7.0));
	if (l < 0.5) h *= 0.55 + 0.45 * step(0.35, fract((g.x - g.y) / 7.0));
	if (l < 0.3) h *= 0.5 + 0.5 * step(0.4, fract((g.x + g.y * 0.2) / 5.0));
	if (l < 0.15) h *= 0.4;
	return vec3(0.93, 0.90, 0.84) * h;)" },

{ "whirlpool", R"(
	vec2 v = (uv - 0.5) * vec2(a, 1.0); float r = length(v);
	float k = is(0.0) ? sin(t * 0.7) * 3.5 : 2.5 + sin(t) * 0.5;
	v = rot(k * exp(-r * (is(0.0) ? 2.5 : 4.5)) + (is(0.0) ? 0.0 : t * 0.0)) * v;
	vec3 c = S(v / vec2(a, 1.0) + 0.5);
	return is(0.0) ? c : c * smoothstep(0.02, 0.16, r);)" },

{ "letterbox", R"(
	if (is(0.0)) return S(uv) * step(abs(uv.y - 0.5), 0.17);
	if (is(1.0)) return S(uv) * step(abs(uv.x - 0.5), 0.16) + blur(uv * vec2(0.5, 1.0) + vec2(0.25, 0.0), 0.05) * 0.18 * step(0.16, abs(uv.x - 0.5));
	float s = fract(t * 0.1); return S(uv) * step(abs(uv.x - abs(s * 2.0 - 1.0)), 0.13);)" },

{ "cracked", R"(
	vec2 c = is(0.0) ? vec2(0.5, 0.5) : vec2(0.32, 0.62);
	vec2 v = (uv - c) * vec2(a, 1.0); float r = length(v), g = atan(v.y, v.x);
	float n = is(0.0) ? 14.0 : 22.0;
	float k = g / 6.28318 * n + noise(vec2(g * 3.0, r * 5.0)) * 0.7;
	float i = mod(floor(k), n), e = min(fract(k), 1.0 - fract(k)) * r * 6.0 / n * 2.0;
	float q = pow(r, 0.6) * 5.0 + hash(vec2(i, 3.0)) * 0.8, j = floor(q), w = min(fract(q), 1.0 - fract(q)) * 0.12;
	vec2 o = (vec2(hash(vec2(i, j)), hash(vec2(j, i + 5.0))) - 0.5) * 0.07;
	float line = 1.0 - smoothstep(0.0, 0.004, min(e, w + step(0.35, r)));
	return S(uv + o) * (0.85 + 0.3 * hash(vec2(i + 2.0, j))) + line * 0.45;)" },

{ "ripples", R"(
	vec2 o = vec2(0.0);
	for (int i = 0; i < 4; i++) {
		float k = t * 0.5 + float(i) * 0.25, f = fract(k), n = floor(k) + float(i) * 17.0;
		vec2 c = is(0.0) ? vec2(0.5) : vec2(hash(vec2(n, 1.0)), hash(vec2(n, 2.0)));
		vec2 v = (uv - c) * vec2(a, 1.0); float r = length(v), d = r - f * 1.1;
		o += v / max(r, 0.001) * sin(d * 45.0) * exp(-d * d * 120.0) * (1.0 - f) * 0.05;
	}
	return S(uv - o) + length(o) * 2.0;)" },

{ "coderain", R"(
	float z = res.y / (is(0.0) ? 40.0 : 62.0); vec2 g = floor(uv * res / vec2(z * 0.6, z)), f = fract(uv * res / vec2(z * 0.6, z));
	float s = 4.0 + hash(vec2(g.x, 1.0)) * 12.0, h = fract((g.y + t * s) / 34.0 + hash(vec2(g.x, 2.0)));
	float tail = pow(1.0 - h, 3.0);
	vec2 c = floor(f * vec2(5.0, 7.0)); float on = step(0.48, hash(c + g * 7.0 + floor(t * 3.0 + hash(g) * 9.0))) * step(0.1, f.x) * step(0.1, f.y);
	float l = pow(lum(S(uv)), 0.55);
	if (is(0.0)) return S(uv) * 0.75 + vec3(0.1, 1.0, 0.3) * on * tail * 0.75 + on * step(0.965, 1.0 - h) * 0.5;
	return vec3(0.1, 1.0, 0.3) * on * (l * 1.5 + tail * 0.25) + vec3(0.0, 0.05, 0.01);)" },

{ "frost", R"(
	vec2 v = uv - 0.5; float r = max(abs(v.x), abs(v.y)) * 2.0;
	float n = fbm(uv * vec2(a, 1.0) * 9.0);
	if (is(0.0)) {
		float m = smoothstep(0.55, 1.0, r + (n - 0.5) * 0.7);
		float c = pow(1.0 - abs(noise(uv * 34.0) * 2.0 - 1.0), 5.0);
		return mix(S(uv), blur(uv, 0.02) * 0.6 + vec3(0.34, 0.44, 0.52) + c * 0.2, m * 0.92);
	}
	float pulse = 0.5 + 0.5 * pow(0.5 + 0.5 * sin(t * 5.0), 3.0);
	float m = smoothstep(0.62, 1.05, r + (n - 0.5) * 0.6);
	float w = pow(1.0 - abs(noise(uv * 11.0 + n) * 2.0 - 1.0), 12.0) * smoothstep(0.35, 0.9, r);
	return S(uv) * (1.0 - m * 0.75) * vec3(1.0, 1.0 - m * 0.6, 1.0 - m * 0.6) + vec3(0.42, 0.0, 0.0) * m * pulse + vec3(0.5, 0.02, 0.0) * w * pulse;)" },

{ "eyelids", R"(
	float c = is(0.0) ? pow(0.5 + 0.5 * cos(t * 1.1), 14.0) : smoothstep(-0.1, 0.9, 0.5 + 0.5 * cos(t * 0.8));
	c = clamp(c * (is(0.0) ? 1.25 : 1.05), 0.0, 1.0);
	float x = (uv.x - 0.5) * 2.0, o = 0.75 * (1.0 - c) * (1.0 - 0.35 * x * x);
	return blur(uv, c * 0.02) * smoothstep(0.0, 0.06, o - abs(uv.y - 0.5));)" },

{ "speedlines", R"(
	vec2 v = (uv - 0.5) * vec2(a, 1.0); float r = length(v), g = atan(v.y, v.x);
	float n = noise(vec2(g * 26.0, floor(t * 14.0) * 3.7));
	float m = smoothstep(0.62, 0.9, n) * smoothstep(0.22, 0.7, r);
	vec3 c = vec3(0.0);
	for (int i = 0; i < 10; i++) c += S((uv - 0.5) * (1.0 - float(i) * 0.012 * (is(1.0) ? 2.5 : 1.0)) + 0.5);
	c /= 10.0;
	return is(0.0) ? mix(c, vec3(1.0), m * 0.8) : c * 1.1;)" },

{ "hologram", R"(
	float l = pow(lum(S(uv + vec2((hash(vec2(floor(uv.y * 90.0), floor(t * 15.0))) - 0.5) * 0.006, 0.0))), 0.6);
	float s = 0.7 + 0.3 * sin(uv.y * res.y * 0.9 - t * 12.0);
	vec3 k = is(0.0) ? vec3(0.15, 0.85, 1.0) : vec3(1.0, 0.15, 0.10);
	return k * (l * 1.2 + edge(uv, 1.5) * 4.0) * s + k * 0.05 * (0.5 + 0.5 * sin(uv.y * 6.0 - t * 3.0));)" },

{ "deepfried", R"(
	vec2 v = uv - 0.5; uv = v * (1.0 - 0.15 * sin(t * 3.0) * dot(v, v) * 4.0) + 0.5;
	vec3 c = S(uv), b = blur(uv, 0.006);
	c = clamp(c + (c - b) * 6.0, 0.0, 1.0);
	c = pow(c, vec3(0.55)); c = mix(vec3(lum(c)), c, is(0.0) ? 4.0 : 1.5) * vec3(1.35, 1.05, 0.7);
	return clamp((c - 0.35) * 1.9 + 0.35, 0.0, 1.0) + (hash(uv * res) - 0.5) * 0.12;)" },

// The lighting, always the last one.
{ "missing", R"(
	vec3 c = S(uv);
	if (D(uv) < 11.0) return c;
	vec3 w = W(uv), n = normalize(cross(dFdx(w), dFdy(w)) + vec3(0.0, 0.0, 1e-5)), k = abs(n);
	float l = lum(c), far = 1.0 - smoothstep(700.0, 2200.0, D(uv));
	vec2 g = k.z > k.x && k.z > k.y ? w.xy : k.x > k.y ? w.yz : w.xz;
	if (is(3.0) && hash(floor(g / 96.0 + 0.01)) < 0.55) return c;
	if (is(1.0)) return vec3(0.30 + 0.60 * abs(dot(n, normalize(vec3(0.35, 0.55, 0.8))))) * (0.35 + 0.65 * far) * (0.75 + l);
	if (is(2.0)) return S(fract(g / 110.0)) * (0.6 + 1.6 * sqrt(l));
	float q = mod(floor(g.x / 16.0) + floor(g.y / 16.0), 2.0);
	return (q < 0.5 ? vec3(1.0, 0.0, 0.95) : vec3(0.015)) * (0.28 + 1.5 * sqrt(l)) * (0.4 + 0.6 * far);)" },

{ "artifacts", R"(
	float f = floor(t * 9.0), k = p.y;
	if (is(0.0)) {
		// Bad memory: whole tiles are wrong, in rows, and mostly stay where they are
		vec3 c = S(uv); vec2 px = floor(uv * res), b = floor(px / 16.0), q = px - b * 16.0;
		float row = floor(b.y / 2.0), slow = floor(t * 1.7), h = hash(b * 1.3 + slow);
		if (hash(vec2(row, slow)) < 0.05 + 0.40 * k && noise(vec2(b.x * 0.13 + row * 7.0, row + slow * 3.0)) > 0.78 - 0.30 * k) {
			if (h < 0.3) return mod(floor(q.x / 2.0) + floor(q.y / 2.0), 2.0) < 0.5 ? hue(hash(vec2(row, 3.0))) : c;
			if (h < 0.7) return S((px + 16.0 * floor(vec2(hash(b), hash(b + 3.0)) * 24.0 - 12.0)) / res).brg;
			if (h < 0.85) return vec3(hash(floor(px / 2.0) + f), hash(floor(px / 2.0) + f + 5.0), hash(floor(px / 2.0) + f + 9.0));
			return mod(q.y, 4.0) < 2.0 ? vec3(c.g, 0.0, c.r) : c;
		}
		if (hash(floor(px / 2.0) + mod(f, 97.0)) < 0.0004 + 0.005 * k * k) return hue(hash(px + f));
		return c;
	}
	if (is(1.0)) {
		float x = floor(uv.x * 160.0); float m = noise(vec2(x * 0.13, 2.0)) * 0.6 + hash(vec2(x, 1.0)) * 0.4;
		uv.y += m * k * 0.9 * (1.0 - uv.y * 0.3);
		vec3 c = S(uv); return uv.y > 0.999 ? vec3(c.r, 0.0, c.b) : c;
	}
	vec3 c = S(uv);
	for (int i = 0; i < 7; i++) {
		float s = float(i), q = floor(t * (2.0 + s * 0.7));
		if (hash(vec2(s, q + 40.0)) > 0.25 + k) continue;
		vec2 o = vec2(hash(vec2(s, q)), hash(vec2(s + 9.0, q))), d = uv - o;
		float r = hash(vec2(s + 5.0, q)) * 6.283; d = rot(r) * (d * vec2(a, 1.0));
		if (d.x > 0.0 && abs(d.y) < d.x * 0.16) c = S(o + vec2(d.y, d.x) * 0.06) * (0.6 + hash(vec2(s, 3.0)));
	}
	return c;)" },

// Textures that went wrong. All of them know where a pixel is in the world.

// A smaller picture on the whole screen, softly enlarged like a monitor does it
{ "lowres", R"(
	vec2 g = floor(res / p.x), q = uv * g - 0.5, i = floor(q), f = q - i;
	vec3 c = vec3(0.0);
	for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) {
		vec2 o = vec2(x, y), u = (i + o + 0.5) / g, s = 0.25 / g;
		float w = mix(1.0 - f.x, f.x, o.x) * mix(1.0 - f.y, f.y, o.y);
		c += w * 0.25 * (S(u + s) + S(u - s) + S(u + vec2(s.x, -s.y)) + S(u + vec2(-s.x, s.y)));
	}
	return c;)" },

// The upper part of the picture is newer than the lower one
{ "tearing", R"(
	float o = p.y;
	if (is(0.0)) return S(uv + vec2(uv.y < fract(t * 0.23 + 0.3) ? o : 0.0, 0.0));
	float part = floor(uv.y * 5.0 + 0.6 * sin(t * 1.9) + 0.5 * sin(t * 3.1));
	return S(uv + vec2(o * (part * 0.55 + hash(vec2(part, floor(t * 30.0)))), 0.0));)" },

// What is wrong with a monitor stays in its place, no matter where one looks
{ "monitor", R"(
	float k = p.y, one = max(1.0, floor(res.y / 900.0));
	vec2 px = floor(uv * res);
	vec3 c = S(uv);
	if (is(0.0)) {
		for (int i = 0; i < 14; i++) {
			float n = float(i); if (k * 15.0 < n) break;
			float x = floor(hash(vec2(n * 0.37, 3.0)) * res.x);
			if (n > 6.0) x = floor((0.62 + 0.03 * hash(vec2(n, 8.0))) * res.x);
			if (abs(px.x - x) < one * 0.5 + (n == 3.0 ? one : 0.0)) {
				float h = hash(vec2(n, 5.0));
				vec3 l = h < 0.3 ? vec3(1.0, 0.0, 0.9) : h < 0.6 ? vec3(0.0, 1.0, 0.25) : h < 0.8 ? vec3(0.95) : vec3(0.0, 0.7, 1.0);
				if (hash(vec2(n, floor(t * 7.0))) > 0.06) c = mix(c, l, 0.9);
			}
		}
		return c;
	}
	if (is(1.0)) {
		// One of the two lamps gives up: that side is dark, and it flickers in pink
		float tired = smoothstep(0.1, 0.9, k), blink = step(0.45, noise(vec2(t * 13.0, 1.0))) * step(noise(vec2(t * 0.9, 7.0)), 0.35 + 0.5 * tired);
		float side = smoothstep(0.75, 0.15, uv.y + 0.08 * sin(uv.x * 3.0));
		c *= mix(vec3(1.0), vec3(1.0, 0.80, 0.84) * (0.92 - 0.72 * side), tired * (1.0 - 0.75 * blink));
		return c + vec3(0.020, 0.013, 0.016) * tired * (1.0 - side);
	}
	if (is(2.0)) {
		vec2 o = vec2(0.30 + 0.45 * hash(vec2(1.0)), 0.40 + 0.35 * hash(vec2(2.0))), d = (uv - o) * vec2(a, 1.0);
		float r = length(d), turn = atan(d.y, d.x), wide = 0.025 + 0.13 * k;
		// The columns through the crack are gone
		float col = hash(vec2(floor(px.x / one), 4.0));
		if (abs(d.x) < wide * 1.3 && col < 0.16 + 0.3 * k) c = mix(c, col < 0.08 ? vec3(0.9, 1.0, 0.9) : col < 0.18 ? vec3(0.8, 0.0, 0.9) : vec3(0.0), 0.85);
		// The liquid runs out, black with a violet edge
		float ink = r - wide * (0.75 + 0.5 * noise(vec2(turn * 2.5, 3.0)) + 0.18 * noise(vec2(turn * 9.0, 8.0)));
		c = mix(c, vec3(0.05, 0.0, 0.10), smoothstep(0.020, 0.0, ink) * 0.85);
		c = mix(c, vec3(0.004), smoothstep(0.004, -0.004, ink));
		for (int i = 0; i < 11; i++) {
			float n = float(i), at = n * 0.571 + 0.5 * hash(vec2(n, 6.0)), reach = 0.12 + 0.5 * hash(vec2(n, 9.0));
			vec2 way = vec2(cos(at), sin(at));
			float along_ = dot(d, way), off = abs(dot(d, vec2(-way.y, way.x)) + 0.010 * (noise(vec2(along_ * 22.0, n)) - 0.5) * 2.0);
			if (along_ > 0.0 && along_ < reach) {
				float l = 1.0 - smoothstep(0.0006, 0.0022, off);
				c = mix(c, c * 0.5 + vec3(0.30, 0.32, 0.34), l * (1.0 - along_ / reach) * 0.8);
			}
		}
		return c;
	}
	if (is(3.0)) {
		for (int i = 0; i < 30; i++) {
			float n = float(i); if (k * 31.0 < n) break;
			vec2 at = floor(vec2(hash(vec2(n, 1.0)), hash(vec2(n, 2.0))) * res);
			if (all(lessThan(abs(px - at), vec2(one * 0.5 + (hash(vec2(n, 7.0)) < 0.2 ? one : 0.0))))) {
				float h = hash(vec2(n, 3.0));
				return h < 0.4 ? vec3(0.0) : h < 0.6 ? vec3(1.0, 0.0, 0.0) : h < 0.8 ? vec3(0.0, 1.0, 0.0) : h < 0.9 ? vec3(0.1, 0.2, 1.0) : vec3(1.0);
			}
		}
		return c;
	}
	// A loose cable inside: for moments the rows are read in the wrong place
	float bad = step(0.62 - 0.22 * k, noise(vec2(t * 2.3, 5.0))) * step(0.35, noise(vec2(t * 17.0, 2.0)));
	if (bad < 0.5) return c;
	float q = floor(t * 14.0), y = fract(uv.y + 0.37 * hash(vec2(q, 1.0)));
	float band = floor(y * 9.0 + 3.0 * hash(vec2(q, 2.0)));
	c = S(vec2(uv.x + (hash(vec2(band, q)) - 0.5) * 0.09, y));
	if (hash(vec2(band, q + 3.0)) < 0.25) c = vec3(c.g, c.b, c.r) * 1.3;
	if (hash(vec2(floor(uv.y * res.y / one), q)) < 0.07) c = vec3(0.9);
	return c;)" },

{ "slip", R"(
	vec3 c = S(uv); float d = D(uv);
	vec3 w = W(uv), n = N(w), s, r; along(n, s, r);
	if (d < 11.0 || d > 5000.0) return c;
	vec2 g = vec2(dot(w, s), dot(w, r));
	if (is(0.0)) {
		float col = floor(g.x / 12.0), run = p.y * (0.25 + 0.75 * hash(vec2(col, 3.0)));
		return T(w, n, w + r * mod(run, 150.0) * smoothstep(0.0, 0.2, hash(vec2(col, 9.0))), c) * 0.97;
	}
	if (is(1.0)) return T(w, n, w + s * sin(g.y * 0.07 + t * 1.7) * 9.0 + r * cos(g.x * 0.06 + t * 1.3) * 9.0, c);
	vec2 b = floor(g / 56.0), f = g / 56.0 - b - 0.5;
	float q = floor(hash(b) * 4.0);
	f = q < 1.0 ? f : q < 2.0 ? vec2(-f.y, f.x) : q < 3.0 ? -f : vec2(f.y, -f.x);
	vec2 to = (b + f + 0.5) * 56.0 - g;
	return T(w, n, w + s * to.x + r * to.y, c);)" },

{ "lowtex", R"(
	vec3 c = S(uv); float d = D(uv);
	vec3 w = W(uv), n = N(w), s, r; along(n, s, r);
	if (d < 11.0 || d > 5000.0) return c;
	vec2 g = vec2(dot(w, s), dot(w, r)), to = (floor(g / p.y) + 0.5) * p.y - g;
	return floor(T(w, n, w + s * to.x + r * to.y, c) * 24.0 + 0.5) / 24.0;)" },

{ "devgrid", R"(
	vec3 c = S(uv); float d = D(uv);
	vec3 w = W(uv), n = N(w), s, r; along(n, s, r);
	if (d < 11.0) return c;
	vec2 g = vec2(dot(w, s), dot(w, r)), a16 = abs(fract(g / 16.0 + 0.5) - 0.5) * 16.0, a64 = abs(fract(g / 64.0 + 0.5) - 0.5) * 64.0;
	float wide = 0.35 + d * 0.0022, thin = (1.0 - smoothstep(wide, wide * 2.0, min(a16.x, a16.y))) * (1.0 - smoothstep(250.0, 700.0, d)), thick = 1.0 - smoothstep(wide * 1.6, wide * 3.0, min(a64.x, a64.y));
	float l = 0.30 + 1.35 * sqrt(lum(c)), check = mod(floor(g.x / 64.0) + floor(g.y / 64.0), 2.0);
	vec3 base = is(0.0) ? mix(vec3(0.85, 0.42, 0.06), vec3(0.95, 0.52, 0.10), check) : is(1.0) ? mix(vec3(0.30), vec3(0.40), check) : hue(fract(g.x / 512.0)) * (0.35 + 0.65 * fract(g.y / 256.0));
	return mix(base, is(1.0) ? vec3(0.75) : vec3(1.0), thin * 0.35 + thick * 0.8) * l * (0.8 + 0.2 * abs(n.z));)" },

{ "zfight", R"(
	vec3 c = S(uv); float d = D(uv);
	vec3 w = W(uv), n = N(w), s, r; along(n, s, r);
	if (d < 11.0 || d > 5000.0) return c;
	vec2 g = vec2(dot(w, s), dot(w, r));
	if (is(0.0) && noise(floor(g / 80.0) + 4.0) < 0.5) return c;
	vec3 e = w - C();
	float f = fract(dot(e, vec3(0.071, 0.053, 0.097)) * (1.0 + 260.0 / d) + floor(t * 11.0) * 0.31 + noise(g * 0.05) * 1.3);
	if (f < 0.5) return c;
	vec2 b = mod(floor(g / 8.0), vec2(4.0, 2.0));
	return (abs(b.x - b.y * 2.0) < 0.5 ? vec3(0.10, 0.08, 0.07) : vec3(0.42, 0.20, 0.15)) * (0.25 + 1.5 * sqrt(lum(c)));)" },

{ "mirrorhall", R"(
	vec3 c = S(uv); float d = D(uv);
	vec3 w = W(uv), n = N(w), s, r; along(n, s, r);
	if (d < 11.0) return c;
	bool gone = is(0.0) ? d > 330.0 : is(1.0) ? abs(n.z) > 0.7 : hash(floor(vec2(dot(w, s), dot(w, r)) / 96.0 + 0.01)) < 0.45;
	return gone ? P(uv) : c;)" },

{ "palette", R"(
	vec3 c = S(uv);
	if (is(1.0)) return c.brg * vec3(1.1, 1.0, 1.2);
	if (is(2.0)) return 0.5 - 0.5 * cos(sqrt(c) * vec3(11.0, 13.0, 15.0));
	vec3 b = floor(sqrt(c) * 5.99);
	return hue(hash(vec2(b.x * 7.0 + b.y, b.z + 2.0))) * (0.15 + 0.85 * lum(b) / 5.0) * (0.7 + 0.6 * hash(b.yz + b.x));)" },

// Things in the world

{ "flood", R"(
	vec3 e = C(), w = W(uv), c = S(uv); float d = D(uv), z = p.y;
	vec3 deep = is(0.0) ? vec3(0.03, 0.10, 0.12) : is(1.0) ? vec3(0.16, 0.005, 0.005) : vec3(0.10, 0.26, 0.02);
	vec3 clear = is(0.0) ? vec3(0.55, 0.85, 0.90) : is(1.0) ? vec3(0.75, 0.12, 0.10) : vec3(0.55, 0.95, 0.25);
	if (d < 11.0 && e.z > z) return c;
	if (e.z > z && w.z >= z) return c;
	float ambient = 0.85 + 0.9 * sqrt(lum(c)); // Has to be seen in the dark, too
	if (e.z <= z) {
		vec2 o = vec2(sin(uv.y * 22.0 + t * 2.1), cos(uv.x * 18.0 + t * 1.7)) * 0.004;
		float len = w.z > z ? length(w - e) * (z - e.z) / max(w.z - e.z, 0.1) : length(w - e);
		return mix(S(uv + o) * clear, deep * 1.4 * ambient, 1.0 - exp(-len * 0.0045));
	}
	vec3 top = e + (w - e) * (e.z - z) / max(e.z - w.z, 0.01);
	float len = length(w - top), far = length(top - e), slope = (e.z - z) / max(far, 1.0);
	float near_calm = 1.0 / (1.0 + far * 0.004);
	vec2 g = top.xy * 0.045;
	vec2 wave = vec2(noise(g + t * 0.55) + noise(g * 2.3 - t * 0.8) * 0.5, noise(g + 31.0 - t * 0.5) + noise(g * 2.1 + t * 0.7) * 0.5) - 0.75;
	vec3 below = S(uv + wave * 0.022 * near_calm * min(len * 0.1, 1.0)) * clear;
	vec3 col = mix(below, deep * ambient, 1.0 - exp(-len * 0.022));
	float shine = pow(1.0 - clamp(slope, 0.0, 1.0), 4.0);
	vec2 back = U(vec3(top.xy + wave * 14.0, 2.0 * z - min(w.z, z) + 60.0));
	vec3 seen = inside(back) ? S(back) : vec3(lum(c));
	col = mix(col, seen * (clear * 0.5 + 0.5), clamp(0.06 + shine * 0.6, 0.0, 0.6));
	col += clear * pow(max(wave.x + wave.y + 0.12, 0.0), 3.0) * 0.9 * ambient * near_calm;
	// Where there is no light to mirror, it glints a bit by itself. It looked like fog there.
	float dark = 1.0 - smoothstep(0.02, 0.22, lum(c)), glint = smoothstep(0.52, 0.80, noise(g * 1.6 + wave * 1.5 + t * 0.3));
	col += clear * dark * (0.05 + 0.26 * glint * sqrt(near_calm));
	return mix(mix(c, clear * 0.8, 0.45), col, smoothstep(0.0, 2.5, len));)" },

{ "zone", R"(
	vec3 c = S(uv), e = C(), w = W(uv); float d = D(uv);
	vec3 glow = vec3(0.55, 0.25, 1.0);
	float r = length(w.xy - p.xy), outer = step(p.z, r) * step(11.0, d);
	c = mix(c, lum(c) * glow * 1.3 + glow * 0.09, outer * 0.75);
	c += glow * exp(-abs(r - p.z) / 7.0) * 0.8 * step(11.0, d);
	// The wall itself: where the line of sight goes through it
	vec3 v = w - e; vec2 o = e.xy - p.xy;
	float q = dot(v.xy, v.xy), b = dot(o, v.xy), h = b * b - q * (dot(o, o) - p.z * p.z);
	if (h > 0.0 && q > 0.01) {
		h = sqrt(h);
		for (int i = 0; i < 2; i++) {
			float k = (-b + (i == 0 ? -h : h)) / q;
			if (k <= 0.0 || k >= 1.0) continue;
			vec3 x = e + v * k; float turn = atan(x.y - p.y, x.x - p.x);
			float net = step(0.93, fract(x.z / 24.0 + t * 0.25)) + step(0.96, fract(turn * floor(p.z / 24.0) * 0.32));
			c += glow * (0.05 + 0.22 * net + 0.12 * noise(vec2(turn * 9.0, x.z * 0.05 - t)));
		}
	}
	return c;)" },

{ "tiles", R"(
	vec3 c = S(uv), w = W(uv), n = N(w); float d = D(uv);
	if (d < 11.0 || n.z < 0.7 && n.z > -0.7 || w.z > C().z - 8.0) return c;
	vec2 g = w.xy / 48.0, b = floor(g), f = abs(g - b - 0.5);
	float m = mod(b.x * 3.0 + b.y * 5.0 + p.y, 7.0), k = 1.0 - smoothstep(0.44, 0.48, max(f.x, f.y)), l = 0.45 + 1.0 * sqrt(lum(c)); // Red has to be red in the dark, too
	vec3 col = m < 1.5 ? vec3(1.0, 0.08, 0.05) * (0.8 + 0.2 * sin(t * 5.0)) : m > 5.5 && p.x > 1.5 ? vec3(0.1, 0.95, 0.25) : vec3(0.0);
	return col.r + col.g < 0.1 ? mix(c * 0.55, c, k) : mix(c, col * l, k * 0.7);)" },

{ "overgrown", R"(
	vec3 c = S(uv), w = W(uv), n = N(w), s, r; along(n, s, r); float d = D(uv);
	if (d < 11.0 || d > 5000.0) return c;
	vec2 g = vec2(dot(w, s), dot(w, r));
	float up = abs(n.z) > 0.7 ? (w.z < C().z ? 1.0 : 0.12) : 0.42, l = sqrt(lum(c)), big = fbm(g * 0.02), small = noise(g * 0.55) * 0.6 + noise(g * 1.3) * 0.4;
	float much = p.y;
	if (is(0.0)) {
		float k = smoothstep(0.0, 0.16, big * 0.8 + small * 0.2 - 1.0 + much * (0.38 + 0.42 * up));
		return mix(c, mix(vec3(0.07, 0.13, 0.03), vec3(0.24, 0.36, 0.09), small) * (0.35 + 1.7 * l), k);
	}
	if (is(1.0)) {
		float k = up > 0.9 ? smoothstep(0.0, 0.3, much * 1.5 - big) : smoothstep(0.62, 0.8, big) * much * 0.6;
		return mix(c, vec3(0.86, 0.92, 1.0) * (0.22 + 0.95 * l + 0.10 * small), k * 0.94);
	}
	if (is(2.0)) {
		float k = smoothstep(0.0, 0.25, big * 0.7 + small * 0.3 - 0.95 + much * 0.65);
		return mix(c, mix(vec3(0.20, 0.07, 0.03), vec3(0.62, 0.28, 0.09), small) * (0.3 + 1.6 * l), k * 0.92);
	}
	float shine = pow(0.5 + 0.5 * sin(dot(w - C(), vec3(0.03, 0.02, 0.04)) + small * 2.5), 6.0), k = smoothstep(0.0, 0.05, much * 1.3 - big);
	return mix(c, vec3(1.0, 0.72, 0.18) * (0.10 + 1.5 * l * l + 0.6 * l) + shine * vec3(0.35, 0.27, 0.12) * l * 2.0, k);)" },

{ "groundfog", R"(
	vec3 c = S(uv), e = C(), w = W(uv); float z = p.y, d = D(uv);
	if (d < 11.0) return c;
	float all = length(w - e), part = 0.0, fall = e.z - w.z;
	if (e.z > z) part = w.z < z ? all * (z - w.z) / max(fall, 0.01) : 0.0;
	else part = w.z < z ? all : all * (z - e.z) / max(-fall, 0.01);
	vec3 enter = e.z > z && w.z < z ? e + (w - e) * (e.z - z) / max(fall, 0.01) : w;
	float thick = 0.35 + 1.3 * fbm(enter.xy * 0.013 + vec2(t * 0.09, t * 0.05));
	vec3 col = (is(0.0) ? vec3(0.62, 0.68, 0.74) : vec3(0.50, 0.60, 0.46)) * (0.22 + 0.7 * sqrt(lum(c)) * exp(-part * 0.01));
	return mix(c, col, 1.0 - exp(-min(part, 900.0) * 0.017 * thick * p.z));)" },

{ "blueprint", R"(
	vec3 c = S(uv), e = C(), w = W(uv), n = N(w), s, r; along(n, s, r); float d = D(uv);
	if (d < 11.0) return c;
	float far = length(w - e), wild = noise((w.xy + w.z) * 0.03) * 50.0, side = (far + wild - p.y) * (is(1.0) ? -1.0 : 1.0);
	if (side < 0.0) return c;
	vec2 g = vec2(dot(w, s), dot(w, r)), q = abs(fract(g / 32.0 + 0.5) - 0.5) * 32.0;
	float line = (1.0 - smoothstep(0.3 + d * 0.0015, 0.8 + d * 0.004, min(q.x, q.y))) * (1.0 - smoothstep(300.0, 1200.0, d)), ink = clamp(edge(uv, 1.3) * 5.0, 0.0, 1.0);
	return vec3(0.03, 0.14, 0.42) * (0.7 + 0.5 * abs(n.x + n.z * 0.5)) + vec3(0.25, 0.42, 0.62) * line * 0.5 + vec3(0.85, 0.95, 1.0) * ink * 0.85 + vec3(0.6, 0.85, 1.0) * exp(-side * 0.09);)" },

{ "light", R"(
	vec3 c = S(uv); float d = D(uv);
	c = pow(c, vec3(misc.x));
	c = mix(vec3(lum(c)), c, misc.y);

	// Lamps of the map. What glows on its own is left alone.
	vec3 base = c;
	c *= misc.z < 1.0 ? mix(max(misc.z, 0.035), 1.0, smoothstep(0.35, 0.9, lum(c))) : misc.z;

	// The color of a surface is guessed from what it looks like now.
	if (lights > 0) {
		vec3 q = vec3(((uv * 2.0 - 1.0) + view.zw) * view.xy * d, -d);
		vec3 n = normalize(cross(dFdx(q), dFdy(q)) + vec3(0.0, 0.0, 1e-6));
		vec3 ray = normalize(q), glow = vec3(0.0), lit = vec3(0.0); float dark = 1.0, len = length(q);
		for (int i = 0; i < 24; i++) {
			if (i >= lights) break;
			vec3 l = lpos[i].xyz - q; float m = length(l), k = max(1.0 - m / lpos[i].w, 0.0);
			k = k * k * (0.15 + 0.85 * max(dot(n, l / max(m, 0.1)), 0.0));
			if (lcol[i].w > 0.5) { dark *= 1.0 - 0.96 * smoothstep(0.0, 0.35, max(1.0 - m / lpos[i].w, 0.0)); continue; }
			lit += lcol[i].rgb * k;
			float along = dot(lpos[i].xyz, ray), off = length(lpos[i].xyz - ray * along), size = clamp(lpos[i].w * 0.022, 1.2, 5.0);
			if (along > 34.0 && along < len + 1.5) glow += lcol[i].rgb * exp(-off * off / (size * size)) * 0.55;
		}
		c = c * max(dark, 0.15) + (1.0 - exp(-(pow(base, vec3(0.55)) * 3.6 + 0.03) * lit)) + glow;
	}

	c = c * mul + add * (0.25 + lum(c));
	if (spot.z > 0.0) { float r = length((uv - spot.xy) * vec2(a, 1.0)); c *= mix(1.0, 1.0 - spot.w, smoothstep(spot.z * 0.55, spot.z, r)); }
	if (dist.x > 0.0) c = mix(c, fogc, smoothstep(dist.x * 0.05, dist.x, d) * (0.94 + 0.06 * noise(uv * 4.0 + t * 0.2)));
	if (dist.y > 0.0 && d > 11.0) { float w = (dist.y - d) / dist.z; c += ringc * (w > 0.0 ? exp(-w * 1.6) : exp(w * 12.0)) * (0.35 + edge(uv, 1.0) * 10.0 + lum(c)); }
	return c;)" },
};
