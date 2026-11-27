[TOP]<!#ifdef XMAT_TRANSLUCENT
layout (location = 0, index = 0) out vec4 outFragColor;
layout (location = 0, index = 1) out vec4 outFragTrans;     // (the translucent blend: dst x outFragTrans + outFragColor, Output_PBR.glsl)
#else
layout (location = 0) out  vec4 outFragColor;
#endif
!> [BOT]<!#ifdef XMAT_MASKED
if ($input[1]_prop[0] < XMAT_ALPHA_CUTOFF) discard;
#endif
#ifdef XMAT_TRANSLUCENT
outFragColor = vec4($input[0] * $input[1]_prop[0], $input[1]_prop[0]);
outFragTrans = vec4(vec3(1.0 - $input[1]_prop[0]), 1.0);
#else
outFragColor = vec4($input[0],$input[1]_prop[0]);
#endif
!>