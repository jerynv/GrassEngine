// Adapted from Cloud Lab's volume integrator. See Third Party Notices.md.
#ifndef GRASS_VALLEY_CLOUD_TRACE_INCLUDED
#define GRASS_VALLEY_CLOUD_TRACE_INCLUDED
#include "ValleyClouds.hlsl"

float CloudDetail()
{
    return Kind() == 3 ? .132 : Kind() == 2 ? .55 : Kind() == 4 ? .305 : 1;
}

// Backtrace one moving parcel. The same map transports its density, shadow
// and ambient visibility so the sunlit wall moves with the thermal.
float3 AdvectCloud(float3 p, float height, float wall)
{
    float seconds = _CloudCenter.w, t = seconds * .018;
    float3 q = p;
    float drift = Blanket() ? t * 1.6 : sin(t) * .84;
    q.x -= _CloudFlow.x * drift * (.1 + height * height);
    float spin = _CloudFlow.z * (Kind() == 6 ? .74 : .23) * sin(t * .86) * (.4 + .7 * height);
    if (Kind() == 6) spin += .074 * sin(seconds * .007 + p.y * .25);
    float s, c;
    sincos(spin, s, c);
    q.xz = q.xz * c + float2(q.z, -q.x) * s;
    float4 w = CloudNoise(q * .126 + seconds * float3(-.0011, -.00053, .00034));
    float phase = .54 * q.x + .75 * q.z;
    float billow = sin(t * 1.27 + phase) - sin(phase);
    float layer = Kind() == 3 ? .33 : Kind() == 4 ? -.52 : 1;
    q.y -= layer * _CloudFlow.y * (.22 * sin(t * 1.67) * (.5 + w.r) + .142 * billow) * smoothstep(.05, .52, height);
    q += CloudDetail() * (.174 + .21 * _CloudFlow.z * sin(.68 * t)) * (w.rgb - .5);
    q.x += .09 * sin(.017 * seconds + .8 * p.y);
    if (Blanket()) q.y += .34 * sin(q.x * .43 + q.z * .13 + seconds * .002);
    return lerp(q, p, smoothstep(.396, .499, wall));
}

// Each filtered tap is bounded by the extrema of the baked tile. The three
// ranges, including rounding, are [-.110, .102], [-.044, .045] and
// [-.030, .027]. Stop once the remaining taps cannot change CloudDensity.
float CloudEdge(float3 p, float d, bool fine)
{
    float3 scroll = _CloudCenter.w * float3(-.0031, -.0018, .00048);
    if (Kind() == 2)
    {
        p.y -= .24 * sin(.75 * p.x + .48 * p.z + _CloudOffset.z * 4) + .13 * p.x - .019 * p.x * p.x;
        p *= float3(.082, 1.73, .62);
    }
    float4 a = CloudNoise(p * 1.48 + scroll);
    float wear = _CloudFlow.w * CloudDetail();
    float ripple = .207 * Cell(a) + .101 * (a.r - .5);
    float mid = d + wear * ripple;
    if (mid <= -.018 - wear * (fine ? .072 : .045)) return -.018;
    if (mid >= .181 + wear * (fine ? .074 : .044)) return .181;
    float4 b = CloudNoise(p * 3.84 + .047 * (a.brg - .5) + scroll * 1.72);
    ripple += .096 * Cell(b);
    if (fine)
    {
        mid = d + wear * ripple;
        if (mid <= -.018 - wear * .027) return -.018;
        if (mid >= .181 + wear * .030) return .181;
        float4 c = CloudNoise(p * 9.5 + .052 * (b.rab - .5) + scroll * 2.96);
        ripple += .052 * Cell(c) + .029 * (c.r - .5);
    }
    return d + _CloudFlow.w * ripple * CloudDetail();
}

float CloudPhase(float mu, float g)
{
    float d = 1 + g * g - 2 * g * mu;
    return (1 - g * g) / (d * sqrt(d));
}

float3 CloudScatter(float3 p, float3 uv, float k, float mu, float phase)
{
    float3 sun = _CloudSun.xyz;
    float3 dir = sun / _CloudSpan.xyz;
    float d = FieldAt(uv + .035 * dir, 0).r - .5;
    float wear = _CloudFlow.w * CloudDetail();
    if (d > -.018 - .147 * wear && d < .181 + .154 * wear) d = CloudEdge(p + .035 * sun, d, false);
    float k2 = FieldAt(uv + .128 * dir, 0).g;
    float4 cache = LightAt(uv + .205 * dir, 0);
    // Resolve the first 205 m against eroded edges. The remaining optical
    // depth comes from the light cone and needs a single lookup.
    float tau = (.014 * k + .063 * CloudDensity(d) + .128 * k2) * _CloudSun.w +
        (1 / max(.022, cache.r) - 1) / .24;
    float4 aperture = LightAt(uv, 0);
    float h = saturate((p.y + .22) / (_CloudSpan.w * 2.2));
    float beam = phase * exp(-tau);
    float multiple = (.406 + .103 * mu) * exp(-.32 * tau) +
                     (.221 + .02 * mu) * exp(-.094 * tau) + .068 * exp(-.034 * tau);
    float indirect = LightAt(uv, 2).b * .31 + LightAt(uv + float3(0, .042, 0), 3.6).b * .52;
    float3 sky = float3(.32, .52, .83);
    float3 bounce = float3(.13, .16, .23);
    float3 direct = _CloudColor.rgb;
    float3 fill = sky * (.038 + .095 * h + (.16 + .34 * h) * aperture.g) +
                  bounce * (.245 + .19 * (1 - h));
    float baseLight = Kind() == 4 ? 1.06 : Kind() == 6 ? .73 : .24;
    fill += aperture.a * baseLight * (bounce * .76 + direct * .041 + sky * .092);
    float shoulder = lerp(1, .49 * lerp(.42, 1, aperture.g) + .06, smoothstep(.03, .91, -mu));
    return (direct * beam + _CloudAir.w * (direct * (multiple + indirect) + fill)) * shoulder;
}

float2 CloudInterval(float3 eye, float3 rd)
{
    float3 r = lerp(-1, 1, step(0, rd)) / max(abs(rd), .000001);
    float3 box = _CloudSpan.xyz;
    if (Blanket()) box.xz = 140;
    float3 a = (CloudOrigin() - .5 * box - eye) * r;
    float3 b = (CloudOrigin() + .5 * box - eye) * r;
    float3 lo = min(a, b), hi = max(a, b);
    return float2(max(0, max(max(lo.x, lo.y), lo.z)), min(42, min(min(hi.x, hi.y), hi.z)));
}

float4 TraceFormation(float3 eye, float3 rd, float jitter)
{
    float2 bounds = CloudInterval(eye, rd);
    if (bounds.x >= bounds.y) return 0;
    float mu = dot(rd, _CloudSun.xyz);
    float phase = .22 + .335 * CloudPhase(mu, .64) + .043 * CloudPhase(mu, .89) + .13 * CloudPhase(mu, -.28);
    float t = bounds.x, transmittance = 1, distanceSum = 0;
    float3 sum = 0;
    float wear = _CloudFlow.w * CloudDetail();
    float skirt = .174 * wear + .018;
    [loop]
    for (int i = 0; i < 384; i++)
    {
        if (t >= bounds.y || transmittance < .004) break;
        float ds = _CloudColor.w * (1 + .04 * t);
        if (Blanket()) ds += max(0, t - 6) * .019;
        float3 p = eye + (t + jitter * ds) * rd;
        float3 uv = CloudUV(p);
        p = AdvectCloud(p, uv.y, CloudWall(uv));
        uv = CloudUV(p);
        float d = FieldAt(uv, 0).r - .5;
        if (d < -skirt)
        {
            // Probe a low mip of the expanded occupancy field before taking
            // a longer stride. The signed distance alone misses thin wisps.
            if (d < -.45 && FieldAt(uv, 2.5).b < .001)
                ds *= 4;
            t += ds;
            continue;
        }
        if (d < .181 + .184 * wear) d = CloudEdge(p, d, true);
        float k = CloudDensity(d);
        if (k > .0002)
        {
            float3 light = CloudScatter(p, uv, k, mu, phase);
            float weight = transmittance * (1 - exp(-k * _CloudSun.w * ds));
            distanceSum += weight * t;
            sum += weight * light;
            transmittance -= weight;
        }
        t += ds;
    }
    float n = 1 - transmittance;
    float distance = distanceSum / max(.0001, n);
    float visibility = exp(-.011 * distance);
    if (Blanket()) visibility *= 1 - smoothstep(7, 38, distance);
    float3 x = _CloudAir.z * sum / max(.0001, n);
    // Compress just the bright cloud tops in a linear project.
    float3 color = x * (1.32 * x + .159) / (x * (1.32 * x + .95) + .224);
    return float4(color, 1) * (n * visibility);
}

// Small patches have a shallower mixed layer than the main updraft. Give
// them a common condensation level, but independent sizes and lifetimes.
float CloudBankDensity(float3 p)
{
    float4 broad = CloudNoise(p * float3(.061, .012, .061));
    // The remaining two taps can raise the top by at most .87 km. Both
    // the view and sun density curves vanish below -.13.
    float top = 2.24 + (broad.r - .515) * 4.35;
    if (top + .87 <= p.y - .13) return -.13;
    float4 billow = CloudNoise(p * .152 + .055 * (broad.gbr - .5));
    float base = p.y - 2.16 + .21 * Cell(billow);
    top += 1.4 * Cell(billow);
    top += .54 * (billow.r - .47);
    if (top + .202 <= p.y - .13 || base <= -.13) return -.13;
    if (top - .192 >= p.y + .29 && base >= .29) return .29;
    float4 ragged = CloudNoise(p * .431 + .046 * (billow.rag - .5));
    return min(base, top + .45 * Cell(ragged) - p.y);
}

float4 CloudBank(float3 rd)
{
    if (Blanket() || Kind() == 4 || rd.y <= .065 || rd.y >= .59) return 0;
    float start = max(7, 1.92 / rd.y);
    float end = min(30, 4.6 / rd.y);
    if (end <= start) return 0;
    float stepLength = (end - start) / 48;
    float4 clouds = 0;
    float3 wind = _CloudCenter.w * float3(.0074, 0, .0015);
    [loop]
    for (int j = 0; j < 48; j++)
    {
        float t = start + (j + .5) * stepLength;
        float3 p = t * rd;
        float3 q = p - wind;
        float density = CloudBankDensity(q);
        if (density < -.025) continue;
        float k = smoothstep(-.025, .29, density);
        float cover = CloudBankDensity(q + .31 * _CloudSun.xyz);
        float lit = .56 * (1 - smoothstep(-.13, .23, cover)) + .44 * saturate(p.y - 2.17);
        float3 value = lerp(float3(.25, .32, .43), float3(1, .982, .952), lit);
        float weight = (1 - clouds.a) * (1 - exp(-k * 12 * stepLength));
        clouds += weight * float4(value, 1);
        if (clouds.a > .995) break;
    }
    return clouds * (.74 * smoothstep(.065, .21, rd.y) * (1 - smoothstep(.4, .59, rd.y)));
}

float4 TraceCloud(float3 eye, float3 rd, float jitter)
{
    float4 formation = TraceFormation(eye, rd, jitter);
    if (formation.a < .97) formation += (1 - formation.a) * CloudBank(rd);
    return formation;
}
#endif
