#pragma once
static const char kShader[] = R"(
cbuffer C : register(b0) {
    float4 A, B, D;         // plane: clip = A + B*qx + D*qy
    float4 rect;            // centre xy, half size xy (plane px)
    float4 uvx;             // uv = t * xy + zw, t in 0..1 across the rect
    float4 col;             // rgb, opacity
    float4 prm;             // radius, pad, mode, p3
    float4 scr;             // white (scRGB of SDR white), W, H, p4 (desktop: saved taskbar opacity)
    float4 clip;            // if its half size is not 0: nothing is drawn outside this rounded rect (centre xy, half size xy, plane px)
    float4 clr;             // its radius; how much is gone at the top of the screen, down to where (px), and from where on it is whole
    float4 work;            // desktop work area in UV coordinates
};
Texture2D tex : register(t0);
Texture2D saved : register(t1);
SamplerState smp : register(s0);
struct V { float4 pos : SV_Position; float2 l : L; float2 uv : UV; };

V vs(uint id : SV_VertexID) {
    float2 s = float2(id & 1, id >> 1) * 2 - 1;
    V o; float2 l = s * (rect.zw + prm.y), q = rect.xy + l;
    o.pos = A + B * q.x + D * q.y;
    o.l = l; o.uv = (l / rect.zw * .5 + .5) * uvx.xy + uvx.zw;
    return o;
}
V vsFull(uint id : SV_VertexID) {
    float2 t = float2((id << 1) & 2, id & 2);
    V o; o.pos = float4(t * float2(2, -2) + float2(-1, 1), 0, 1); o.l = o.pos.xy; o.uv = t; return o;
}
float sdf(float2 l, float2 h, float r) { float2 d = abs(l) - h + r; return length(max(d, 0)) + min(max(d.x, d.y), 0) - r; }

bool taskbar(float2 uv) { return scr.w > 0 && (any(uv < work.xy) || any(uv > work.zw)); }
float4 taps(Texture2D source, float2 uv, float2 dx, float2 dy, float k) {
    return .25 * (source.SampleBias(smp, uv + dx * .125 + dy * .375, -k) + source.SampleBias(smp, uv - dx * .125 - dy * .375, -k)
                + source.SampleBias(smp, uv + dx * .375 - dy * .125, -k) + source.SampleBias(smp, uv - dx * .375 + dy * .125, -k));
}

// Minified content: 4 rotated-grid taps one mip sharper than plain trilinear. The spread goes to
// zero as the picture approaches 1:1, so nothing changes in sharpness when it lands.
float4 fetch(float2 uv, bool blendTaskbar = false) {
    float2 sz; tex.GetDimensions(sz.x, sz.y);
    float2 dx = ddx(uv), dy = ddy(uv);
    float f = max(length(dx * sz), length(dy * sz)), k = saturate((f - 1) * 3);
    dx *= k; dy *= k;
    float4 c = taps(tex, uv, dx, dy, k);
    if (blendTaskbar && taskbar(uv)) c = lerp(c, taps(saved, uv, dx, dy, k), scr.w);
    return c;
}
float hash(float2 p) { return frac(52.9829189 * frac(dot(p, float2(.06711056, .00583715)))); }

float4 ps(V i) : SV_Target {
    int mode = (int)prm.z;
    float d = sdf(i.l, rect.zw, prm.x), w = max(fwidth(d), 1e-4), cov = saturate(.5 - d / w), in_ = 1, a = col.a;
    if (clr.y > 0) a *= 1 - clr.y * (1 - smoothstep(clr.z, clr.w, i.pos.y));
    if (clip.z > 0) { float dc = sdf(i.l + rect.xy - clip.xy, clip.zw, clr.x); in_ = saturate(.5 - dc / max(fwidth(dc), 1e-4)); cov *= in_; }
    if (mode == 0) {            // captured picture, already in output units; p3 = highlight 0..1
        if (any(i.uv < 0) || any(i.uv > 1)) { float2 o = max(-i.uv, i.uv - 1); if (max(o.x, o.y) > max(fwidth(i.uv.x), fwidth(i.uv.y))) discard; }
        float3 c = max(fetch(saturate(i.uv), true).rgb, -1e3) * col.rgb;
        c += prm.w * scr.x * .06;
        return float4(c, 1) * (cov * a);
    }
    if (mode == 1) {            // opaque UI texture (0..1), scaled to SDR white
        float3 c = fetch(saturate(i.uv)).rgb * scr.x * col.rgb + prm.w * scr.x * .035;
        return float4(c, 1) * (cov * a);
    }
    if (mode == 2) {            // soft shadow, p3 = blur
        float s = saturate(.5 - d / (2 * prm.w)); s = s * s * (3 - 2 * s);
        return float4(0, 0, 0, s * a);
    }
    if (mode == 3) {            // ring just outside the rect, p3 = width
        float e = saturate(.5 - (d - prm.w) / w) * saturate(.5 + d / w);
        return float4(col.rgb * scr.x, 1) * (e * a * in_);
    }
    if (mode == 4) {            // text mask
        float m = tex.SampleBias(smp, i.uv, -.5).a;
        return float4(col.rgb * scr.x, 1) * (m * a);
    }
    if (mode == 10) return float4(tex.Load(int3(i.pos.xy, 0)).rgb, 1) * a;   // taskbar snapshot at native resolution
    if (mode == 6) {            // mouse pointer, one texel per pixel, straight alpha
        float4 c = tex.SampleLevel(smp, i.uv, 0);
        return float4(c.rgb * scr.x, 1) * (c.a * a);
    }
    if (mode == 7) {            // darkened from the top edge, less and less over p3 px; p4 = how much there, evenly to the eye (hence the power)
        float s = 1 - saturate((i.l.y + rect.w) / prm.w);
        return float4(0, 0, 0, (1 - pow(1 - scr.w * a * s * s, 2.2)) * cov);
    }
    if (mode == 8) {            // UI texture with transparency (an icon), scaled to SDR white
        float4 c = tex.SampleBias(smp, i.uv, -.5);
        return float4(c.rgb * scr.x, c.a) * a;
    }
    if (mode == 9) {            // text mask that fades out over the last p3 px before the right edge
        float m = tex.SampleBias(smp, i.uv, -.5).a * saturate((rect.z - i.l.x) / max(prm.w, 1e-3));
        return float4(col.rgb * scr.x, 1) * (m * a);
    }
    return float4(col.rgb * scr.x, 1) * (cov * a);
}
// The identity frame: one texel per pixel, no filtering at all.
float4 psExact(V i) : SV_Target {
    float3 c = tex.Load(int3(i.pos.xy, 0)).rgb;
    if (prm.x > 0) c = c <= .04045 ? c / 12.92 : pow((c + .055) / 1.055, 2.4);   // tests only (force_format = 16)
    return float4(c, 1);
}

)"
IF_RECORDING("float4 psRec(V i) : SV_Target { return float4(saturate(tex.Load(int3(i.pos.xy, 0)).rgb / scr.x), 1); }\n")   // any desktop format to ordinary 8 bits, SDR white = 1
R"(float4 psBlur(V i) : SV_Target {   // uvx.xy = step, prm.x = source mip
    float3 c = 0; float n = 0;
    [loop] for (int k = -6; k <= 6; ++k) { float g = exp(-k * k / 14.0); c += g * min(tex.SampleLevel(smp, saturate(i.uv + uvx.xy * k), prm.x).rgb, scr.x); n += g; }
    return float4(c / n, 1);
}
float4 psCopy(V i) : SV_Target {   // part of a picture, at mip prm.x: uvx as in vs, col = gain and opacity
    float2 uv = i.uv * uvx.xy + uvx.zw;
    float3 c = tex.SampleLevel(smp, uv, prm.x).rgb;
    if (taskbar(uv)) c = lerp(c, saved.SampleLevel(smp, uv, prm.x).rgb, scr.w);
    return float4(c * col.rgb, 1) * col.a;
}
float4 psTurn(V i) : SV_Target {   // the picture of a monitor that stands on its side, or on its head, comes as the panel has it. prm.x: DXGI_MODE_ROTATION
    int2 p = i.pos.xy, s; tex.GetDimensions(s.x, s.y); int r = (int)prm.x;
    return tex.Load(int3(r == 2 ? int2(p.y, s.y - 1 - p.x) : r == 3 ? s - 1 - p : int2(s.x - 1 - p.y, p.x), 0));
}
float4 psBack(V i) : SV_Target {   // cubic B-spline upsample of the blurred desktop, dimmed
    float2 sz; tex.GetDimensions(sz.x, sz.y);
    float2 p = i.uv * sz - .5, f = frac(p); p = floor(p);
    float2 w0 = (1 - f) * (1 - f) * (1 - f) / 6, w1 = (4 - 6 * f * f + 3 * f * f * f) / 6, w3 = f * f * f / 6, w2 = 1 - w0 - w1 - w3;
    float2 g0 = w0 + w1, g1 = w2 + w3, h0 = (p - .5 + w1 / g0) / sz, h1 = (p + 1.5 + w3 / g1) / sz;
    float3 c = (tex.SampleLevel(smp, float2(h0.x, h0.y), 0).rgb * g0.x + tex.SampleLevel(smp, float2(h1.x, h0.y), 0).rgb * g1.x) * g0.y
             + (tex.SampleLevel(smp, float2(h0.x, h1.y), 0).rgb * g0.x + tex.SampleLevel(smp, float2(h1.x, h1.y), 0).rgb * g1.x) * g1.y;
    float l = dot(c, float3(.2126, .7152, .0722)); c = lerp(l.xxx, c, 1.15);
    float2 v = i.uv - .5; c = max(c, 0) * col.a * (1 - .55 * dot(v, v) * 2);
    c += .004 * scr.x + (hash(i.pos.xy) - .5) * (.0012 * scr.x);
    return float4(max(c, 0), 1);
}
)";
