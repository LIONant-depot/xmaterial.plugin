[TOP]<!#ifdef XLION_LDR_OUTPUT
#define XLION_NO_SHADOW_MAP
#endif
#include "Cache/dependencies/xLIONRender/src/shaders/mb_standard_pbr.frag"
#include "Cache/dependencies/xLIONRender/src/shaders/mb_tone_mapper_lion.frag"
#include "Cache/dependencies/xLIONRender/src/shaders/mb_lineartogamma.frag"
#ifdef XMAT_TRANSLUCENT
// Thin glass (translucency_research_2026-11-27.md steps 2-3), blended dst x outFragTrans + outFragColor (dual source):
// the diffuse light by the opacity, the specular whole (a glass keeps its reflections); what is behind through (1 - opacity), tinted by
// the albedo's hue when the material is Tinted Glass (XMAT_TINTED; off: hair, labels, clear glass - their alpha is coverage)
layout (location = 0, index = 0) out vec4 outFragColor;
layout (location = 0, index = 1) out vec4 outFragTrans;
#ifdef XMAT_TINTED
#define XMAT_TINT_OF(Albedo, Peak) ((Peak) > 1e-4 ? (Albedo) / (Peak) : vec3(1.0))
#else
#define XMAT_TINT_OF(Albedo, Peak) vec3(1.0)
#endif
#else
layout (location = 0) out vec4 outFragColor;
#endif
!> [BOT]<!#ifdef XMAT_MASKED
if ($input[6]_prop[3] < XMAT_ALPHA_CUTOFF) discard;
#ifndef XLION_LDR_OUTPUT
if (UBOLight.LightParams.w > 0.5) { outFragColor = vec4(0.0); XLION_GPRE_OUT(); return; }
#endif
#endif
vec3 $var = PBRLighting($input[3], $input[0], $input[4]_prop[2], 0.04, $input[1]_prop[0], $input[2]_prop[1], $input[5]);
#ifdef XLION_LDR_OUTPUT
$var = linearToSrgb(ToneMapper_lion($var));
#endif
#if defined(XMAT_MASKED) || defined(XLION_TILE_PIXEL)
outFragColor = vec4($var, 1.0);
#elif defined(XMAT_TRANSLUCENT)
{
    const float A    = clamp($input[6]_prop[3], 0.0, 1.0);
    const vec3  Spec = min(g_SpecLit, $var) * clamp(A * 10.0, 0.0, 1.0);     // ponytail: under 10% opacity the surface fades out (a texture's empty texels: hair cards, labels); a real opacity/coverage split if clear glass under 0.1 shows up
    const float Peak = max(max($input[0].r, $input[0].g), $input[0].b);
    outFragColor = vec4(($var - Spec) * A + Spec, A);
    outFragTrans = vec4((1.0 - A) * XMAT_TINT_OF($input[0], Peak), 1.0);
}
#else
outFragColor = vec4($var, $input[6]_prop[3]);
#endif
!>