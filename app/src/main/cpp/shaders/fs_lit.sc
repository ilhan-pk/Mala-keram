$input v_normal, v_color0, v_worldpos

#include <bgfx_shader.sh>

uniform vec4 u_sunDir;    // xyz: direction towards the sun (normalised)
uniform vec4 u_sunColor;  // rgb: sun light colour
uniform vec4 u_ambient;   // rgb: sky ambient colour
uniform vec4 u_fogColor;  // rgb: fog colour (sRGB), w: fog density
uniform vec4 u_camPos;    // xyz: camera position
uniform vec4 u_params;    // x: time in seconds, y: terrain detail strength

vec3 aces(vec3 x)
{
    x *= 0.9;
    return x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14);
}

void main()
{
    vec3 n  = normalize(v_normal);
    vec3 sd = normalize(u_sunDir.xyz);
    vec3 toCam = u_camPos.xyz - v_worldpos;
    float dist = length(toCam);
    vec3 v = toCam / max(dist, 0.001);

    // vertex alpha < 1 marks water: animated ripple normal + strong glint
    float isWater = step(v_color0.a, 0.99);
    vec3 ripple = vec3(
        sin(v_worldpos.x * 0.9 + u_params.x * 1.4) + sin(v_worldpos.z * 1.7 - u_params.x * 1.1),
        0.0,
        sin(v_worldpos.z * 0.8 + u_params.x * 1.2) + sin(v_worldpos.x * 1.9 + u_params.x * 0.9));
    n = normalize(n + ripple * 0.035 * isWater);

    // colours are authored in sRGB, light in linear space, output back to sRGB
    vec3 albedo = v_color0.rgb * v_color0.rgb;


    float ndl  = max(dot(n, sd), 0.0);
    float hemi = n.y * 0.5 + 0.5;
    vec3 amb   = u_ambient.rgb * u_ambient.rgb * mix(0.55, 1.0, hemi);
    vec3 sun   = u_sunColor.rgb * ndl;

    vec3 h = normalize(sd + v);
    float spec = pow(max(dot(n, h), 0.0), mix(28.0, 180.0, isWater)) * mix(0.10, 1.6, isWater) * step(0.001, ndl);

    vec3 lit = albedo * (amb + sun) + u_sunColor.rgb * spec;

    // water: fresnel blend of sky reflection, stronger at grazing angles; more opaque when seen edge-on
    float fres = pow(1.0 - max(dot(n, v), 0.0), 4.0);
    vec3 skyLin = u_ambient.rgb * u_ambient.rgb;
    lit = mix(lit, skyLin * 1.15, fres * 0.75 * isWater);
    float outAlpha = mix(v_color0.a, min(1.0, v_color0.a + fres * 0.5), isWater);

    // cheap rim light so silhouettes read against the fog
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0) * 0.06;
    lit += u_ambient.rgb * rim;

    // exp2 fog
    float f = dist * u_fogColor.w;
    float fog = 1.0 - exp(-f * f);
    // sun-facing haze: fog warms up towards the sun
    float sunAmt = pow(max(dot(-v, sd), 0.0), 6.0);
    vec3 fogLin = u_fogColor.rgb * u_fogColor.rgb + u_sunColor.rgb * 0.22 * sunAmt;
    vec3 col = mix(lit, fogLin, clamp(fog, 0.0, 1.0));

    // ACES filmic tonemap, then linear -> sRGB
    col = aces(col);
    col = sqrt(clamp(col, 0.0, 1.0));

    gl_FragColor = vec4(col, isWater > 0.5 ? outAlpha : v_color0.a);
}
