<!--
	Name:         gamemath.md
	Description:  gamemath's calls, one line each, to find the one a task needs (#52); drafted from the headers by the
	              local worker and read against them
	Version:      0.2.1
	Created:      17-12-2026
	Modified:     31-12-2026 (0.2.1: fix16_mat43_elimination_invert, #1254)
	              24-12-2026 (0.2.0: the 4-vector and the 4x4 matrix, #96)
	Author:       Sebastian Toyos
-->

# gamemath: the calls

From `janus/gamemath/*.h` under `<Janus>/sh2eb-elf/include/` (in libjanus: no `LIBRARIES` needed). This page finds
the call; **the header is the reference** for using it (its rounding, its range, its cost, and whether it uses the
divider, which an interrupt handler must not).

## Fixed-Point Type (fix16_t)

- `FIX16(x)` — constant literal from a double; argument evaluated multiple times, constants only.
- `fix16_low_mul(a, b)` — low 32 bits of 64-bit product via `dmuls.l` (MACL).
- `fix16_high_mul(a, b)` — high 32 bits of 64-bit product via `dmuls.l` (MACH).
- `fix16_mul(a, b)` — full fix16 multiply: 64-bit product, bits 16–47 kept (`xtrct`), rounded down.
- `fix16_int32_from(value)` — integer to fix16 (shift left 16).
- `fix16_int32_to(value)` — fix16 to integer (shift right 16, toward −∞).
- `fix16_round_int32_to(value)` — fix16 to nearest integer, half away from zero.
- `fix16_integral(value)` — integer part as raw bits (`& 0xFFFF0000`).
- `fix16_fractional(value)` — fractional part as raw bits (`& 0x0000FFFF`).
- `fix16_floor(value)` — round down to integer, as fix16.
- `fix16_ceil(value)` — round up to integer, as fix16.
- `fix16_overflow_add(a, b, *sum)` — add with overflow detection; `*sum` unchanged on overflow.
- `fix16_overflow_sub(a, b, *diff)` — subtract with overflow detection.
- `fix16_div(dividend, divisor)` — fixed-point divide via DIVU (signed 64/32). **Not from interrupt handlers** (#765). Overflow gives H'7FFFFFFF or H'80000000.
- `fix16_div_const(dividend, divisor)` — divide by a constant with products: no DIVU, so an interrupt handler may use it.
  Same word as `fix16_div` where the quotient fits; **wraps, doesn't saturate**, where it doesn't (`|divisor|` < 1.0). In C a
  `const` variable isn't a constant at `-O0`: use `FIX16(...)` or a `#define`.
- `fix16_lerp(a, b, t)` — linear interpolation.
- `fix16_lerp8(a, b, t)` — interpolation with 8-bit fraction (0–255).
- `fix16_sqrt(value)` — square root, floor of exact root; exact for every fix16 value since #301.
- `fix16_str(value, buffer, decimals)` — format as decimal string; returns length excluding NUL.

## Angles

- `RAD2ANGLE(d)` / `DEG2ANGLE(d)` — convert radians/degrees to `angle_t` (65536 = full turn, `int16_t`).
- `euler_t` — pitch, yaw, roll triplet of `angle_t`.
- `angle_deg_to(angle)` — angle to degrees as fix16 (`angle * 360`).
- `angle_rad_to(angle)` — angle to radians as fix16.
- `angle_int32_to(angle)` — angle to plain `int32_t`; values ≤ SHRT_MIN cast through `uint16_t`.

## Color Types

- `rgb1555_t` — 16-bit color union: 1 MSB + 5 bits each B, G, R.
- `rgb888_t` — 24-bit color union: 1 CC bit + 8 bits each B, G, R.
- `hsv_t` — HSV color union: 3 bytes (V, S, H), H wraps as angle.
- `RGB1555(_msb, _r, _g, _b)` / `RGB888(_cc, _r, _g, _b)` / `HSV(_h, _s, _v)` — construct values.
- `RGB888_RGB1555(_msb, _r, _g, _b)` — 888→1555, drops low 3 bits per channel.
- `RGB1555_RGB888(_msb, _r, _g, _b, _cc)` — 1555→888, each channel widened (`x<<3 | x>>2`).
- `rgb888_rgb1555_conv(color_888, *result)` — convert 888 to 1555.
- `rgb1555_rgb888_conv(color_1555, *result)` — convert 1555 to 888.
- `rgb888_hsv_conv(color_888, *result)` — convert 888 to HSV (hexcone model, rounded to nearest).

## 2D Vector (fix16_vec2_t)

- `FIX16_VEC2_INITIALIZER(x, y)` / `FIX16_VEC2(x, y)` — create/initialize.
- `fix16_vec2_zero(*result)` — set to zero.
- `fix16_vec2_dup(v0, *result)` — copy.
- `fix16_vec2_add(v0, v1, *result)` — component-wise sum.
- `fix16_vec2_sub(v1, v0, *result)` — component-wise difference (v1 − v0).
- `fix16_vec2_scale(scalar, *result)` — in-place scale via `fix16_mul`.
- `fix16_vec2_scaled(scalar, v0, *result)` — scale into separate result.
- `fix16_vec2_inline_dot(a, b)` — dot product via `mac.l` inline assembly.
- `fix16_vec2_length(v0)` — length for any fix16 vector; saturates at `INT32_MAX`.
- `fix16_vec2_sqr_length(v0)` — squared length; wraps past 181.0 (#302).
- `fix16_vec2_normalize(v0)` — unit vector in place, within 0.61 steps. **Uses DIVU, not from interrupts.**
- `fix16_vec2_normalized(v0, *result)` — unit vector into result. **Uses DIVU.**
- `fix16_vec2_normalize_table_newton2(v0)` — unit vector via Newton table, no DIVU; ~130 cycles vs 381.
- `fix16_vec2_normalized_table_newton2(v0, *result)` — same, into result.
- `fix16_vec2_dot(v0, v1)` — dot product.
- `fix16_vec2_str(v0, buffer, decimals)` — format "(x,y)"; returns length.

## 3D Vector (fix16_vec3_t)

- `FIX16_VEC3_INITIALIZER(x, y, z)` / `FIX16_VEC3(x, y, z)` — create/initialize.
- `fix16_vec3_zero(*result)` — set to zero.
- `fix16_vec3_set(x, y, z, *result)` — set components.
- `fix16_vec3_dup(v0, *result)` — copy.
- `fix16_vec3_add(v0, v1, *result)` — component-wise sum.
- `fix16_vec3_sub(v1, v0, *result)` — component-wise difference.
- `fix16_vec3_scale(scalar, *result)` — in-place scale.
- `fix16_vec3_scaled(scalar, v, *result)` — scale into result.
- `fix16_vec3_inline_dot(a, b)` — dot product via `mac.l` inline assembly.
- `fix16_vec3_length(v0)` — length for any fix16 vector, within ~1 step; saturates at `INT32_MAX`. No DIVU.
- `fix16_vec3_sqr_length(v0)` — squared length; wraps past 181.0 (#136).
- `fix16_vec3_normalize(v0)` — unit vector in place, within 0.63 steps. **Uses DIVU, not from interrupts.**
- `fix16_vec3_normalized(v0, *result)` — unit vector into result. **Uses DIVU.**
- `fix16_vec3_normalize_start(v0)` — first half: scales vector and starts DIVU; CPU can work meanwhile (#304).
- `fix16_vec3_normalize_end(v0)` — second half: finishes unit vector from the started DIVU.
- `fix16_vec3_normalize_table_newton2(v0)` — unit vector via Newton table, no DIVU; ~181 cycles vs 443.
- `fix16_vec3_normalized_table_newton2(v0, *result)` — same, into result.
- `fix16_vec3_dot(v0, v1)` — dot product.
- `fix16_vec3_cross(v0, v1, *result)` — cross product, exact 64-bit, rounded once, saturates past fix16. ~132 cycles.
- `fix16_vec3_cross_mag(v0, v1)` — |v0 × v1|², no root; saturates at `INT32_MAX`.
- `fix16_vec3_str(v0, buffer, decimals)` — format "(x,y,z)"; returns length.

## 4D Vector (fix16_vec4_t)

- `FIX16_VEC4(x, y, z, w)` — a vector from four constants (C only).
- `fix16_vec4_set(x, y, z, w, *result)` — set components.
- `fix16_vec4_add(v0, v1, *result)` / `fix16_vec4_sub(v1, v0, *result)` — component-wise sum; v1 − v0.
- `fix16_vec4_scaled(scalar, v, *result)` — scale; result may be v.
- `fix16_vec4_inline_dot(a, b)` / `fix16_vec4_dot(v0, v1)` — dot product, four `mac.l`, rounded down once; inline, or a call.
- `fix16_vec4_length(v0)` — length for any fix16 vector; saturates at `INT32_MAX`.
- `fix16_vec4_normalized(v0, *result)` — unit vector, within one step; result may be v0. **Uses DIVU, not from interrupts.**

## 3×3 Matrix (fix16_mat33_t)

- `fix16_mat33_zero(m0)` — set all elements to zero.
- `fix16_mat33_identity(m0)` — set to identity.
- `fix16_mat33_dup(m0, *result)` — copy.
- `fix16_mat33_transpose(m0, *result)` — transpose into result (must differ).
- `fix16_mat33_inplace_transpose(m0)` — transpose in place.
- `fix16_mat33_lookat(from, to, up, *result)` — view matrix from eye to target with up.
- `fix16_mat33_mul(m0, m1, *result)` — matrix multiply; result may be m0 or m1 (as m1 it costs a copy, 55 cycles more than over m0).
- `fix16_mat33_vec3_mul(m0, v, *result)` — transform vector by matrix.
- `fix16_vec3_mat33_mul(v, m0, *result)` — a vector as a row times a matrix: one row of fix16_mat33_mul's.
- `fix16_mat33_x_rotate(m0, angle, *result)` — rotate about X by angle (1024-step table).
- `fix16_mat33_x_sincos_rotate(m0, sin_value, cos_value, *result)` — rotate about X by given sine/cosine; may alias `m0`.
- `fix16_mat33_y_rotate(m0, angle, *result)` — rotate about Y.
- `fix16_mat33_y_sincos_rotate(m0, sin_value, cos_value, *result)` — rotate about Y by given sine/cosine.
- `fix16_mat33_z_rotate(m0, angle, *result)` — rotate about Z.
- `fix16_mat33_z_sincos_rotate(m0, sin_value, cos_value, *result)` — rotate about Z by given sine/cosine.
- `fix16_mat33_x_rotation_create(rx, *result)` — standalone X rotation matrix.
- `fix16_mat33_x_rotation_sincos_create(sin_value, cos_value, *result)` — from sine/cosine.
- `fix16_mat33_y_rotation_create(ry, *result)` — standalone Y rotation matrix.
- `fix16_mat33_y_rotation_sincos_create(sin_value, cos_value, *result)` — from sine/cosine.
- `fix16_mat33_z_rotation_create(rz, *result)` — standalone Z rotation matrix.
- `fix16_mat33_z_rotation_sincos_create(sin_value, cos_value, *result)` — from sine/cosine.
- `fix16_mat33_rotation_create(rx, ry, rz, *result)` — combined X·Y·Z rotation.
- `fix16_mat33_rotation_sincos_create(sin_x, cos_x, sin_y, cos_y, sin_z, cos_z, *result)` — from all six sines/cosines.
- `fix16_mat33_str(m0, buffer, decimals)` — format as three rows; returns length.

## 4×3 Matrix (fix16_mat43_t)

- `fix16_mat43_zero(m0)` — set to zero.
- `fix16_mat43_identity(m0)` — set to identity.
- `fix16_mat43_dup(m0, *result)` — copy.
- `fix16_mat43_invert(m0, *result)` — invert (assumes orthogonal rotation: transposes, negates translation).
- `fix16_mat43_inplace_invert(m0)` — invert in place.
- `fix16_mat43_lookat(from, to, up, *result)` — view matrix.
- `fix16_mat43_mul(m0, m1, *result)` — multiply: rotations composed, m1's translation transformed by m0; result may be m0 or m1 (as m1 it costs a copy, 71 cycles more than over m0).
- `fix16_mat43_pos3_mul(m0, v, *result)` — transform position (rotation + translation).
- `fix16_mat43_vec3_mul(m0, v, *result)` — transform direction (rotation only).
- `fix16_mat43_x_rotate(m0, angle, *result)` — rotate about X.
- `fix16_mat43_x_sincos_rotate(m0, sin_value, cos_value, *result)` — rotate about X by sine/cosine; translation unchanged.
- `fix16_mat43_y_rotate(m0, angle, *result)` — rotate about Y.
- `fix16_mat43_y_sincos_rotate(m0, sin_value, cos_value, *result)` — rotate about Y by sine/cosine.
- `fix16_mat43_z_rotate(m0, angle, *result)` — rotate about Z.
- `fix16_mat43_z_sincos_rotate(m0, sin_value, cos_value, *result)` — rotate about Z by sine/cosine.
- `fix16_mat43_x_rotation_set(rx, *result)` — standalone X rotation, no translation.
- `fix16_mat43_y_rotation_set(ry, *result)` — standalone Y rotation.
- `fix16_mat43_z_rotation_set(rz, *result)` — standalone Z rotation.
- `fix16_mat43_rotation_set(rx, ry, rz, *result)` — combined rotation.
- `fix16_mat43_str(m0, buffer, decimals)` — format rotation + translation; returns length.

## 4x4 Matrix (fix16_mat44_t)

A projection, or any matrix whose last row isn't 0 0 0 1; `fix16_mat43_t` is faster for the rest. Every result may be
an operand.

- `fix16_mat44_identity(*m0)` — identity.
- `fix16_mat44_mat43_from(m0, *result)` — a 4x3 matrix with 0 0 0 1 below.
- `fix16_mat44_transpose(m0, *result)` — transpose.
- `fix16_mat44_mul(m0, m1, *result)` — m0 × m1, each element rounded down once.
- `fix16_mat44_vec4_mul(m0, v, *result)` — matrix × 4-vector.
- `fix16_mat44_pos3_mul(m0, v, *result)` — matrix × point (w = 1.0), into a `fix16_vec4_t` with its w.

## Matrix Stack & In-Place Transforms (fix16_mat43_stack_t)

- `fix16_mat43_stack_init(stack, matrices, depth)` — initialize stack at level 0 with unit matrix.
- `fix16_mat43_stack_level_init(stack, matrices, depth, level)` — initialize at given level; returns false if level ≥ depth.
- `fix16_mat43_stack_top(stack)` — pointer to current matrix.
- `fix16_mat43_stack_push(stack)` — push copy of current matrix; returns false at top.
- `fix16_mat43_stack_identity_push(stack)` — push unit matrix; returns false at top.
- `fix16_mat43_stack_pop(stack)` — pop one level down; returns false at level 0.
- `fix16_mat43_inplace_mul(m0, m1)` — m0 = m0 × m1; m1 may be m0.
- `fix16_mat43_inplace_translate(m0, v)` — m0 = m0 × (move by v); translation becomes rotated v + old translation.
- `fix16_mat43_inplace_scale(m0, v)` — m0 = m0 × (scale by v); each rotation column scaled.
- `fix16_mat43_inplace_x_sincos_rotate(m0, sin_value, cos_value)` — turn about X in place.
- `fix16_mat43_inplace_y_sincos_rotate(m0, sin_value, cos_value)` — turn about Y in place.
- `fix16_mat43_inplace_z_sincos_rotate(m0, sin_value, cos_value)` — turn about Z in place.

## Matrix Affine & Layout (fix16_mat43_affine.h)

- `fix16_mat43_layout_t` — `FIX16_MAT43_LAYOUT_ROWS` (default) or `FIX16_MAT43_LAYOUT_COLUMNS` (transpose).
- `fix16_mat43_sum_rule_t` — `FIX16_MAT43_SUM_EXACT` (one 64-bit sum) or `FIX16_MAT43_SUM_PRODUCTS_16_16` (each product floored separately).
- `fix16_mat43_words_load(result, words, layout)` — load 12 words into matrix in given layout.
- `fix16_mat43_words_store(m0, words, layout)` — store matrix's 12 words in given layout.
- `fix16_mat43_inplace_axis_sincos_rotate(m0, axis, sin_value, cos_value, rule)` — Rodrigues' rotation about arbitrary axis; unit axis gives rotation, longer axis scales.
- `fix16_mat43_cofactor_invert(m0, result, rule)` — inverse by cofactors/determinant; handles any non-singular rotation (scale, shear). Returns false if determinant is 0.
- `fix16_mat43_elimination_invert(m0, result, elimination)` — inverse by pivoted elimination, no determinant: for scales the cofactors can't take (under 1/8 or past 32). Returns false on a pivot of 0 (result then written, no inverse).
- `fix16_mat43_inplace_lookat_sincos(m0, from, to, sin_value, cos_value)` — view from `from` toward `to` with roll. Returns false when direction has no x/z part or L ≥ 32768.0.

## Plane (fix16_plane_t)

- `FIX16_PLANE_INITIALIZER(nx, ny, nz, dx, dy, dz)` — initialize from six values.
- `fix16_plane_str(plane, buffer, decimals)` — format normal and d vector; returns length.

## Quaternion (fix16_quat_t)

- `FIX16_QUAT_INITIALIZER(x, y, z, w)` — initialize from four values.
- `fix16_quat_euler(rx, ry, rz, *result)` — from Euler angles (1024-step table).
- `fix16_quat_euler_sincos(sin_x, cos_x, sin_y, cos_y, sin_z, cos_z, *result)` — from sines/cosines of half angles; order YZX.
- `fix16_quat_axis_angle(axis, angle, *result)` — from axis-angle (1024-step table).
- `fix16_quat_axis_sincos(axis, sin_value, cos_value, *result)` — from axis and sine/cosine of half angle.
- `fix16_quat_conjugate(q0, *result)` — negate vector part.
- `fix16_quat_mul(q0, q1, *result)` — Hamilton product.
- `fix16_quat_vec3_mul(q0, v0, *result)` — rotate vector by quaternion (q v q*).
- `fix16_quat_str(q0, buffer, decimals)` — format "<x,y,z,w>"; returns length.

## Trigonometry (fix16_trig.h)

- `fix16_sin(angle)` — sine from 1024-step table (angle's top 10 bits).
- `fix16_cos(angle)` — cosine from same table.
- `fix16_tan(angle)` — sine / cosine via DIVU. **Not from interrupt handlers.**
- `fix16_sincos(angle, *sin, *cos)` — both at once from the table.
- `fix16_sin_fine(angle)`, `fix16_cos_fine(angle)`, `fix16_sincos_fine(angle, *sin, *cos)` — the same table's nearest
  entry turned by what is left of the angle, within 1.96/65536 (the three above: 396); inline, 34 to 44 cycles the pair
  against 14 to 23 of `fix16_sincos` and 36 to 57 of `fix16_sincos_trunc`. **For a slow turn** take this one.
- `fix16_atan2(y, x)` — angle of point (x, y), within 0.8 of `angle_t` unit. **Uses DIVU.**

## Trigonometry — Truncated Tables (fix16_trig_trunc.h)

- `FIX16_TAN_TRUNC_POLE` — tangent at quarter-turn poles: `0x7FFFFFFF`.
- `fix16_sin_trunc(angle)` — `trunc(sin(2πa/65536) × 65536)`, all 65536 steps.
- `fix16_cos_trunc(angle)` — same for cosine.
- `fix16_sincos_trunc(angle, *sin, *cos)` — both; ~113.5 cycles vs 64.8 for `fix16_sincos`.
- `fix16_sincos_trunc_step(angle, step_shift, *sin, *cos)` — at step below (lowest bits cleared).
- `fix16_tan_trunc(angle)` — truncated tangent; `FIX16_TAN_TRUNC_POLE` at 16384/49152. ~67.6 cycles.
- `fix16_tan_trunc_step4(angle)` — tangent at step of 4 below, from 16 KB table. ~65.3 cycles.
- `fix16_angle_table_nearest_get(table, step_shift, angle)` — read caller's table at nearest step.

## Screen Plane (fix16_screen_plane.h)

- `fix16_screen_ramp_t` — depth ramp: `start`, `line` step, `dot` step (all fix16).
- `fix16_screen_plane_muldiv(n, a, s)` — `n × a / s` rounded to nearest, for n ≤ s < 2^43, a < 2^26.
- `fix16_screen_plane_high_mul(a, b)` — high word of a product of two words.
- `fix16_screen_plane_abs(value)` — magnitude as unsigned; −2^31 gives 2^31.
- `fix16_screen_plane_ramp_calc(ramp, plane, width, height, span)` — depth ramp over screen; width/height 2–2048, span ≤ 1023.
- `fix16_screen_plane_mirror_z(m)` — negate matrix's z column (times diag(1,1,−1)).

## 3D Math (math3d.h)

- `lookat_t` — eye, target, up, and output basis vectors (right, up, forward).
- `xform_t` — transformed point: `screen_point` (int16_vec2_t) and `depth_value` (fix16_t).
- `math3d_lookat(lookat)` — build look-at basis vectors.
- `math3d_view_distance_calc(screen_width, fov_angle)` — distance = (w/2)/tan(fov/2); fov clamped 20–120°.
- `MATH3D_VIEW_DISTANCE_MAX` — `0x7FFFFFFF`, returned when quotient overflows.
- `math3d_view_distance_tan_calc(screen_width, tan_half)` — distance from caller's tangent; no angle clamp.
- `math3d_view_distance_fov_calc(screen_width, fov_angle, step_shift)` — distance at nearest step; uses `fix16_tan_trunc_step4`'s 16 KB table.
- `math3d_point_perspective_xform(view_matrix, view_distance, point, *result)` — perspective projection. **Uses DIVU.**
- `math3d_view_point_project(view_distance, view_point, *result)` — project a point already in view space. **Uses DIVU.**
- `math3d_point_orthographic_xform(view_matrix, ortho_size, point, *result)` — orthographic projection.

## Integer Vectors

- `int16_vec2_t` — 2-vector of `int16_t`.
- `INT16_VEC2_INITIALIZER(x, y)` / `INT16_VEC2(x, y)` — create.
- `int16_vec2_zero(*result)` / `int16_vec2_dup(v0, *result)` / `int16_vec2_add(v0, v1, *result)` / `int16_vec2_sub(v1, v0, *result)` — basic ops.
- `int16_vec2_scale(scalar, v0, *result)` / `int16_vec2_scaled(scalar, *in_out)` — scale by `int8_t`.
- `int16_vec2_str(v0, buffer)` — format "(x,y)".
- `int32_vec2_t` — 2-vector of `int32_t`.
- `INT32_VEC2_INITIALIZER(x, y)` / `INT32_VEC2(x, y)` — create.
- `int32_vec2_zero(*result)` / `int32_vec2_dup(v0, *result)` / `int32_vec2_add(v0, v1, *result)` / `int32_vec2_sub(v1, v0, *result)` — basic ops.
- `int32_vec2_scale(scalar, v0, *result)` / `int32_vec2_scaled(scalar, *in_out)` — scale by `int8_t`.
- `int32_vec2_str(v0, buffer)` — format "(x,y)".
- `int8_vec2_t` / `int8_vec3_t` — 2- and 3-component `int8_t` vectors with initializer macros.
- `uint8_vec2_t` / `uint8_vec3_t` — unsigned counterparts.
- `uint16_vec2_t` — 2-vector of `uint16_t`; scale by `uint8_t`.
- `uint16_vec2_str(v0, buffer)` — format "(x,y)".

## Utility (uint32.h, uint64.h, defs.h, lcg.h)

- `M_PI`, `M_PI_2`, `M_PI_4`, `M_1_PI`, `M_2_PI`, `M_2_SQRTPI`, `M_SQRT2`, `M_SQRT1_2` — float constants.
- `min(a, b)` / `max(a, b)` — type-dispatched via `_Generic` (C) or templates (C++).
- `sign(x)` — −1 when negative, 1 otherwise.
- `clamp(x, y, z)` — restrict to [y, z].
- `abs(a)` — magnitude, type-dispatched.
- `uint32_log2(value)` — base-2 log by binary search; 0 for 0.
- `uint32_loop_log2(value)` — the same as `uint32_log2`, libyaul's other name for it.
- `uint32_pow2_round_next(value)` — next power of two ≥ value.
- `uint32_pow2_round(value, pow)` — round up to multiple of 2^pow.
- `uint64_sqrt(value)` — integer square root, floor(sqrt(v)), 0 to 2^32−1.
- `lcg_t` — LCG state with `state`, `multiplier`, `increment`.
- `LCG_ISO_C_MULTIPLIER` / `LCG_ISO_C_INCREMENT` — C standard rand constants.
- `lcg_step(lcg)` — one step: S' = S × multiplier + increment (mod 2^32).
- `lcg_steps(lcg, count)` — multiple steps.
- `lcg_high_round(state)` — upper 16 bits rounded: `(S + 0x8000) >> 16`.
- `lcg_unit_round(state)` — the same with the carry kept: a 16.16 value from 0 to 1.0, both ends in.
- `lcg_unit_next(lcg)` — `lcg_unit_round` of the state, then one step.
- `lcg_next(lcg)` — read rounded upper half, then step.
