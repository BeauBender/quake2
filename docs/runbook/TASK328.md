# TASK328: every struct the host and the shaders share has its size asserted on both sides

Card: TASK328 (#1217), from notes AR-11 and AR-12 of the architecture review of 2026-12-11. A shader
struct that mirrors a host struct is written twice. If one copy changes alone, the kernel reads the wrong
words and nothing says so. `docs/runbook/TASK288.md` describes the first version of the check.

## The rule

`tests/check-metal-struct-copies.sh` finds the pairs by name. A struct `X` in a `.metal` file, or in a header a
shader reaches, is paired with each struct named `X`, `X_t`, or either with `rmb_` in place of `rm_`, in the headers, `.c`
and `.m` files under every directory of `src/` that holds a shader: `src/client/refresh/metal` (`ref_metal`) and
`src/client/refresh/gl1/metal` (the OpenGL shim). A pair needs `static_assert(sizeof(X) == N` in the shader's file and
`_Static_assert(sizeof(X_t) == N` in one of the host's, with `N` a number and the same on both sides. A pair that
differs on purpose is named in the check's `EXCEPT` list with its reason; an entry that matches no pair is refused,
and so is a paired host struct whose name a second file defines. The two compilers check that each `N` is true.

A directory with a shader and no pair is refused (`no struct pair found`). So a third Metal directory is read as soon as
it has a `.metal` file, and if its host code is somewhere else the check fails until it is told where to look. A path
with white space under `src/` is refused too.

## The pairs

Measured before the assertions went in: the sizes and the offset of every field, the host's from a compiled
`sizeof`/`offsetof` print, the shader's from the values `xcrun metal -S -emit-llvm` stores for the same
expressions. No pair was wrong. `rm_rts_lo` is measured by its new assertion alone.

| Shader struct | In | Host struct | Bytes | Found |
| --- | --- | --- | --- | --- |
| `rm_rt_lerp_u` | `rm_rt.metal` | `rmb_rt_lerp_u` | 64 | by name |
| `rm_rtdir_view` | `rm_rtdir.metal` | `rm_rtdir_view_t` | 192 | by name |
| `rm_rtdir_light` | `rm_rtdir.metal` | `rm_rtdir_light_t` | 48 | by name |
| `rm_rtdir_dlight` | `rm_rtdir.metal` | `rm_rtdir_dlight_t` | 32 | by name |
| `rm_rtao_view` | `rm_rtao.metal` | `rm_rtao_view_t` | 128 | by name |
| `rm_rts_light` | `rm_rtshadow.metal` | `rm_rts_light_t` | 32 | by name |
| `rm_rts_view` | `rm_rtshadow.metal` | `rm_rts_view_t` | 128 | by name |
| `rm_rts_lo` | `common/rm_rts_stages.h` | `rmb_rts_lo_t` | 16 | by name |
| `rm_rtsun_view` | `rm_rtsun.metal` | `rm_rtsun_view_t` | 144 | by name |
| `rm_rtw_view` | `rm_rtwater.metal` | `rm_rtw_view_t` | 288 | by name |
| `rm_rtw_lo` | `rm_rtwater.metal` | `rmb_rtw_lo_t` | 16 | by name |
| `rm_rtm_params` | `rm_rtmodel.metal` | `rm_rtm_params_t` | 80 | by name |
| `rm_wvert` | `rm_shaders.metal`, `rm_gbuf.metal` | `rm_wvert_t` | 48 | by name |
| `rm_avert` | `rm_shaders.metal`, `rm_gbuf.metal` | `rm_avert_t` | 48 | by name |
| `rm_gb_avx` | `rm_gbuf.metal` | `rm_gb_avx_t` | 32 | by name |
| `rm_uniforms3d` | `rm_shaders.metal`, `rm_gbuf.metal` | `rmb_uniforms3d_t` | 80 | by name |
| `rm_uniforms_lm` | `rm_gbuf.metal` | `rmb_uniforms_lm_t` | 20 | by name |
| `rm_uniforms_lm` | `rm_shaders.metal` | `rmb_uniforms_lm_t` | 16 of 20 | `EXCEPT`: it stops before `flat`, whose offset the host asserts as 16 |
| `mgl_vertex` | `gl1/metal/shaders.metal` | `mgl_vertex_t` | 64 | by name |
| `mgl_uniforms` | `gl1/metal/shaders.metal` | `mgl_uniforms_t` | 96 | by name |
| `rm_vertex2d` | `rm_shaders.metal` | `rmb_vert2d_t` | 48 | a row of `ASSERTS` |
| `rm_uniforms_mv` | `rm_gbuf.metal` | `rm_gb_uniforms_t` | 208 | a row of `ASSERTS` |
| `rm_uniforms_resolve` | `rm_gbuf.metal`, `rm_rtshadow.metal` | `rm_gb_resolve_t` | 16 | a row of `ASSERTS` |
| `rm_rtw_light` | `rm_rtwater.metal` | `rm_rts_light_t` | 32 | a row of `ASSERTS` |
| `rm_rtp_dirview` | `rm_rtptemporal.metal` | `rm_rtdir_view_t` | 96 of 192 | three offsets in `ASSERTS` (TASK288) |

`mtl_rtt_view_t`, `mtl_rtd_view_t` and `mtl_rtd_rview_t` have one definition that both compilers read, so they are no
pair.

## Includes

A quoted `#include` that resolves to nothing is refused in a `.metal` file and in every header a shader reaches. It
used to be dropped, and the structs behind it with it. Lines under `#ifndef __METAL_VERSION__`, under `#if 0` and in
the `#else` of `#ifdef __METAL_VERSION__` are not read, because no shader compiles them. `header/local.h` and
`header/rm_md5.h` include files from outside the renderer's directory. No shader reaches those two headers, so the
rule does not look at them; neither is named in the check.

## To add a struct

1. Give the shader's struct the host's name without `_t`.
2. Put `static_assert(sizeof(X) == N, "X_t's N bytes");` under it, and the host's `_Static_assert` in the file that
   binds it.
3. If the names must differ, add a row for each side to `ASSERTS`.

## What the check does not see

- Two fields of one size swapped on one side: the size stays. Since FIX582 `tests/check-metal-struct-fields.sh` sees it
  ([FIX582](FIX582.md)). All field orders agreed when they were measured. No
  offset was added for this, apart from `flat`'s: to cover the twelve scalars of `rm_rtw_view` alone would take 24
  assertions.
- A new pair whose names differ in another way, until it has its rows in `ASSERTS`. It is passed over if its directory
  has another pair.
- A host struct outside its shader's directory. It is passed over if that directory already has a pair.
- A struct defined inside another struct.
- An `#include` that follows a block comment on its own line.
- An `#elif` between `#ifdef __METAL_VERSION__` and its `#else`: the lines after the `#else` are read, though no shader
  compiles them, so an `#include` there that resolves to nothing is refused.
- A struct the host fills as plain numbers or as an unnamed struct: `rm_uniforms2d`, `rm_params2d`, `rm_uniforms_blit`,
  `rm_uniforms_show`, `rm_rtdir_geom`, `rm_rtw_geom` and `rm_rts_mapn`. There is no host type to assert.
- `rm_rtw_texs`, the argument buffer: the encoder that writes it is made from the shader's own function.

## The bundle identifiers and versions

`make macos-app` refuses an empty or blank `MACOS_BUNDLE_ID`, and the iOS mode an empty or blank `IOS_BUNDLE_ID` or
`IOS_MIN`, as `MACOS_MIN` has been since FIX356. An empty one gave an Info.plist with an empty value. The cases are in
`tests/check-macos-app.sh` and `tests/check-ios.sh`. As with `MACOS_MIN`, an empty `MACOS_BUNDLE_ID` in the
environment stops every `make` on macOS except the iOS ones, not only `macos-app`.

## The renderer is unchanged

`make ref_metal` before and after the assertions gave the same bytes: the 68 objects, the 22 compiled shader units
(125 functions), `ref_metal.metallib` and `ref_metal.dylib`. The release build holds no line numbers, so there is no
difference to explain.

The same holds for the shim, `make WITH_METAL_SHIM=yes ref_gl1`: the 35 objects, the shader unit,
`ref_gl1.metallib` and `ref_gl1.dylib` are the same bytes.
