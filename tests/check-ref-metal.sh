#!/bin/sh
# Invariant: the native Metal renderer ref_metal (src/client/refresh/metal/,
# docs/plans/ref-metal-native.md section 10) keeps its pure-C contracts,
# speaks no OpenGL, and, where the toolchain is there, still builds.
#
# (a) Always, on every OS: tests/metal/rm_host_test.c is compiled with the
#     system compiler against rm_pure.c and common/ (the arithmetic a
#     shader and the host share), with ASAN and UBSAN when the
#     compiler has them, and run. No SDL, no Metal, no game data. The
#     world's cases (N4) also link files/surf.c with src/common/shared/
#     shared.c (what ref_metal takes from them unchanged) and
#     tests/metal/rm_host_ref.c (OpenGL's viewport, texture units and points, kept to compare with); the
#     model checks (N7) link files/models.c, the shared MD2 and SP2 loader.
#     tests/metal/rm_lightload_test.c, a map's light data from the file to
#     the light maps, the light under an entity and the exposure fit
#     (rm_model.c whole, with rm_light.c, rm_lightmap.c, rm_pure.c,
#     rm_rtdir.c, rm_rtshadow.c, rm_rt.c, common/mtl_matrix.c,
#     common/mtl_ring.c, the shared files/models.c, files/pvs.c and
#     files/surf.c, and shared.c; FIX473, FIX477), is compiled and run the
#     same way, and once for each of five reads with the room behind the
#     light data 3 bytes short, which the address sanitizer must refuse.
#     tests/metal/rm_rt_test.c, the pure part of the ray tracing (rm_rt.c,
#     RT1, TASK53), is compiled and run the same way, with rm_pure.c, and
#     so is tests/metal/rm_md5_test.c, the MD5 models (rm_md5.c as it
#     ships, TASK270: the raster and the ray-traced scene draw one set of
#     positions, or both the MD2), with eight text pins of their callers,
#     tests/metal/rm_gbuf_test.c, the pure part of the G-buffer
#     tests/unit/test_rm_screens.c, the rule of a screen's glass (TASK449), built alone with a small runner
#     tests/unit/test_rm_displays.c, the larger picture of a screen's display (TASK452), built alone the same way
#     and so are test_rm_screenlight.c and test_rm_screenlightscene.c beside it, the light it gives (TASK455),
#     tests/metal/rm_rtbody_test.c, the rule of the player's own body (TASK448: common/mtl_rtbody_math.h,
#     header/rm_rtbody.h and rm_rt.c's instances), with a mutant of each of the three and the lines that use them,
#     tests/metal/rm_rtglass_test.c, the rule of a monitor's glass as a mirror (TASK450: common/mtl_rtdir_math.h's
#     and common/mtl_gbuf_math.h's glass), with mutants of the two and the lines that use them,
#     (rm_gbuf.c and common/mtl_gbuf_math.h, RT2, TASK54),
#     tests/metal/rm_rtshadow_test.c, the pure part of the dynamic-light
#     shadows (rm_rtshadow.c and common/mtl_rts_math.h, RT3, TASK55),
#     tests/metal/rm_rtao_test.c, the pure part of the ambient occlusion
#     (rm_rtao.c and common/mtl_rtao_math.h, RT5, TASK57),
#     tests/metal/rm_rttemporal_test.c, the temporal accumulation's rule,
#     blend and resets (rm_rttemporal.c and common/mtl_rtt_math.h, RT7,
#     TASK59), with mutants of both files it must fail and a pin of the
#     AO kernel's call to the rule with two mutants (the reset dropped, a
#     material compared with itself),
#     tests/metal/rm_rtdenoise_test.c, the denoiser's weight rule
#     (common/mtl_rtd_math.h, RT7, TASK59 slice 2), with mutants of the
#     header it must fail and pins of rm_rtdenoise.metal's calls with
#     mutants (the depth guide and the count scale dropped, a history
#     written), compiled with the Metal compiler where there is one, and
#     the water reflections' 3 x 3 blur (slice 2b) with its rule's mutants
#     (the depth guide dropped, a neighbour without a reflection blurred
#     in) and rm_rtwdenoise.metal's pins with mutants (the depth guide
#     dropped, a history read, a history written, a tap of another layer
#     or a miss taken),
#     tests/metal/rm_rttab_test.c, r_rt_temporal through the A/B layer
#     (slice 2b): the real text of RM_Effect, RM_RTT_On and RM_RTT_ViewFor's
#     alpha over the real rm_ab_value and rm_rtt_alpha, with mutants that
#     read r_rt_temporal->value directly, and RM_PresBelow's view size
#     (TASK190 slice 3) with a mutant that drops its early return for the
#     menu's player model,
#     tests/metal/rm_extents_test.c, the size of a face's light map
#     (rm_model.c's Mod_CalcSurfaceExtents over files/surfbounds.h, FIX475),
#     tests/metal/rm_fxmap_test.c, the scaler made at the end of a map's
#     registration (FIX234, FIX245, FIX519): the real text of
#     RM_FX_MapLoaded, of RM_Effect, RM_PresBelow and RM_PresFirstView
#     (rm_main.c), of each effect's _Will and of what they call, over the
#     real rm_rtgate.c, rm_rtfx.c and rm_metalfx.c and a recording back end,
#     under every presentation, r_metalfx, effect and kind of map, with
#     fourteen mutants; the sizes said for the video menu (TASK375,
#     RM_FX_Begin's under R_ViewSize), with one; and seventeen wiring pins, a
#     mutant each (the registration's call, the lines the test's first view
#     models, and the back end's three that keep a scaler, free it and say
#     the one held),
#     tests/metal/rm_fxskip_test.c, a frame that the renderer skips under a
#     scaler (FIX521), and one that shows the view kept behind an open menu
#     (FIX533): the real text of RM_GB_Choose, RM_FX_Read,
#     RM_FX_Begin and RM_FX_EndFrame over rm_metalfx.c and a recording back
#     end, with four mutants and two wiring pins, a mutant each,
#     tests/metal/rm_rtwater_test.c, the pure part of the water reflections
#     (rm_rtwater.c and common/mtl_rtw_math.h, RT6, TASK58),
#     tests/metal/rm_rtsun_test.c, the pure part of the sun and sky shadow
#     (rm_rtsun.c and common/mtl_rtsun_math.h, RT4, TASK56),
#     tests/metal/rm_rtsunscene_test.c, what the sun and the water ask the
#     map (rm_rtsunscene.c whole, TASK420), with 18 mutants it must fail,
#     tests/metal/rm_rtdir_test.c, the pure part of RT-primary's direct light
#     (rm_rtdir.c and common/mtl_rtdir_math.h, TASK188; eight scratch mutants
#     of the exposure fit in rm_rtdir.c must fail it; TASK189's sky light and
#     sun, common/mtl_rtsky_math.h, and the kernel's mutants of them),
#     tests/metal/rm_rtexp_test.c, the brightness of the Ray traced look that
#     follows the light in view and the choice of the live returned light's
#     lights (common/mtl_rtexp_math.h, common/mtl_rtlive_math.h, TASK433),
#     tests/metal/rm_rtmove_test.c, the moving lights of the live light
#     (common/mtl_rtmove_math.h, TASK453, TASK454),
#     tests/metal/rm_mood_test.c, the mood of the Ray traced look: what keeps
#     its colour, the dark that is cold and still read, the light that loses
#     warmth and not brightness, and the limits of the brightness with it
#     (common/mtl_mood_math.h, TASK446; thirty-two mutants of the header must
#     fail it),
#     tests/metal/rm_rtdirscene_test.c, what the direct light's view is
#     handed over with when the tone pass is refused (rm_rtdirscene.c whole,
#     TASK433), with six mutants,
#     tests/metal/rm_rtptemporal_test.c, RT-primary's temporal accumulation
#     (common/mtl_rtp_math.h, TASK190 slice 1), with five mutants of the
#     header it must fail, the bit pattern that the guards read under Metal
#     (as_type, in two headers, a mutant each; the host tests run the C
#     branch), and four pins of rm_rtptemporal.metal with seven
#     mutants, compiled with xcrun metal where it is there,
#     tests/metal/rm_rtpdenoise_test.c, RT-primary's 5 x 5 filter of that
#     light (common/mtl_rtpd_math.h, TASK190 slice 2), with five mutants of
#     the header and five pins of rm_rtpdenoise.metal with six mutants,
#     tests/metal/rm_rtup_test.c, the joint bilateral upsample of an effect
#     traced below the drawn size (common/mtl_rtup_math.h, option E, TASK126
#     slices 1 and 2), with nine mutants of the header it must fail, the header
#     compiled as Metal where xcrun metal is there; then the sun's kernels at
#     r_rt_sun_scale (slice 3, rm_rtsun_lo.metal) pinned as text with their
#     mutants, compiled where xcrun metal is there; and slice 6's AO fallback
#     count (mtl_rtao_up_fallback against rm_rtao_test, rm_rtao_upsample's
#     count pinned so no pixel reads it), the r_rt_stats 1 upsample lines'
#     wiring and the line on a device without ray tracing, with mutants,
#     tests/metal/rm_rtmodel_test.c, the rules of RT-primary's light on
#     alias models (rm_rtmodel.c and common/mtl_rtm_math.h, TASK191; eighteen
#     scratch mutants of the two must fail it, and all eighteen must),
#     tests/metal/rm_rtmtemporal_test.c, the model pixels' accumulation
#     (common/mtl_rtmt_math.h, TASK191 slice 4), with five mutants of the
#     header and seven pins of rm_rtmtemporal.metal with eleven mutants,
#     tests/metal/rm_rtlights_test.c, the ray-traced presentation's data
#     (rm_rtlights.c alone: the entity-lump parser, an asset loader, on
#     generated lumps, TASK187), and
#     tests/metal/rm_fx_test.c, the pure part of the MetalFX scalers
#     (rm_metalfx.c, TASK111; three scratch mutants of TASK109's effect
#     reset and reset line it must fail), and tests/metal/rm_rtgate_test.c, the
#     hardware gate of ray tracing (rm_rtgate.c, RT8, TASK60), and
#     tests/metal/rm_fxgate_test.c, the world view's scaler decision and
#     internal size over the gate's presentation rules (rm_metalfx.c with
#     rm_rtgate.c, TASK109 slice 4; four scratch mutants it must fail), and
#     tests/metal/rm_rtstage_test.c, where the dlight shadows', the AO's and
#     the water's and the sun's queries run (rm_rtg_stage, rm_rtg_stage_ao,
#     rm_rtg_stage_water, rm_rtg_stage_sun and rm_rtg_stage_taken of
#     rm_rtgate.c, TASK61 and TASK25; forty-five scratch mutants it must fail), and tests/metal/rm_retro_tex_test.c, Retro's texture upload and 480-line
#     view (common/mtl_retro_tex.h, TASK185). tests/metal/rm_bloom_test.c holds the bloom's arithmetic
#     (common/mtl_bloom_math.h, TASK425), tests/metal/rm_glow_test.c what the scene draws for it, and
#     tests/metal/rmb_look_probe.m draws its pass on the GPU, and a wall with r_detail in the raster look and a model's
#     glow in its three views (FIX582, docs/runbook/FIX582.md).
#     tests/metal/rm_msaa_test.c holds which view has how many samples (rm_msaa.c, TASK360), and
#     tests/metal/rmb_msaa_probe.m draws with them on the GPU. The gate's
#     table of the r_rt_* cvars is then held to the sources: every
#     Cvar_Get("r_rt_ name of src/client/refresh/metal's .c and .m files
#     (a call over several lines included) must have a row, every row
#     such a name, and an effect switch's default must be "0"; scratch
#     mutants (an unclassified cvar on one line and over two, a row whose
#     cvar is gone, an effect switch defaulting to 1) must fail it.
# (b) Only on Darwin with the Metal compiler (xcrun -f metal) and the
#     vendored SDL 3 headers: "make ref_metal" in a scratch copy of
#     Makefile, third_party/sdl3.make, scripts/rt/ (the sun's table, TASK56)
#     and src/ (third_party/SDL3 is linked,
#     not copied), so release/ and build/ of this checkout are not
#     touched; the build must write ref_metal.metallib next to the dylib,
#     and otool -L of the dylib must list Metal and QuartzCore and no
#     OpenGL, and otool -l must show MetalFX as a weak dylib (decision 0011). In the same copy "make ref_metal YQ2_OSTYPE=Linux" must fail
#     with a line naming macOS. Otherwise one line
#     "check-ref-metal: build skipped: <reason>". When the vendored
#     headers exist, a Makefile that cannot be evaluated, or gives an
#     SDLCFLAGS that is empty or cannot compile <SDL3/SDL.h>, fails the
#     check (the probe runs with the make flags cleared, as the builds).
# (c) Always: the vocabulary check. Under src/client/refresh/metal/ no
#     gl[A-Z] call and no GL_ identifier in code (outside comments and
#     string literals; a literal continued by a backslash at the end of
#     its line, blanks or a CR after it allowed, goes on on the next), no
#     <OpenGL/ include, no include of a gl1/ path or of a .DS_Store, no
#     symbolic link (which could hide either), and no file other than .c,
#     .h, .m and .metal (a .mm, .cpp or .inc file fails the check rather
#     than going unscanned; Finder's .DS_Store is passed over). It runs on
#     scratch mutants first, each text mutant once per scanned kind of
#     file, and must fail each of them naming its cause, then on the tree,
#     whose summary line names the causes found. A grep that errors fails
#     the check.
# (d) Always: the 2D flush points, by source inspection. gl1 draws its
#     buffered 2D quads (R_ApplyGLBuffer) at the start of R_RenderFrame,
#     in RI_EndFrame and before R_ScreenShot reads the frame; ref_metal's
#     RM_Flush2D must be called, as a statement outside comments, in
#     RI_RenderFrame before rmb_pass_3d (rm_main.c), in RI_EndFrame before
#     rmb_frame_end (rm_main.c), in R_ScreenShot before rmb_read
#     (rm_misc.c), and, unlike gl1's, in RDraw_Fill before rmb_draw_2d
#     (rm_draw.c), or the status bar lies over the panel of a Video page
#     (TASK390). The pins see a missing flush on a few frames only
#     (design section 18) and the host test cannot see this glue. A
#     function that is not found fails the check. Scratch mutants of each
#     point (the flush removed, commented out, moved after the call; the
#     function renamed) must fail it.
# (e) Always: the kernels call the helpers their host test drives, by source
#     inspection (TASK164). tests/metal/rm_rtwater_test.c drives C copies of
#     the reflection loops (rtw_trace_ss, rtw_trace_ws) through the shared
#     helpers of common/mtl_rtw_math.h; a kernel that stopped calling a helper
#     would leave the test green. In rm_rtwater.metal, after comments and
#     string literals are stripped, the body of rm_rtw_ss_px (its name at the
#     start of a line up to the next "}" in column 0; TASK25 moved the traces'
#     bodies out of the kernels) must call mtl_rtw_ss_next and mtl_rtw_choose,
#     the body of rm_rtw_ws_px must call mtl_rtw_ws_next and
#     mtl_rtw_choose_ws, and each kernel and each fragment of
#     rm_rtwater_rs.metal its body; the check fails naming the kernel and the
#     helper. Scratch mutants (the call renamed, commented out,
#     moved out of the kernel into another function; the kernel renamed) must
#     fail it. The pairs are the water's only: the shadow and AO host tests
#     call the helpers one by one and carry no copy of a kernel loop.
# (f) Only on Darwin with a Metal device (TASK164): tests/metal/rmb_cs_probe.m
#     includes rmb_device.m and runs the renderer's own rmb_attach,
#     rmb_colorspace_set (rmb_cs_apply, rmb_cs_release) and rmb_detach on a
#     standalone CAMetalLayer, no window, no game data: after metal_colorspace
#     0 -> 1 -> 0, and after 1 -> detach, the layer's colour space is the one
#     it had at attach, and the ledger holds no state object. With no device
#     the probe prints one skip line and passes. Scratch mutants of
#     rmb_device.m (1 -> 0 sets NULL; 1 -> 0 leaves ours; detach leaves ours)
#     must fail it. It includes rmb_metalfx.m too (TASK196 HD4): the
#     MetalFX scalers' formats and modes under r_hdr 0 and 1, the refusal
#     in float16, the toggle; scratch mutants of it must fail it as well.
#     And metal_hud (TASK334): rmb_hud_set and rmb_detach put the HUD on the
#     layer and take off only one they turned on; two mutants must fail it.
# (g) Always: the call seats of the ray-tracing gate (TASK60), by source
#     inspection, as for the flush points. In rm_main.c, comments and string
#     literals stripped: RI_BeginFrame's first statement after its
#     declarations (and a "(void)<parameter>;") is RM_RTG_Frame(); RI_Init
#     calls RM_RT_Init(&rtcaps); and after it RM_RTG_Init();, both before
#     ri.Vid_MenuInit(); and no *_Init( of the file takes the raw &caps but
#     RM_FX_Init, which reads only the families and the name. RM_RTG_Init calls
#     RM_RTG_Frame too, so a dropped frame call still builds, and &caps for
#     &rtcaps would build as well. Scratch mutants (the frame call deleted,
#     moved below another statement; &caps for &rtcaps; RM_RTG_Init deleted,
#     moved after ri.Vid_MenuInit; another *_Init(&caps); either function
#     renamed) must fail it, each naming the rule it breaks.
# (h) Darwin and elsewhere: FIX119, one internal header for the backend files; a
#     hand-written prototype in an rmb_*.m file is refused, with scratch mutants and
#     false-positive fixtures for the check.
# (i) Always: the effect table (TASK179). tests/metal/rm_rtfx_test.c over
#     rm_rtfx.c (RM_RTFX_HOST: every entry point a recording stub of
#     tests/metal/rm_rtfx_host.h) and rm_rtgate.c: the order, the switches
#     against the gate, the pipeline rule, what each walk calls; ten scratch
#     mutants of the two files must fail it. Then, comments and literals
#     stripped, rm_main.c and rmb_gbuf.m name no effect's symbol (a prefix
#     taken from the table's FX(...) rows); four mutants check the lint.
# (j) Always: the HDR tone map's single-map order (TASK199), by source inspection of
#     rm_main.c: R_ClearNoWorld(); is the first statement of R_RenderViewDraw, it draws
#     over &r_view.vp, and R_SetupGL and R_HdrToneMap build their rectangle with
#     rm_view_rect from the same refdef fields (x y width height rdflags); four scratch mutants
#     (the clear removed, another rectangle, each rectangle's fields changed) must fail it.
# (k) Always: the image-quality program's renderer outputs (TASK110 slice 3a):
#     tests/metal/rm_iqout_test.c over common/mtl_iq_math.h, rm_gbuf.c and
#     rm_rttemporal.c (the region view's class and marks, the linear depth
#     view's code, RT7's converged reference); 31 mutants, each target once
#     in its file, each refused by its own case's FAIL line; and fourteen
#     wiring pins (the marking depth-stencil state, the reference's view and
#     the denoisers' switch).
# (l) Always: one render-stage pass for the ray-traced effects (FIX367), by source
#     inspection of rmb_rt*.m: the pass descriptor, the encoder opened with one and the
#     render-stage device test in rmb_rt.m alone, and what ran written where it is counted;
#     eight scratch mutants, in rmb_rtdir.m and in a new file, must fail it.
# (m) Always, with the system's python3 (TASK273): no function body and no run of 8
#     statements repeats in the shader sources, local names ignored, outside dup_known,
#     a list that only shrinks (dup_cap); and no file under src/client/menu/ reads a
#     renderer cvar (r_*) other than through a common/rm_*_reader.h reader, outside
#     menu_exempt's counts. FIX419: no two rm_*_show functions of the renderer have one body,
#     and no menu file splits an r_rt_ab spec by hand in the forms segment 10.291 names. Each
#     with mutants it must refuse.
# (n) On Darwin: the shaders' math mode (TASK261). The dry run of every build that makes a
#     ref_metal.metallib (macOS release, debug, app bundle and static; "make ios" for each
#     IOS_SDK the Makefile names, without that SDK) compiles every .metal file under src/ with
#     -fmetal-math-mode=relaxed and no option but those of an allow list (mode_why), and the
#     Makefile has one recipe that compiles a shader. No file of the renderer holds a pragma
#     but a clang diagnostic's, or another float control: a pragma beats the command line. Then
#     the library that (b) built, disassembled: no instruction of it assumes away a NaN or an infinity.
#     And the clamp that gives its low bound for a NaN (mtl_clamp_range) compiles to two
#     compares and calls no function: the library's max and min are the fast ones in every math
#     mode, and the host's give that bound too, so the host test cannot tell. And every shader,
#     compiled to LLVM text in safe math and in the build's, holds as many tests for a NaN or an
#     infinity in both, but for a listed set (guard_known): relaxed math folds a guard made with
#     arithmetic, x - x == 0.0f, and marks nothing (FIX571). Eighteen mutants, each refused by
#     the very lines it earns.
# (o) Always: how many lines with PRINT_ALL each .c file of the renderer has (FIX558). The console
#     draws such a line over the game; what nobody asked for is PRINT_REPORT. A new line in each
#     file, one at a time, must be refused. One line in the place of another is not seen.
set -eu
cd "$(dirname "$0")/.."
# a sanitizer's report names no frame, so it never waits for atos (FIX358)
. tests/lib/sanitize.sh

fail=0
bad() { echo "check-ref-metal: $*"; fail=1; }
# CHECK_REF_METAL_MUTANTS=0 (TASK310) runs every host test, pin and build and leaves out the
# scratch mutants that each must refuse (the blocks guarded by $mskip below); unset runs them all
mskip=0
if [ "${CHECK_REF_METAL_MUTANTS:-}" = 0 ]; then mskip=1; fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/ref-metal.XXXXXX")
_ok=0
trap '_rc=$?; rm -rf "${tmp:?}"; [ "$_ok" = 1 ] || [ "$_rc" != 0 ] || exit 1' EXIT

# The summary line is built from segments: every sub-check block ends with one line
#   seg <n> "<joiner><text>"
# (the text may use variables the block has just set). n is the segment's place in the printed
# line, which is not the order the blocks run in; the joiner ("; " or ", ") is part of the text,
# so the final echo names no sub-check. A new sub-check picks an unused n and adds its seg line.
seg() { printf '%s\t%s\n' "$1" "$2" >> "${tmp:?}/summary"; }

cc=${CC:-cc}
rm_dir=src/client/refresh/metal
flags="-std=gnu99 -Wall -Wextra -Werror -g -O1 -fno-strict-aliasing -fwrapv"
san="-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer"

# (b) whether the build can run, decided before any pin (FIX241): the guard of
# CHECK_REF_METAL_REQUIRE is reached here, and tests/check-require-guards.sh, which runs the
# check with the platform faked, sets CHECK_REF_METAL_GUARD_PROBE to a one-time nonce (below) to
# stop right after it (status 1 when the guard or a probe failed, else 0) instead of running the
# pins and the build.
# The variable is honoured only when the build is skipped anyway, and says so; on a host that can
# build it changes nothing, so an inherited one cannot turn the check into a silent pass.
# It is honoured only with its one-time nonce (FIX249): the value is 32 hex digits, and
# $TMPDIR/ref-metal-guard-probe, which check-require-guards writes into the fresh TMPDIR of each
# run, holds the same digits; the file is removed as it is read. A plain inherited value (a CI
# runner always skips the build) is ignored with a line saying so, and the whole check runs.
skip=""
if [ "$(uname -s)" != Darwin ]; then
	skip="not macOS"
elif ! command -v xcrun >/dev/null 2>&1 || ! xcrun -f metal >/dev/null 2>&1; then
	skip="no Metal compiler (xcrun -f metal)"
elif ! command -v make >/dev/null 2>&1; then
	skip="no make"
else
	printf 'include Makefile\nrm-print-sdlcflags:\n\t@echo $(SDLCFLAGS)\n' > "${tmp:?}/print.mk"
	printf '#include <SDL3/SDL.h>\nint main(void){return 0;}\n' > "${tmp:?}/sdl.c"
	if [ ! -f third_party/SDL3/include/SDL3/SDL.h ]; then
		skip="the vendored SDL 3 headers are missing (third_party/SDL3/include/SDL3/SDL.h)"
	else
		# the headers are part of the tree: a probe that fails or prints nothing is a
		# broken Makefile, not a reason to skip. The make flags are cleared, as for the builds.
		rc=0
		sdlcflags=$(unset MAKEFLAGS GNUMAKEFLAGS MFLAGS; make -s -f "${tmp:?}/print.mk" rm-print-sdlcflags 2> "${tmp:?}/probe.err") || rc=$?
		if [ "$rc" != 0 ]; then
			tail -n 5 "${tmp:?}/probe.err"
			bad "the Makefile cannot be evaluated (make status $rc printing SDLCFLAGS)"
			skip="the SDLCFLAGS probe failed"
		elif [ -z "$sdlcflags" ]; then
			bad "the Makefile gives an empty SDLCFLAGS although the vendored SDL 3 headers exist"
			skip="the SDLCFLAGS probe failed"
		# shellcheck disable=SC2086 # SDLCFLAGS is a word list
		elif ! $cc $sdlcflags -fsyntax-only "${tmp:?}/sdl.c" > "${tmp:?}/probe.err" 2>&1; then
			tail -n 5 "${tmp:?}/probe.err"
			bad "SDLCFLAGS ($sdlcflags) cannot compile <SDL3/SDL.h> although the vendored headers exist"
			skip="the SDLCFLAGS probe failed"
		fi
	fi
fi
if [ -n "$skip" ]; then
	[ "${CHECK_REF_METAL_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_REQUIRE=1 and the build cannot run: $skip"
	echo "check-ref-metal: build skipped: $skip"
	build="build skipped"
fi
gprobe=""
if [ -n "${CHECK_REF_METAL_GUARD_PROBE:-}" ]; then
	_pf=${TMPDIR:-/tmp}/ref-metal-guard-probe
	_pn=""
	if [ -f "$_pf" ] && [ ! -L "$_pf" ]; then
		_pn=$(head -c 64 "$_pf")
		rm -f "$_pf"
	fi
	case $CHECK_REF_METAL_GUARD_PROBE in
	*[!0-9a-f]*) ;;
	????????????????????????????????)
		[ "$_pn" != "$CHECK_REF_METAL_GUARD_PROBE" ] || gprobe=1 ;;
	esac
	[ -n "$gprobe" ] || echo "check-ref-metal: CHECK_REF_METAL_GUARD_PROBE without its nonce; ignored, the whole check runs"
fi
if [ -n "$skip" ] && [ -n "$gprobe" ]; then
	echo "check-ref-metal: guard probe only, pins not run"
	_ok=1
	exit "$fail"
fi

# Slice 3: a mutant made inside one function alone (its first line "^<function>(" to its "}"); prints how many
# of the function's lines hold the target, which must be 1.
fn_sub() { # <file> <function> <from> <to> <out>
	awk -v fn="$2" -v f="$3" -v t="$4" -v o="$5" '
		$0 ~ "^(" fn "\\(|static rmb_rtstage_t " fn " = )" { b = 1 }
		b { i = index($0, f); if (i) { n++; $0 = substr($0, 1, i - 1) t substr($0, i + length(f)) } }
		{ print > o }
		b && /^}/ { b = 0 }
		END { print n + 0 }' "$1"
}

# (a) the host test, with sanitizers when this compiler can build and run with them
printf 'int main(void){return 0;}\n' > "${tmp:?}/probe.c"
if $cc $san -o "${tmp:?}/probe" "${tmp:?}/probe.c" >/dev/null 2>&1 && "${tmp:?}/probe" >/dev/null 2>&1; then
	flags="$flags $san"
	psan=$san
else
	echo "check-ref-metal: $cc cannot build with ASAN and UBSAN; running without them"
fi

# PERF8 (docs/runbook/PERF8.md): most test programs are built many times with one file changed, so
#   cco <the arguments of $cc, with -o <program>, the sources and the libraries>
# builds each source to an object and links them, and takes an object it built before for a source that
# reads the same: the same options and, byte for byte, the same preprocessed text, which holds the source, every
# header it includes and their paths. So a mutant of a source, of a header or of an included .c file is
# always compiled, and so is all that reads it. Anything that fails is built again by $cc in one command,
# whose messages and status are the answer; so is an argument with a blank in it.
mkdir "${tmp:?}/obj"
cco() {
	co_want="" co_flags="" co_key="" co_in="" co_out="" co_objs=""
	for co_a in "$@"; do
		case $co_a in *[[:space:]]*) $cc "$@"; return ;; esac
		case $co_want$co_a in
			-o|-include|-framework|-weak_framework) co_want="$co_a " ;;
			"-o "*) co_out=$co_a co_want="" ;;
			"-include "*) co_flags="$co_flags $co_want$co_a" co_want="" ;;
			*framework\ *) co_in="$co_in $co_want$co_a" co_want="" ;;
			*.c|*.m|*.o|-l*) co_in="$co_in $co_a" ;;
			# what -I finds is in the preprocessed text
			-I*) co_flags="$co_flags $co_a" ;;
			*) co_flags="$co_flags $co_a" co_key="$co_key $co_a" ;;
		esac
	done
	for co_a in $co_in; do
		case $co_a in
			*.c|*.m)
				echo "$co_key" > "${tmp:?}/obj/new.i"
				# shellcheck disable=SC2086 # a word list
				$cc $co_flags -E "$co_a" >> "${tmp:?}/obj/new.i" 2>/dev/null || { $cc "$@"; return; }
				co_o=$(cksum < "${tmp:?}/obj/new.i" | tr ' ' '-')
				co_o=${tmp:?}/obj/$co_o
				if ! cmp -s "${tmp:?}/obj/new.i" "$co_o.i"; then
					rm -f "$co_o.i"
					# shellcheck disable=SC2086 # a word list
					$cc $co_flags -c -o "$co_o.o" "$co_a" > /dev/null 2>&1 || { $cc "$@"; return; }
					mv "${tmp:?}/obj/new.i" "$co_o.i"
				fi
				co_objs="$co_objs $co_o.o" ;;
			*) co_objs="$co_objs $co_a" ;;
		esac
	done
	# shellcheck disable=SC2086 # word lists
	$cc $co_key -o "$co_out" $co_objs 2>/dev/null || $cc "$@"
}
# the rule above, held: an object is made again when an included file has changed
printf '#include "k.h"\nint main(void){return K;}\n' > "${tmp:?}/obj/k.c"
echo '#define K 0' > "${tmp:?}/obj/k.h"
# shellcheck disable=SC2086 # flags is a word list
cco $flags -o "${tmp:?}/obj/k" "${tmp:?}/obj/k.c" && "${tmp:?}/obj/k" || bad "cco does not build a program that returns 0"
echo '#define K 3' > "${tmp:?}/obj/k.h"
co_st=0
# shellcheck disable=SC2086 # flags is a word list
cco $flags -o "${tmp:?}/obj/k" "${tmp:?}/obj/k.c" && "${tmp:?}/obj/k" || co_st=$?
[ "$co_st" = 3 ] || bad "cco takes an old object for a source whose header has changed"

# The shader compiles of the kernel mutants, side by side, as make's jobs (record 0016):
#   mtl_later <1, or nothing without the Metal compiler> <what the failure says> <compile function> <file.metal>
# keeps a copy of the file as one target of a makefile, which runs the function with a directory of its own as
# $tmp and writes the status there. mtl_wait runs make and then reads the status of every target it expects: one
# that failed or wrote none is reported. It sets ml_ok to the number of mutants that compiled (without the
# compiler, of all that were given). At most $jobs run at a time, the number the build of ref_metal below gives to make.
jobs=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)
[ "$jobs" -le 4 ] || jobs=4
# the math mode the Makefile gives every shader ((n) below), for the compiles of this file
mtl_math=-fmetal-math-mode=relaxed
ml_n=0 ml_text=0 ml_ok=0
# the compile functions, as they stand in this file
sed -n '/^[a-z]*_compile() {/,/^}/p' "tests/${0##*/}" > "${tmp:?}/ml.sh"
cat >> "${tmp:?}/ml.sh" <<'EOF'
tmp=${tmp:?}/ml$1
ml_st=0
"$2" "$tmp/in.metal" || ml_st=$?
echo "$ml_st" > "$tmp/status"
exit "$ml_st"
EOF
mtl_later() {
	if [ -z "$1" ]; then ml_text=$((ml_text + 1)); return; fi
	case $3 in ""|*[!A-Za-z0-9._-]*) bad "mtl_later: '$3' is no name for a makefile"; return ;; esac
	ml_n=$((ml_n + 1))
	mkdir "${tmp:?}/ml$ml_n"
	echo "$2" > "${tmp:?}/ml$ml_n/why"
	cp "$4" "${tmp:?}/ml$ml_n/in.metal"
	printf '.PHONY: all ml%d\nall: ml%d\nml%d:\n\t@sh "$$tmp/ml.sh" %d %s\n' "$ml_n" "$ml_n" "$ml_n" "$ml_n" "$3" >> "${tmp:?}/ml.mk"
}
mtl_wait() {
	ml_ok=$ml_text ml_text=0 ml_i=0 ml_red="" ml_st=0
	[ "$ml_n" != 0 ] || return 0
	(
		unset MAKEFLAGS GNUMAKEFLAGS MFLAGS MAKEFILES
		export tmp rm_dir wlo_clean mtl_math
		make -k -j"$jobs" -f "${tmp:?}/ml.mk" all
	) > "${tmp:?}/ml.out" 2>&1 || ml_st=$?
	while [ "$ml_i" != "$ml_n" ]; do
		ml_i=$((ml_i + 1))
		if [ "$(cat "${tmp:?}/ml$ml_i/status" 2>/dev/null)" = 0 ]; then
			ml_ok=$((ml_ok + 1))
		else
			ml_red=1
			cat "${tmp:?}/ml$ml_i/metal.out" 2>/dev/null || tail -n 30 "${tmp:?}/ml.out"
			[ -f "${tmp:?}/ml$ml_i/status" ] || echo "its compile wrote no status:"
			bad "$(cat "${tmp:?}/ml$ml_i/why")"
		fi
		rm -rf "${tmp:?}/ml$ml_i"
	done
	[ "$ml_st" = 0 ] || [ -n "$ml_red" ] || bad "make failed ($ml_st) on the kernel mutants, and each has the status 0"
	rm -f "${tmp:?}/ml.mk"
	ml_n=0
}

host=""
# the world's tests (N4) also run what ref_metal takes from files/surf.c (with shared.c, which it
# calls), hold the model checks to files/models.c (N7), and compare the 3D viewport, the
# texture units and the point arithmetic of the particles with OpenGL's (tests/metal/rm_host_ref.c); the engine headers
# need the two names the Makefile defines. files/models.c is the shared loader, not ref_metal's code:
# its one -Wextra finding (a sign comparison) is not this module's
# shellcheck disable=SC2086 # flags is a word list
if ! $cc $flags -Wno-sign-compare '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -c -o "${tmp:?}/models.o" \
	src/client/refresh/files/models.c > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "src/client/refresh/files/models.c does not compile for the host test"
# shellcheck disable=SC2086 # flags is a word list
elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_host_test" \
	tests/metal/rm_host_test.c tests/metal/rm_host_ref.c \
	"$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
	src/client/refresh/files/surf.c "${tmp:?}/models.o" \
	src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_host_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_host_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_host_test.c failed"
else
	host=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_host_test: //')
	case $host in *", 0 failed") ;; *) bad "tests/metal/rm_host_test.c printed no result line"; host="";; esac
fi
seg 1 "${host:-host test}"

# a map's light data from the file to the light maps and the light under an entity (FIX473, FIX477): rm_model.c whole,
# with the sign comparison gl1's loader has too (Mod_LoadLeafs)
lload=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags -Wno-sign-compare '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_lightload_test" \
	tests/metal/rm_lightload_test.c "$rm_dir/rm_light.c" "$rm_dir/rm_lightmap.c" "$rm_dir/rm_pure.c" \
	"$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" \
	"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/client/refresh/files/models.c \
	src/client/refresh/files/pvs.c src/client/refresh/files/surf.c src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_lightload_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_lightload_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_lightload_test.c failed"
else
	lload=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_lightload_test: //')
	case $lload in *", 0 failed") ;; *) bad "tests/metal/rm_lightload_test.c printed no result line"; lload="";; esac
	# the control of test_largest: the room ends 3 bytes before the end of what one reader reads
	for lk in ${psan:+1 2 3 4 5}; do
		if ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_lightload_test" "$lk" > "${tmp:?}/out" 2>&1 ||
			! grep -q 'AddressSanitizer: use-after-poison' "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "tests/metal/rm_lightload_test.c does not see reader $lk read past a room 3 bytes short"
		fi
	done
fi
seg 1.5 "; light data ${lload:-host test}"

# the pure part of the ray tracing (RT1, TASK53): rm_rt.c with rm_pure.c, whose entity matrix it reuses
rt=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_rt_test" tests/metal/rm_rt_test.c \
	"$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
	src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rt_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rt_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rt_test.c failed"
else
	rt=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rt_test: //')
	case $rt in *", 0 failed") ;; *) bad "tests/metal/rm_rt_test.c printed no result line"; rt="";; esac
fi
seg 2 "; ray tracing ${rt:-host test}"

# TASK448: the player's own body in the Ray traced look (r_rt_body). tests/metal/rm_rtbody_test.c holds the level
# and the two mask bits of common/mtl_rtbody_math.h, which the shaders share, the list's tail and the carried light's
# box of header/rm_rtbody.h, and rm_rt.c's instances with the level. It names the three files
# by -I, so a mutant, a copy of one of them in a directory named first, stands in its place, and must fail by the
# check that is its own. The lines that put the rule to use (the rays' masks in the kernels, the instance's mask, the
# list's tail taken off and handed over) are held by their text and count, and the first of each, removed, is refused.
bd=""
bd_mutants=0
bd_pins=0
bd_pmut=0
bd_dir=${tmp:?}/bd
mkdir -p "$bd_dir"
bd_build() { # <directory named first>: the test built over the three files there; the compiler's messages in cc.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$1" -I"$rm_dir" -o "$bd_dir/t" tests/metal/rm_rtbody_test.c \
		"$1/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
		src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1
}
if ! bd_build "$rm_dir"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtbody_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "$bd_dir/t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtbody_test.c failed"
else
	bd=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtbody_test: //')
	case $bd in [1-9]*" checks, 0 failed") ;; *) bad "tests/metal/rm_rtbody_test.c printed no result line"; bd="";; esac
fi
# a line a mutant: its name ~ the file (math, body or rt) ~ what sed does ~ the check that refuses it
if [ -n "$bd" ] && [ "$mskip" != 1 ]; then
	while IFS='~' read -r bm bf sed_it bline; do
		case $bf in
			math) bfile=common/mtl_rtbody_math.h ;;
			body) bfile=header/rm_rtbody.h ;;
			*) bfile=rm_rt.c ;;
		esac
		rm -rf "${bd_dir:?}/m"
		mkdir -p "$bd_dir/m/common" "$bd_dir/m/header"
		cp "$rm_dir/common/mtl_rtbody_math.h" "$bd_dir/m/common/"
		cp "$rm_dir/header/rm_rtbody.h" "$bd_dir/m/header/"
		cp "$rm_dir/rm_rt.c" "$bd_dir/m/"
		sed "$sed_it" "$rm_dir/$bfile" > "$bd_dir/m/$bfile"
		if cmp -s "$rm_dir/$bfile" "$bd_dir/m/$bfile"; then
			bad "the mutant of the body's rule ($bm) changed nothing"
		elif ! bd_build "$bd_dir/m"; then
			cat "${tmp:?}/cc.out"
			bad "the mutant of the body's rule ($bm) does not compile"
		elif "$bd_dir/t" > "${tmp:?}/out" 2>&1; then
			bad "tests/metal/rm_rtbody_test.c passes a mutant ($bm)"
		elif ! grep -qF -- "$bline" "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "tests/metal/rm_rtbody_test.c refuses a mutant ($bm) for another reason"
		else
			bd_mutants=$((bd_mutants + 1))
		fi
	done <<'EOF'
in-every-look~math~s,return (rt && (v >= 1\.0f)),return ((rt + 1u) \&\& (v >= 1.0f)),~mtl_rtbody_level(1.0f, 0) == 0
shadow-at-1~math~s,(v >= 2\.0f) ? 2u : 1u,(v >= 1.0f) ? 2u : 1u,~mtl_rtbody_level(1.0f, 1) == 1
mirror-bit-is-ao's~math~s,MTL_RTBODY_MASK_MIRROR 0x40u,MTL_RTBODY_MASK_MIRROR 0x04u,~((MTL_RTBODY_MASK_MIRROR | MTL_RTBODY_MASK_SHADOW) & T_OLD) == 0
shadow-bit-is-the-water's~math~s,MTL_RTBODY_MASK_SHADOW 0x80u,MTL_RTBODY_MASK_SHADOW 0x08u,~((MTL_RTBODY_MASK_MIRROR | MTL_RTBODY_MASK_SHADOW) & T_OLD) == 0
one-bit-for-both~math~s,MTL_RTBODY_MASK_SHADOW 0x80u,MTL_RTBODY_MASK_SHADOW 0x40u,~MTL_RTBODY_MASK_MIRROR != MTL_RTBODY_MASK_SHADOW
level-1-shadows~math~s,((level == 1u) ? MTL_RTBODY_MASK_MIRROR : 0u),((level == 1u) ? 0xc0u : 0u),~mtl_rtbody_inst_mask(1) == MTL_RTBODY_MASK_MIRROR
weapon-takes-the-shadow~math~s,return own ? mask,return (own \& 0u) ? mask,~(mtl_rtbody_shadow_ray(MTL_RTAO_MASK, 1) & m) == 0
walk-keeps-the-wide-mask~math~s,return models ? mask : narrow;,return (models | 1u) ? mask : narrow;,~mtl_rtbody_walk(0x08u, 0, 0x04u) == 0x04u
walk-never-wide~math~s,return models ? mask : narrow;,return (models \& 0u) ? mask : narrow;,~mtl_rtbody_walk(0x08u, 1, 0x04u) == 0x08u
mirror-sees-the-body-alone~math~s,return mask | MTL_RTBODY_MASK_MIRROR;,return (mask \& 0u) | MTL_RTBODY_MASK_MIRROR;,~mtl_rtbody_mirror_ray(old) == (old | MTL_RTBODY_MASK_MIRROR)
own-shot-throws-it~math~s,MTL_RTBODY_REACH 40\.0f,MTL_RTBODY_REACH 20.0f,~hypotf(18.0f, 16.0f) + 30.0f < 16.0f + MTL_RTBODY_REACH
lamps-carried~math~s,MTL_RTBODY_REACH 40\.0f,MTL_RTBODY_REACH 400.0f,~MTL_RTBODY_REACH <= 48.0f
tail-of-three~body~s,(k < MTL_RTBODY_MAX) &&,(k < MTL_RTBODY_MAX + 1) \&\&,~rm_rtbody_tail(&e[0].flags, sizeof(e[0]), 8) == MTL_RTBODY_MAX
another-flag~body~s,RM_RTBODY_RF_VIEWERMODEL 0x2,RM_RTBODY_RF_VIEWERMODEL 0x4,~RM_RTBODY_RF_VIEWERMODEL == RM_RT_RF_VIEWERMODEL
box-shrunk~body~s,mins\[i\] -= MTL_RTBODY_REACH,mins[i] += MTL_RTBODY_REACH,~(mins[0] == -16.0f - MTL_RTBODY_REACH)
brush-is-a-body~rt~s,((e->flags & RM_RT_RF_BODY) && (e->kind == RM_RT_ENT_ALIAS)) ? body : 0;,(e->flags \& RM_RT_RF_BODY) ? body : 0;,~(b[i].noao == a[i].noao) && (b[i].body == 0)
servers-flag-is-the-body~rt~s,((e->flags & RM_RT_RF_BODY) && (e->kind,((e->flags \& RM_RT_RF_VIEWERMODEL) \&\& (e->kind,~(b[i].noao == a[i].noao) && (b[i].body == 0)
servers-flag-meets-the-corner-shade~rt~s,(RM_RF_WEAPONMODEL | RM_RT_RF_VIEWERMODEL)) ? 1 : 0;,(RM_RF_WEAPONMODEL | RM_RT_RF_BODY)) ? 1 : 0;,~(a[5].noao == 0) && (a[6].noao == 1)
servers-flag-is-a-tail~body~s,stride) & RM_RTBODY_RF_BODY)),stride) \& RM_RTBODY_RF_VIEWERMODEL)),~rm_rtbody_tail(&e[0].flags, sizeof(e[0]), RM_MAX_ENTITIES) == 0
world-without-a-level~rt~/out\[count\]\.body = 0;/d~(b[i].noao == a[i].noao) && (b[i].body == 0)
level-lost~rt~s,(e->kind == RM_RT_ENT_ALIAS)) ? body : 0;,(e->kind == RM_RT_ENT_ALIAS)) ? body * 0u : 0;,~b[i].body == level
EOF
fi
bd_pin() { # <root> <file> <count> <text>: 0 when the file under root has the text on that many lines
	[ "$(grep -cF -- "$4" "$1/$2")" = "$3" ]
}
# a line a pin: the file under src/client ~ the count ~ the text
while IFS='~' read -r pf pn ptext; do
	if ! bd_pin src/client "$pf" "$pn" "$ptext"; then
		bad "src/client/$pf has not $pn lines with: $ptext"
		continue
	fi
	bd_pins=$((bd_pins + 1))
	[ "$mskip" != 1 ] || continue
	awk -v t="$ptext" 'index($0, t) && !done { done = 1; next } { print }' "src/client/$pf" > "$bd_dir/pin"
	if bd_pin "$bd_dir" pin "$pn" "$ptext"; then
		bad "the pin of the body's rule in src/client/$pf passes without its first line: $ptext"
	else
		bd_pmut=$((bd_pmut + 1))
	fi
done <<'EOF'
refresh/metal/rm_rtdir.metal~4~mtl_rtbody_shadow_ray(MTL_RTAO_MASK, t.own)
refresh/metal/rm_rtdir.metal~1~isect.intersect(way, ias, mtl_rtbody_mirror_ray(mtl_rtbody_walk(mask, (uint)(v.sky.w > 0.0f), MTL_RTAO_MASK)));
refresh/metal/rm_rtdirscene.c~1~v.sky[3] = RM_RT_HitsModels() ? 1.0f : 0.0f;
refresh/metal/rm_rtmodel.metal~1~t.own = ((f & MTL_RTM_WEAPON) != 0u) ? 1u : 0u;
refresh/metal/rm_rtmtemporal.metal~1~t.own = ((f & MTL_RTM_WEAPON) != 0u) ? 1u : 0u;
refresh/metal/rm_rtwater.metal~1~#define RM_RTW_WS_MASK mtl_rtbody_mirror_ray(MTL_RTW_MASK)
refresh/metal/rm_rtwater.metal~2~ias, RM_RTW_WS_MASK);
refresh/metal/rm_rtwater.metal~1~uint qmask = RM_RTW_WS_MASK;
refresh/metal/rm_rtscene.c~1~own |= (inst[i].body != 0);
refresh/metal/rm_rtscene.c~1~if ((inst[i].body ? 0 : (!all || (inst[i].noao & 1u))) || (l->mid <= 0))
refresh/metal/rmb_rt.m~1~desc[j].mask = mtl_rtbody_inst_mask(inst[i].body);
refresh/metal/rm_main.c~1~RM_RT_BodyTake(&view);
refresh/metal/rm_mesh.c~1~if (currententity->flags & RM_RT_RF_BODY)
refresh/metal/rm_rtscene.c~1~rm_rtbody_reach(mins, maxs);
refresh/metal/rm_rtscene.c~1~mtl_rtbody_level(RM_Effect(r_rt_body), RM_PresentationMode() == RM_PRES_RTPRIMARY)
cl_view.c~1~CL_AddViewerBody(r_entities, cl.refdef.num_entities, MAX_ENTITIES)
cl_entities.c~1~CL_ViewerBody(s1, &ent, effects, renderfx);
EOF
seg 2.05 "; the player's own body ${bd:-host test}, $bd_mutants rule mutants refused, $bd_pins lines held and $bd_pmut refused without one"

# TASK450: the glass of a monitor as a mirror in the Ray traced look (r_rt_glass). tests/metal/rm_rtglass_test.c
# holds how much the glass gives back by the angle of the view, the colour the trace writes for what it mirrors and
# the light of a model in it (common/mtl_rtdir_math.h), and how a pixel of the glass adds that to its own colour
# (common/mtl_gbuf_math.h). It names the two files by -I, so a mutant, a copy of the common headers in a directory
# named first with one of the two changed, stands in its place, and must fail by the check that is its own. The lines
# that put the rule to use (the one sharp ray and the part in the kernel's file, the glass's light left at nothing by
# the raster and added by the resolve, the pass after the trace and its switch) are held by their text and count,
# and the first of each, removed, is refused.
gl=""
gl_mutants=0
gl_pins=0
gl_pmut=0
gl_dir=${tmp:?}/gl
mkdir -p "$gl_dir"
gl_build() { # <directory named first>: the test built over the two files there; the compiler's messages in cc.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$1" -I"$rm_dir" -o "$gl_dir/t" tests/metal/rm_rtglass_test.c \
		-lm > "${tmp:?}/cc.out" 2>&1
}
if ! gl_build "$rm_dir"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtglass_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "$gl_dir/t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtglass_test.c failed"
else
	gl=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtglass_test: //')
	case $gl in [1-9]*" checks, 0 failed") ;; *) bad "tests/metal/rm_rtglass_test.c printed no result line"; gl="";; esac
fi
# TASK461, the rich-* lines: the fire's image in water keeps its white; is darker than the fire; keeps its largest number and
# not its brightness; has another hue; takes a number that is none; divides black by nothing.
# a line a mutant: its name ~ the file (rtdir or gbuf) ~ what sed does ~ the check that refuses it
if [ -n "$gl" ] && [ "$mskip" != 1 ]; then
	while IFS='~' read -r gm gf sed_it gline; do
		case $gf in
			rtdir) gfile=common/mtl_rtdir_math.h ;;
			rtw) gfile=common/mtl_rtw_math.h ;;
			burst) gfile=common/mtl_burst_math.h ;;
			*) gfile=common/mtl_gbuf_math.h ;;
		esac
		rm -rf "${gl_dir:?}/m"
		mkdir -p "$gl_dir/m/common"
		cp "$rm_dir"/common/*.h "$gl_dir/m/common/"
		sed "$sed_it" "$rm_dir/$gfile" > "$gl_dir/m/$gfile"
		if cmp -s "$rm_dir/$gfile" "$gl_dir/m/$gfile"; then
			bad "the mutant of the glass's rule ($gm) changed nothing"
		elif ! gl_build "$gl_dir/m"; then
			cat "${tmp:?}/cc.out"
			bad "the mutant of the glass's rule ($gm) does not compile"
		elif "$gl_dir/t" > "${tmp:?}/out" 2>&1; then
			bad "tests/metal/rm_rtglass_test.c passes a mutant ($gm)"
		elif ! grep -qF -- "$gline" "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "tests/metal/rm_rtglass_test.c refuses a mutant ($gm) for another reason"
		else
			gl_mutants=$((gl_mutants + 1))
		fi
	done <<'EOF'
front-a-tenth~rtdir~s,MTL_RTDIR_GLASS_FRONT 0\.05f,MTL_RTDIR_GLASS_FRONT 0.1f,~NEAR(MTL_RTDIR_GLASS_FRONT, 1.0f / 20.0f, 1.0e-6f)
no-slant~rtdir~s,lean \* lean \* lean \* lean \* lean,0.0f * lean,~mtl_rtdir_glass(0.001f, 1.0f) > 0.99f
slant-from-the-front~rtdir~s,lean \* lean \* lean \* lean \* lean,lean,~mtl_rtdir_glass(0.70710678f, 1.0f) < MTL_RTDIR_GLASS_FRONT + 0.005f
more-than-all~rtdir~s,return (part < 1\.0f) ? part : 1\.0f;,return part;,~mtl_rtdir_glass(1.0f, 50.0f) == 1.0f
from-behind~rtdir~s,if (!(cosv > 0\.0f) || !(strength > 0\.0f)),if (!(strength > 0.0f)),~mtl_rtdir_glass(-0.5f, 1.0f) == 0.0f
light-not-rooted~rtdir~s,return (part >= top) ? c : c \* MTL_SQRT(part / top);,return c * part;,~NEAR(mtl_rtdir_glass_light(1.0f, 1.0f, front), sqrtf(front), 1.0e-6f)
brighter-than-it-is~rtdir~s,return (part >= top) ? c : c \* MTL_SQRT(part / top);,return c * MTL_SQRT(part / top);,~mtl_rtdir_glass_light(0.04f, 0.04f, front) == 0.04f
model-in-stock-light~rtdir~s,return want / ((stock > 1\.0f / 256\.0f) ? stock : (1\.0f / 256\.0f));,return 1.0f;,~NEAR(mtl_rtdir_glass_relit(0.5f, 0.6f, 0.15f), 1.5f, 1.0e-6f)
model-in-the-dark~rtdir~s,want = (want > MTL_RTDIR_GLASS_LEAST) ? want : MTL_RTDIR_GLASS_LEAST;,,~NEAR(mtl_rtdir_glass_relit(0.5f, 0.2f, 0.05f), 2.0f * MTL_RTDIR_GLASS_LEAST, 1.0e-6f)
model-as-the-room~rtdir~s,part \*= MTL_RTDIR_GLASS_MODEL;,,~mtl_rtdir_glass_model(mtl_rtdir_glass(1.0f, 1.0f)) == 1.0f
blast-lit-anew~rtdir~s,return (r < 0\.99f) || (g < 0\.99f) || (b < 0\.99f);,return (r < 9.0f) || (g < 0.99f) || (b < 0.99f);,~!mtl_rtdir_glass_lit(1.0f, 1.0f, 1.0f)
mirror-least-of-the-glass~rtdir~s,want = (top > MTL_RTDIR_MIRROR_FLOOR) ? traced : MTL_RTDIR_MIRROR_FLOOR;,want = (traced > 0.5f) ? traced : 0.5f;,~NEAR(mtl_rtdir_mirror_relit(0.5f, 0.2f, 0.25f), 0.4f, 1.0e-6f)
mirror-no-floor~rtdir~s,want = (top > MTL_RTDIR_MIRROR_FLOOR) ? traced : MTL_RTDIR_MIRROR_FLOOR;,want = traced;,~NEAR(mtl_rtdir_mirror_relit(0.5f, 0.02f, 0.05f), 2.0f * MTL_RTDIR_MIRROR_FLOOR, 1.0e-6f)
mirror-no-number~rtdir~s,if (!(stock > 0\.0f) || !(traced >= 0\.0f) || !(top >= traced)),if (!(stock > 0.0f) || !(traced >= 0.0f)),~mtl_rtdir_mirror_relit(0.5f, 0.5f, t_nan()) == 1.0f
relit-side-behind~rtdir~s,return (s > 0\.0f) ? s \* s : 0\.0f;,return s * s;,~mtl_relit_side(1u, 1.0f, 0.0f, 0.0f) == 0.0f
relit-other-frame~rtdir~s,return ((have == want) && (inst < n)),return ((inst < n)),~mtl_relit_at(6u, 3u, 7u, 0u) == 0u
relit-past-the-count~rtdir~s,return ((have == want) && (inst < n)),return ((have == want)),~mtl_relit_at(7u, 3u, 7u, 3u) == 0u
figure-whole-tilt~rtw~s,return (amp > 0\.0f) ? amp \* MTL_RTW_FIGURE : 0\.0f;,return (amp > 0.0f) ? amp : 0.0f;,~NEAR(mtl_rtw_figure(0.08f), 0.08f * MTL_RTW_FIGURE, 1.0e-7f)
figure-no-number~rtw~s,return (amp > 0\.0f) ? amp \* MTL_RTW_FIGURE : 0\.0f;,return amp * MTL_RTW_FIGURE;,~mtl_rtw_figure(-1.0f) == 0.0f
span-past-the-end~burst~s,s\.t1 = (s\.t1 < end) ? s\.t1 : end;,;,~mtl_burst_span(1.0f, -3.0f, 8.0f, 3.0f).t1 == 3.0f
span-from-behind~burst~s,s\.t0 = (s\.t0 > 0\.0f) ? s\.t0 : 0\.0f;,;,~mtl_burst_span(1.0f, 0.0f, -1.0f, 9.0f).t0 == 0.0f
span-left-behind~burst~s,if (!(s\.t1 > s\.t0)),if (0),~mtl_burst_span(1.0f, 3.0f, 8.0f, 9.0f).t1 == 0.0f
fine-in-step~rtw~s|- time \* 1\.7f + 1\.3f)|- time * 1.7f)|~NEAR(mtl_rtw_fine(0.0f, 0.0f, 1.0f).t, 0.4f * sinf(-0.4f)
fine-no-number~rtw~s/if (!mtl_rtt_finite(s) || !mtl_rtt_finite(t) || !mtl_rtt_finite(time))/if (!mtl_rtt_finite(s) || !mtl_rtt_finite(t))/~mtl_rtw_fine(0.0f, 0.0f, t_nan()).t == 0.0f
fine-one-wave~rtw~s|f\.s = 0\.4f \* MTL_RTW_SIN(t \* 0\.29f + s \* 0\.17f - time \* 1\.7f) + 0\.33f \* MTL_RTW_SIN(s \* 0\.49f - t \* 0\.31f + time \* 2\.16f) +|f.s = 0.4f * MTL_RTW_SIN(t * 0.29f + s * 0.17f - time * 1.7f) + 0.33f * MTL_RTW_SIN(t * 0.29f + s * 0.17f - time * 1.7f) +|~NEAR(mtl_rtw_fine(10.0f, 0.0f, 0.0f).s, 0.4f * sinf(1.7f)
tilt-no-grain~rtw~s|return 2\.0f \* ((float)k + grain) / (float)n - 1\.0f;|return 2.0f * (float)k / (float)n - 1.0f;|~NEAR(mtl_rtw_fire_tilt(1, 4, 0.5f), -0.25f, 1.0e-6f)
tilt-past-the-spread~rtw~s/ || (k >= n) || / || /~mtl_rtw_fire_tilt(4, 4, 0.5f) == 0.0f
soft-hard-ends~rtw~s|return 1\.5f \* (1\.0f - x \* x);|return 1.0f;|~NEAR(mtl_rtw_fire_soft(0.0f), 1.5f, 1.0e-6f)
soft-past-the-ends~rtw~s/if (!(x > -1\.0f) || !(x < 1\.0f))/if (!(x > -1.0f))/~mtl_rtw_fire_soft(3.0f) == 0.0f
share-flat~rtw~s|return 1\.0f + (MTL_RTW_FIRE_MOST - 1\.0f) \* g \* g \* g;|return 1.0f + 0.0f * g;|~NEAR(mtl_rtw_fire_share(0.0f), MTL_RTW_FIRE_MOST, 1.0e-6f)
share-above-the-top~rtw~s|g = (cosi < 1\.0f) ? 1\.0f - cosi : 0\.0f;|g = 1.0f - cosi;|~mtl_rtw_fire_share(2.0f) == 1.0f
rich-keeps-its-white~rtw~s|#define MTL_RTW_FIRE_RICH 0\.9f|#define MTL_RTW_FIRE_RICH 0.0f|~NEAR(rich.z, 0.056f * 0.8596f / 0.3556f, 1.0e-5f)
rich-darker~rtw~s|k = lum / (lum - low);|k = 1.0f + 0.0f * lum;|~NEAR(T_LUM(rich), 0.8596f, 1.0e-5f) && NEAR(T_LUM(deep), 0.55616f, 1.0e-5f) && NEAR(T_LUM(hot), 2.1404f, 1.0e-5f)
rich-by-its-top~rtw~s|lum = 0\.2126f \* r + 0\.7152f \* g + 0\.0722f \* b;|lum = top;|~NEAR(T_LUM(rich), 0.8596f, 1.0e-5f) && NEAR(T_LUM(deep), 0.55616f, 1.0e-5f) && NEAR(T_LUM(hot), 2.1404f, 1.0e-5f)
rich-another-hue~rtw~s|c\.y = (g - low) \* k;|c.y = g;|~NEAR((rich.y - rich.z) / (rich.x - rich.z), 0.75f, 1.0e-5f)
rich-no-number~rtw~s/^	g = (g > 0\.0f) ? g : 0\.0f;$/	g = g + 0.0f;/~(bad.x == 1.0f) && (bad.y == 0.0f) && (bad.z == 0.5f)
rich-black-divides~rtw~s/if (!(top > 0\.0f) || !(top < 3\.0e38f))/if (!(top < 3.0e38f))/~(none.x == 0.0f) && (none.y == 0.0f) && (none.z == 0.0f)
fire-normal-no-spread~rtw~s|return mtl_rtw_unit(mtl_rtw_mad(m, amp \* spread \* x, u));|return mtl_rtw_unit(mtl_rtw_mad(m, 0.0f * spread * x, u));|~NEAR(lean.x, 0.08f * MTL_RTW_FIRE_SPREAD
fire-normal-no-fine~rtw~s|m = mtl_rtw_mad(n, amp \* (ps + fine \* fs), s);|m = mtl_rtw_mad(n, amp * (ps + 0.0f * fine * fs), s);|~NEAR(fine.x, 0.08f * MTL_RTW_FIRE_FINE
fire-normal-in-still-water~rtw~s|m = mtl_rtw_mad(m, amp \* (pt + fine \* ft), t);|m = mtl_rtw_mad(m, (pt + fine * ft), t);|~NEAR(same.x, plain.x, 1.0e-6f)
stored-every-water~rtw~s|return (cls \& MTL_RTW_CLASS_FIRE) ? MTL_RTW_FIRE_MOST : 1\.0f;|return (cls \& MTL_RTW_CLASS_WATER) ? MTL_RTW_FIRE_MOST : 1.0f;|~mtl_rtw_stored(MTL_RTW_CLASS_WATER | MTL_RTW_LIT) == 1.0f
store-cut-white~rtw~s|return (top > MTL_RTW_FIRE_MOST) ? 1\.0f / top : 1\.0f / MTL_RTW_FIRE_MOST;|return (top > 0.0f) ? 1.0f / MTL_RTW_FIRE_MOST : 1.0f / MTL_RTW_FIRE_MOST;|~NEAR(mtl_rtw_store(8.0f), 0.125f, 1.0e-7f)
class-drops-the-fire~rtw~s/(from \& (MTL_RTW_CLASS_FROM | MTL_RTW_CLASS_WS | MTL_RTW_CLASS_FIRE))/(from \& (MTL_RTW_CLASS_FROM | MTL_RTW_CLASS_WS))/~mtl_rtw_class(1, 1, MTL_RTW_LIT | MTL_RTW_CLASS_FIRE) ==
carry-always-opaque~rtw~s|up = (top \* a < 1\.0f) ? top \* a : 1\.0f;|up = 1.0f;|~NEAR(more.a, 0.5f, 1.0e-6f)
carry-turns-white~rtw~s|c\.g = g / top;|c.g = (g * a / up < 1.0f) ? g * a / up : 1.0f;|~NEAR(most.g, 0.5f, 1.0e-6f)
carry-what-fits~rtw~s/if (!(a > 0\.0f) || !(top \* a > a))/if (!(a > 0.0f))/~(keep.r == 0.8f) && (keep.g == 0.4f)
room-is-warm~rtdir~s,(0\.3f \* r + 0\.59f \* g + 0\.11f \* b),(0.59f * r + 0.3f * g + 0.11f * b),~NEAR(mtl_rtdir_glass_grey(0.0f, 1.0f, 0.0f), 0.59f * MTL_RTDIR_GLASS_ROOM, 1.0e-6f)
glass-adds-colours~gbuf~s,MTL_SQRT(own \* own + mirror \* mirror),(own + mirror),~NEAR(o.r, sqrtf(0.25f * 0.25f + 0.025f * 0.025f), 1.0e-6f)
crack-mirrors-on~gbuf~s,return (crack > dead) ? crack : dead;,return dead;,~mtl_gb_glass_broken(0.0f, 1.0f) == 1.0f
dead-spot-mirrors-nothing~gbuf~s,dead \*= 1\.0f - MTL_GB_GLASS_DEAD;,,~NEAR(mtl_gb_glass_broken(1.0f, 0.0f), 1.0f - MTL_GB_GLASS_DEAD, 1.0e-6f)
dead-spot-mirrors-on~gbuf~s,MTL_GB_GLASS_DEAD 0\.3f,MTL_GB_GLASS_DEAD 0.9f,~(MTL_GB_GLASS_DEAD > 0.1f) && (MTL_GB_GLASS_DEAD < 0.6f)
faded-mark-still-breaks~gbuf~s,return had \* (1\.0f - broken \* much);,return had * (1.0f - broken);,~mtl_gb_glass_whole(1.0f, 1.0f, 0.0f) == 1.0f
marks-do-not-add-up~gbuf~s,return had \* (1\.0f - broken \* much);,return 1.0f - broken * much;,~NEAR(mtl_gb_glass_whole(mtl_gb_glass_whole(1.0f, 0.5f, 1.0f), 0.5f, 1.0f), 0.25f, 1.0e-6f)
sign-lets-the-mirror-through~gbuf~s,return (1\.0f - top) \* (1\.0f - top);,return 1.0f;,~mtl_gb_glass_through(1.0f) == 0.0f
off-not-the-bits~gbuf~s,return (mirror > 0\.0f) ? MTL_SQRT(own \* own + mirror \* mirror) : own;,return MTL_SQRT(own * own + mirror * mirror);,~mtl_gb_glass1(a, t_nan()) == a
EOF
fi
gl_pin() { # <root> <file> <count> <text>: 0 when the file under root has the text on that many lines
	[ "$(grep -cF -- "$4" "$1/$2")" = "$3" ]
}
# a line a pin: the file under src/client ~ the count ~ the text
while IFS='~' read -r pf pn ptext; do
	if ! gl_pin src/client "$pf" "$pn" "$ptext"; then
		bad "src/client/$pf has not $pn lines with: $ptext"
		continue
	fi
	gl_pins=$((gl_pins + 1))
	[ "$mskip" != 1 ] || continue
	awk -v t="$ptext" 'index($0, t) && !done { done = 1; next } { print }' "src/client/$pf" > "$gl_dir/pin"
	if gl_pin "$gl_dir" pin "$pn" "$ptext"; then
		bad "the pin of the glass's rule in src/client/$pf passes without its first line: $ptext"
	else
		gl_pmut=$((gl_pmut + 1))
	fi
done <<'EOF'
refresh/metal/rm_rtdir.metal~1~const float part = mtl_rtdir_glass(dot(n, eye), glass.x);
refresh/metal/rm_rtdir.metal~1~const float3 dir = reflect(-eye, n);
refresh/metal/rm_rtdir.metal~1~float3 seen = back * rm_rtdir_mirror_walk(v, ray(p + n * mtl_rtao_bias(from, v.bias_k), dir, 0.0f, MTL_RTSUN_RANGE), from, 0.0f,
refresh/metal/rm_rtdir.metal~1~const float back = ((v.bounce.y > 0.0f) && (v.exposure > 0.0f)) ? v.bounce.y / v.exposure : 1.0f;
refresh/metal/rm_rtdir.metal~3~mtl_rtdir_glass_light(seen.
refresh/metal/rm_rtdir.metal~3~mtl_rtdir_glass_light(model.
refresh/metal/rm_rtdir.metal~1~const float mpart = mtl_rtdir_glass_model(part);
refresh/metal/rm_rtdir.metal~1~if (row.known && mtl_rtdir_glass_lit(row.r, row.g, row.b))
refresh/metal/rm_rtdir.metal~1~if ((px.x >= light_out.get_width()) || (px.y >= light_out.get_height()) || (mat.read(px).r != MTL_GB_MAT_GLASS) ||
refresh/metal/rm_rtdir.metal~1~return rm_rtdir_mirror_walk(v, way, from, lean, lit, glow, 1.0f, styles, ias, inst, tmat, ntris, self, atlas, verts, idx, g,
refresh/metal/rm_rtdir.metal~1~return rm_rtdir_under(acc, c * wall);
refresh/metal/rm_gbuf.metal~1~if (out.material == MTL_GB_MAT_GLASS)
refresh/metal/rm_gbuf.metal~1~return rm_gb_f4(mtl_gb_glass(rm_gb_rgba(albedo.read(px)), rm_gb_rgba(light.read(px))));
refresh/metal/rmb_rtdir.m~1~rmb_rtdir_glass(ce, fno, w, h, material);   /* TASK450 */
refresh/metal/rmb_rtdir.m~1~if (!(glass_part[0] > 0.0f))
refresh/metal/rmb_rtdir.m~1~[ce setBytes:glass_part length:sizeof(glass_part) atIndex:22];
refresh/metal/rm_rtdirscene.c~1~rmb_rtdir_set_glass(dir_lent ? 0.0f : RM_Effect(r_rt_glass), (adapt > 0) ? adapt : 1.0f);
refresh/metal/rm_gbuf.metal~1~o_alb.write(float4(glass ? saturate(color.read(gid).rgb) : alb.read(gid).rgb, 1.0f), gid);
refresh/metal/rm_marks.metal~1~broken = mtl_gb_glass_broken(dead, crack);
refresh/metal/rm_marks.metal~1~out.light = float4(second.rgb, (mat == MTL_GB_MAT_GLASS) ? mtl_gb_glass_whole(second.a, broken, c.a) : second.a);
refresh/metal/rm_marks.metal~1~if ((mat == MTL_GB_MAT_GLASS) || !(in.dent > 0.0f) ||
refresh/metal/rmb_marks.m~2~d.colorAttachments[4].writeMask = MTLColorWriteMaskAlpha;
refresh/metal/rm_rtdir.metal~1~const float whole = mtl_gb_glass_whole(base.read(px).a, 0.0f, 0.0f);
refresh/metal/rm_rtdir.metal~1~light_out.write(float4(whole * rm_rtdir_glass(v, px, d,
refresh/metal/rmb_rtdir.m~1~rmb_fx_set_glass(material);   /* the MetalFX denoiser is told the glass's whole colour (rm_fx_dn_inputs_glass) */
refresh/metal/rmb_metalfx.m~1~id<MTLComputePipelineState> glass = rmb_fx_dn_glass(s, color);
refresh/metal/rm_rtdirscene.c~1~r_rt_glass = ri.Cvar_Get("r_rt_glass", "0", 0);
refresh/metal/rm_rtgate.c~1~"r_rt_glass",
refresh/metal/rm_rtwater.metal~1~if ((mir.models == 0u) || (mir.relit == 0u))
refresh/metal/rm_rtwater.metal~1~const uint at = mtl_relit_at(relit[0], relit[1], mir.frame, inst);
refresh/metal/rmb_rtdir.m~1~w[0] = (uint32_t)fno;
refresh/metal/rm_rtscene.c~1~R_BurstMirror(fd, all);   /* TASK459 */
refresh/metal/rm_rtwater.metal~1~if ((mir.models != 0u) && (v.amp > 0.0f))
refresh/metal/rm_rtwater.metal~1~turb[mtl_rtw_warp_index(dot(p, rm_rtw_f3(ax.s)), v.time)], mtl_rtw_figure(v.amp)), nf);
refresh/metal/rm_rtwater.metal~1~hit = isect.intersect(ray(o, r3, 0.0f, MTL_RTW_FAR), ias, MTL_RTW_MASK_MAP);
refresh/metal/rm_rtmirror.h~1~for (uint k = 0u; (k < mir.n) && (k < 4u); k++)
refresh/metal/rm_rtwater.metal~1~if (mir.n != 0u)
refresh/metal/rm_rtwater.metal~1~if ((mir.n != 0u) && water)
refresh/metal/rm_rtwater.metal~2~if (cls & MTL_RTW_CLASS_FIRE)
refresh/metal/rm_rtwater.metal~1~f = rm_mirror_fire(mir, o, r3, end, grain, MTL_BURST_MIRROR_STEPS);
refresh/metal/rm_burst.c~1~return !b_cannot && R_BurstWants(e);
refresh/metal/rm_burst.c~1~if (fd && R_BurstOn())
EOF
seg 2.06 "; a monitor's glass ${gl:-host test}, $gl_mutants rule mutants refused, $gl_pins lines held and $gl_pmut refused without one"

# the MD5 models from the load to the raster's and the ray-traced scene's positions (TASK270): rm_md5.c as it
# ships, with the parser, its pure parts, the cache and rm_rt.c's room for the vertices
md5=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_md5_test" tests/metal/rm_md5_test.c \
	"$rm_dir/rm_md5.c" "$rm_dir/rm_md5pure.c" "$rm_dir/rm_md5cache.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" \
	"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/client/refresh/files/md5.c \
	src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_md5_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_md5_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_md5_test.c failed"
else
	md5=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_md5_test: //')
	case $md5 in *", 0 failed") ;; *) bad "tests/metal/rm_md5_test.c printed no result line"; md5="";; esac
fi
# FIX362: mutants of the two lines rm_md5.c prints, each target once in it: the first-draw line at every draw
# (drawnsaid), the ring's at every refusal (roomsaid), never again after another map (roommap), not from the
# entity list (roomlist) or not from outside it (roomalone); the refusals not counted (roomcount); and a skipped frame
# taken for a full ring (skipall), or still printing (skipprint), using up the map's line (skiplatch) or counted
# (skipcount)
md5_mut=0
if [ -n "$md5" ] && [ "$mskip" != 1 ]; then
	mkdir "${tmp:?}/md5m"
	for mk in drawnsaid roomsaid roommap roomlist roomalone roomcount skipall skipprint skiplatch skipcount; do
		case $mk in
			drawnsaid) m_from='mod->md5->drawn = 1;'; m_to='' ;;
			roomsaid) m_from='s_toldroom = 1;'; m_to='' ;;
			roommap) m_from='s_toldroom = 0;'; m_to='' ;;
			roomlist) m_from='RM_MD5_NoRoom(e, none);'; m_to='s_noroom += none;' ;;
			roomalone) m_from='RM_MD5_NoRoom(e, 0);'; m_to='' ;;
			roomcount) m_from='s_noroom += n;'; m_to='(void)n;' ;;
			skipall) m_from='if (!rmb_ring_open())'; m_to='if (0)' ;;
			skipprint) m_from='if (!rmb_ring_open())'; m_to='if (!rmb_ring_open() && (R_Printf(PRINT_ALL, "no room in the frame ring"), 1))' ;;
			skiplatch) m_from='if (!rmb_ring_open())'; m_to='if (!rmb_ring_open() && ((s_toldroom = 1) == 1))' ;;
			skipcount) m_from='if (!rmb_ring_open())'; m_to='if (!rmb_ring_open() && ((s_noroom += n), 1))' ;;
		esac
		m_n=$(grep -cF "$m_from" "$rm_dir/rm_md5.c" || true)
		awk -v f="$m_from" -v t="$m_to" '{ i = index($0, f); if (i) $0 = substr($0, 1, i - 1) t substr($0, i + length(f)); print }' \
			"$rm_dir/rm_md5.c" > "${tmp:?}/md5m/rm_md5.c"
		if [ "$m_n" != 1 ]; then
			bad "the MD5 line mutant ($mk)'s target is in rm_md5.c $m_n times, not once"
		# shellcheck disable=SC2086 # flags is a word list
		elif ! cco $flags -I"$rm_dir" '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/md5m/t" tests/metal/rm_md5_test.c \
			"${tmp:?}/md5m/rm_md5.c" "$rm_dir/rm_md5pure.c" "$rm_dir/rm_md5cache.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" \
			"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/client/refresh/files/md5.c \
			src/common/shared/shared.c -lm > "${tmp:?}/md5m.out" 2>&1; then
			cat "${tmp:?}/md5m.out"
			bad "the MD5 line mutant ($mk) does not compile, so it tests nothing"
		elif "${tmp:?}/md5m/t" > "${tmp:?}/md5m.out" 2>&1; then
			bad "tests/metal/rm_md5_test.c passes the MD5 line mutant ($mk)"
		elif ! grep -q '^FAIL ' "${tmp:?}/md5m.out"; then
			bad "tests/metal/rm_md5_test.c errors on the MD5 line mutant ($mk) without a FAIL line, so it is not refused"
		else
			md5_mut=$((md5_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  MD5 line mutant %s: %s\n' "$mk" "$(grep -m 1 '^FAIL ' "${tmp:?}/md5m.out")"
		fi
	done
	[ "$md5_mut" -eq 10 ] || bad "tests/metal/rm_md5_test.c refused $md5_mut of the 10 MD5 line mutants"
fi
# its callers: a view starts before the scene and the raster ask, and the scene's instance asks as the raster does
if [ "$(awk '/RM_MD5_View\(fd\);/ { v = NR } /RM_RT_Frame\(fd\);/ { r = NR } END { print (v && r && (v < r)) ? 1 : 0 }' "$rm_dir/rm_main.c")" != 1 ]; then
	bad "rm_main.c does not call RM_MD5_View(fd) before RM_RT_Frame(fd)"
fi
# what is held and not drawn goes back once the view is drawn, on either path, before the 2D drawing (FIX357)
if [ "$(awk '/^\tRM_MD5_ViewEnd\(\);/ { e = NR; n++ } /R_RenderView(GB)?\(fd/ { r = NR } /^\tif \(rm_presentation == RM_PRES_RETRO\)/ { p = NR }
	END { print (n == 1 && r && (r < e) && (e < p)) ? 1 : 0 }' "$rm_dir/rm_main.c")" != 1 ]; then
	bad "rm_main.c does not call RM_MD5_ViewEnd() once, after the view's two draw paths"
fi
# each draw takes the ring's room right after its own is given back: the model's (0), then the shadow's (1) (FIX357)
if [ "$(awk '/RM_MD5_Release\(currententity, [01]\);/ { r = NR; w = /, 0\)/ ? "m" : "s" }
	/rmb_draw_alias\(|!R_DrawAliasShadow\(/ { n++; if (r && (NR - r <= 2)) ok = ok (/!R_DrawAliasShadow/ ? "S" : "M") w; r = 0 }
	END { print n, ok }' "$rm_dir/rm_mesh.c")" != "4 MmSs" ]; then
	bad "rm_mesh.c does not call RM_MD5_Release with its own room right before each of its two alias draws"
fi
# TASK424: the glow's draw is the fourth and holds no room of its own: it asks the ring for its bytes, gives them back
# and draws at once, so it never takes room that is held for another draw, and without room it is left out
if [ "$(awk '/if \(glow && rmb_ring_hold\(room\)\)/ { h = NR } /rmb_ring_release\(room\);/ { if (h && (NR - h <= 4)) g = NR }
	/rmb_draw_alias\(s_verts, \(unsigned\)nv, s_idx, \(unsigned long\)ni, &g, mvp, &view->vp\);/ { n++; if (g && (NR - g <= 8)) ok = 1 }
	END { print n + 0, ok + 0 }' "$rm_dir/rm_mesh.c")" != "1 1" ]; then
	bad "rm_mesh.c does not ask the ring for the room of the glow's draw right before that draw"
fi
for pin in "rm_mesh.c|md5 = RM_MD5_Pick(currententity, currentmodel, &md5skin);" \
	"rm_rtscene.c|RM_RT_Skin(&fd->entities[inst[i].ent], &lerps[nl++], mins, maxs);" \
	"rm_rtscene.c|RM_MD5_Scene(e, md5, RM_RT_SkinModel(e->model, md5), l, mins, maxs);" \
	"rm_mesh.c|RM_MD5_Factors(currententity->flags, currententity->frame, currententity->oldframe, currententity->origin," \
	"rm_rtscene.c|rmb_rt_model_free(rt_amodels[i].skin);" \
	"rm_rtscene.c|rt_amodels[i].mid = rt_amodels[i].skin = 0;" \
	"rm_mesh.c|RM_MD5_Release(currententity, 0);" \
	"rm_mesh.c|RM_MD5_Release(currententity, 1);" \
	"rm_mesh.c|return rm_alias_glow(flags, r_newrefdef.rdflags, R_BloomLook(), r_md5_glow ? r_md5_glow->value : 0.0f);" \
	"rm_main.c|return mtl_bloom_look(rm_presentation == RM_PRES_ENHANCED, rm_presentation == RM_PRES_RTPRIMARY," \
	"rm_main.c|rm_presentation == RM_PRES_RETRO, rm_rtfx_wanted());" \
	"rmb_encode.m|rm_ring_hold(&ring, &ring_held, n, RMB_RING_KEEP);" \
	"rmb_encode.m|rm_ring_release(&ring, &ring_held, n);" \
	"rmb_encode.m|ring_held = 0;" \
	"rmb_rt.m|rmb_rt_skin_buffer((int)(fno % RMB_FRAMES_IN_FLIGHT));" \
	"rmb_rt.m|rmb_rt_prim(m->frames ? ent[i]->verts : skin_buf[slot], m->frames ? 0 : (NSUInteger)l->skin,"; do
	[ "$(grep -cF -- "${pin#*|}" "$rm_dir/${pin%%|*}")" = 1 ] || bad "${pin%%|*} does not hold '${pin#*|}' once"
done
seg 2.5 "; MD5 models ${md5:-host test}, $md5_mut line mutants refused"

# the pure part of the G-buffer (RT2, TASK54): rm_gbuf.c and common/mtl_gbuf_math.h, with rm_pure.c for the alias stream
gb=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_gbuf_test" tests/metal/rm_gbuf_test.c \
	"$rm_dir/rm_gbuf.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
	src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_gbuf_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_gbuf_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_gbuf_test.c failed"
else
	gb=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_gbuf_test: //')
	case $gb in *", 0 failed") ;; *) bad "tests/metal/rm_gbuf_test.c printed no result line"; gb="";; esac
fi
seg 3 "; G-buffer ${gb:-host test}"

# TASK449: the rule of a screen's glass: mtl_gb_screen, mtl_gb_screen_lit and mtl_gb_screen_in of
# common/mtl_gbuf_math.h, the glass's region in common/mtl_iq_math.h, and rm_screens.c with its table.
# tests/unit/test_rm_screens.c, which `make test` runs with the suite, is built here alone over a copy of what it
# reads, with a runner of a few lines, and each mutant of the rule must fail it by the check that is its own.
scr=""
scr_mutants=0
scr_root=${tmp:?}/scr
mkdir -p "$scr_root/tests/unit" "$scr_root/src/client/refresh/files" "$scr_root/src/client/refresh/metal" "$scr_root/src/common"
if ! { cp tests/unit/test.h tests/unit/test_rm_screens.c "$scr_root/tests/unit/" &&
	cp -R "$rm_dir/common" "$rm_dir/header" "$scr_root/src/client/refresh/metal/" &&
	cp "$rm_dir/rm_screens.c" "$scr_root/src/client/refresh/metal/" &&
	cp src/client/refresh/files/imgsize.h "$scr_root/src/client/refresh/files/" &&
	cp -R src/common/header "$scr_root/src/common/"; }; then
	bad "the screens' test and what it reads could not be copied"
fi
cat > "$scr_root/run.c" <<'EOF'
/* the runner of tests/unit/test.h in a few lines: every test, a line for each check that fails and for each test that did */
#include <stdarg.h>
#include <stdio.h>
#include "tests/unit/test.h"
static t_case_t *cases;
static jmp_buf out;
static int failed, now;
void t_register(t_case_t *tc) { tc->next = cases; cases = tc; }
void t_abort_test(void) { longjmp(out, 1); }
void
t_fail(const char *file, int line, const char *fmt, ...)
{
	va_list ap;

	now = 1;
	printf("%s:%d: ", file, line);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
}
int
main(void)
{
	t_case_t *c;
	int n = 0;

	for (c = cases; c; c = c->next)
	{
		now = 0;
		n++;
		if (!setjmp(out))
		{
			c->fn();
		}
		if (now)
		{
			failed++;
			printf("not ok %s\n", c->name);
		}
	}
	printf("rm_screens: %d tests, %d failed\n", n, failed);
	return failed != 0;
}
EOF
scr_build() { # the copy's test, built: 0 when it compiled; its messages in cc.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$scr_root" -o "$scr_root/t" "$scr_root/run.c" \
		"$scr_root/tests/unit/test_rm_screens.c" "$scr_root/src/client/refresh/metal/rm_screens.c" -lm > "${tmp:?}/cc.out" 2>&1
}
if ! scr_build; then
	cat "${tmp:?}/cc.out"
	bad "tests/unit/test_rm_screens.c does not compile alone"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "$scr_root/t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/unit/test_rm_screens.c failed"
else
	scr=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_screens: //')
	case $scr in [1-9]*" tests, 0 failed") ;; *) bad "tests/unit/test_rm_screens.c printed no result line"; scr="";; esac
fi
if [ -n "$scr" ] && [ "$mskip" != 1 ]; then
	for sm in glass-a-hole glass-warm trace-gone glass-lit display-flat display-past-white frame-is-glass no-repeat \
		glass-lit-by-the-room glass-no-region header-unchecked size-unchecked sum-unchecked any-picture \
		no-screen-mark light-outside; do
		# the file, and the check that refuses it
		case $sm in
			glass-a-hole) sf=common/mtl_gbuf_math.h sline='check failed: c.b >= 4.0f / 255.0f' ;;
			glass-warm) sf=common/mtl_gbuf_math.h sline='check failed: (c.b > c.g) && (c.g > c.r)' ;;
			trace-gone) sf=common/mtl_gbuf_math.h sline='check failed: mtl_gb_screen(t_texel(54, 38, 22)).b > mtl_gb_screen(t_texel(8, 4, 2)).b + 4.0f / 255.0f' ;;
			glass-lit) sf=common/mtl_gbuf_math.h sline='check failed: t_max(c) <= 0.07f' ;;
			display-flat) sf=common/mtl_gbuf_math.h sline='check failed: lit.r / dim.r > 174.0f / 102.0f * 1.2f' ;;
			display-past-white) sf=common/mtl_gbuf_math.h sline='check failed: (top.r <= 1.000001f) && (top.r > 0.95f)' ;;
			frame-is-glass) sf=common/mtl_gbuf_math.h sline='check failed: !mtl_gb_screen_in(u0, v0 - tv, a[0], a[1], b[0], b[1])' ;;
			no-repeat) sf=common/mtl_gbuf_math.h sline='check failed: mtl_gb_screen_in(u0 + 3.0f, v1 - 2.0f, a[0], a[1], b[0], b[1])' ;;
			glass-lit-by-the-room) sf=common/mtl_gbuf_math.h sline='&c and &glass differ in the first 16 bytes' ;;
			glass-no-region) sf=common/mtl_iq_math.h sline='(int)mtl_iq_region(MTL_GB_MAT_GLASS, 0u) == MTL_GB_MAT_WORLD: got 0, want 1' ;;
			header-unchecked) sf=rm_screens.c sline='check failed: rm_screen_header(row, file, s->size) == NULL' ;;
			size-unchecked) sf=rm_screens.c sline='check failed: rm_screen_header(row, file, s->size) == NULL' ;;
			sum-unchecked) sf=rm_screens.c sline='check failed: !rm_screen_listed(path, s->size, s->sum + 1)' ;;
			any-picture) sf=rm_screens.c sline='check failed: !rm_screen_same(row, rgba, s->w, s->h, texels, palette)' ;;
			no-screen-mark) sf=rm_screens.c sline='d.on == MTL_GB_SCREEN: got 1, want 2' ;;
			light-outside) sf=rm_screens.c sline='check failed: !px[0] && !px[1] && !px[2]' ;;
		esac
		case $sm in
			glass-a-hole) sed 's/^#define MTL_GB_SCREEN_GLASS_B 0\.018f$/#define MTL_GB_SCREEN_GLASS_B 0.0f/' ;;
			glass-warm) sed 's/^#define MTL_GB_SCREEN_GLASS_R 0\.012f$/#define MTL_GB_SCREEN_GLASS_R 0.024f/' ;;
			trace-gone) sed 's/^#define MTL_GB_SCREEN_TRACE 0\.2f$/#define MTL_GB_SCREEN_TRACE 0.0f/' ;;
			glass-lit) sed 's/^#define MTL_GB_SCREEN_LO 0\.26f$/#define MTL_GB_SCREEN_LO 0.0f/' ;;
			display-flat) sed 's/^#define MTL_GB_SCREEN_CURVE 0\.6f$/#define MTL_GB_SCREEN_CURVE 0.0f/' ;;
			display-past-white) sed 's|gain = (m \* gain > 1\.0f) ? (1\.0f / m) : gain;|gain = (m * gain > 9.0f) ? (1.0f / m) : gain;|' ;;
			frame-is-glass) sed 's/return (u >= x0) && (u < x1) && (v >= y0) && (v < y1);/return (u >= x0) \&\& (u < x1) \&\& (v >= 0.0f * y0) \&\& (v < 1.0f + y1);/' ;;
			no-repeat) sed 's/^	u -= MTL_FLOOR(u);$/	u -= 0.0f * MTL_FLOOR(u);/' ;;
			glass-lit-by-the-room) sed 's/^#define MTL_GB_MAT_GLASS 6\([^0-9].*\)\{0,1\}$/#define MTL_GB_MAT_GLASS MTL_GB_MAT_WORLD/' ;;
			glass-no-region) sed 's/^	if (material == MTL_GB_MAT_GLASS)$/	if (material == MTL_GB_MAT_GLASS + 7)/' ;;
			header-unchecked) sed 's/!IMGSIZE_BodyFits(len, (int64_t)ofs, s->w, s->h, 1))$/!IMGSIZE_BodyFits(len + 0x7fffffff, 1 + 0 * (int64_t)ofs, s->w, s->h, 1))/' ;;
			size-unchecked) sed 's/(screen_le32(b + WAL_HEIGHT) != (unsigned long)s->h) ||$/(screen_le32(b + WAL_HEIGHT) == 0xfffffffful) ||/' ;;
			sum-unchecked) sed 's/return s && (s->size == size) && (s->sum == sum);/return s \&\& (s->size == size) \&\& ((s->sum == sum) || 1);/' ;;
			any-picture) sed 's/<= RM_DETAIL_APART;$/<= RM_DETAIL_APART * 1000.0;/' ;;
			no-screen-mark) sed 's/^	d->on = MTL_GB_SCREEN;$/	d->on = 1;/' ;;
			light-outside) sed 's/^			float lit = 0\.0f;$/			float lit = 1.0f;/' ;;
		esac < "$rm_dir/$sf" > "$scr_root/src/client/refresh/metal/$sf"
		if cmp -s "$rm_dir/$sf" "$scr_root/src/client/refresh/metal/$sf"; then
			bad "the screens' mutant ($sm) changed nothing"
		elif ! scr_build; then
			cat "${tmp:?}/cc.out"
			bad "the screens' mutant ($sm) does not compile"
		elif "$scr_root/t" > "${tmp:?}/out" 2>&1; then
			bad "tests/unit/test_rm_screens.c passes the screens' mutant ($sm)"
		elif ! grep -qF -- "$sline" "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "tests/unit/test_rm_screens.c refuses the screens' mutant ($sm) for another reason"
		else
			scr_mutants=$((scr_mutants + 1))
		fi
		cp "$rm_dir/$sf" "$scr_root/src/client/refresh/metal/$sf"
	done
fi
seg 3.1 "; screens ${scr:-host test}, $scr_mutants mutants refused"

# TASK452: the display of a screen, sharp: rm_displays.c, which makes the larger picture, and the rule that
# rm_gbuf.metal shares (common/mtl_display_math.h). tests/unit/test_rm_displays.c, which `make test` runs with the
# suite, is built alone as the screens' test above, in the same copy, and each mutant must fail it by its own check.
dsp=""
dsp_mutants=0
if ! { cp tests/unit/test_rm_displays.c "$scr_root/tests/unit/" && cp "$rm_dir/rm_displays.c" "$scr_root/src/client/refresh/metal/" &&
	sed 's/rm_screens: %d tests/rm_displays: %d tests/' "$scr_root/run.c" > "$scr_root/run452.c"; }; then
	bad "the displays' test and what it reads could not be copied"
fi
dsp_build() { # the copy's test, built: 0 when it compiled; its messages in cc.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$scr_root" -o "$scr_root/t452" "$scr_root/run452.c" \
		"$scr_root/tests/unit/test_rm_displays.c" "$scr_root/src/client/refresh/metal/rm_displays.c" \
		"$scr_root/src/client/refresh/metal/rm_screens.c" -lm > "${tmp:?}/cc.out" 2>&1
}
if ! dsp_build; then
	cat "${tmp:?}/cc.out"
	bad "tests/unit/test_rm_displays.c does not compile alone"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "$scr_root/t452" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/unit/test_rm_displays.c failed"
else
	dsp=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_displays: //')
	case $dsp in [1-9]*" tests, 0 failed") ;; *) bad "tests/unit/test_rm_displays.c printed no result line"; dsp="";; esac
fi
if [ -n "$dsp" ] && [ "$mskip" != 1 ]; then
	for dm in far-still-sharp scaler-not-counted raster-beats letter-by-content word-is-a-bar stairs-stay edge-moves glare-is-lit \
		faint-line-hard dim-edge-soft dead-by-frame no-dead-spot letters-touch no-glow told-the-wrong-place frame-bleeds \
		light-is-lost no-band strokes-as-dim-as-the-ink both-are-seen raster-takes-light soft-is-outlined; do
		# the file, and the check that refuses it
		case $dm in
			far-still-sharp) df=common/mtl_display_math.h dline='check failed: mtl_display_sharp(0.4f, 0.4f) == 0.0f' ;;
			scaler-not-counted) df=common/mtl_display_math.h dline='check failed: mtl_display_frame(0.4f, 0.5f) == 0.2f' ;;
			raster-beats) df=common/mtl_display_math.h dline='required: mtl_display_raster(v, 1.0f / (MTL_DISPLAY_LINES * 2.0f)) == 1.0f' ;;
			letter-by-content) df=rm_displays.c dline='check failed: t_word(&p, 5, 8, 6, 1, 1, T_INK) == 0' ;;
			word-is-a-bar) df=rm_displays.c dline='check failed: t_stroke_share(&p, 5, 8, 6, 1) < 0.6f' ;;
			stairs-stay) df=rm_displays.c dline='check failed: stair <= K / 4' ;;
			edge-moves) df=rm_displays.c dline='required: in == (x < 3 * K)' ;;
			glare-is-lit) df=header/rm_detail.h dline='check failed: t_is(t_px(&p, 29, 16, 15, 8), T_BAR)' ;;
			faint-line-hard) df=rm_displays.c dline='check failed: soft >= 3' ;;
			dim-edge-soft) df=rm_displays.c dline='check failed: t_is(t_px(&p, 30, 22, 15, 8), T_DIM)' ;;
			dead-by-frame) df=rm_displays.c dline='a.rgba and b.rgba differ in the first' ;;
			no-dead-spot) df=rm_displays.c dline='check failed: dead >= 2 * 16' ;;
			letters-touch) df=rm_displays.c dline='check failed: edge == 0' ;;
			no-glow) df=header/rm_detail.h dline='check failed: halo * 2 >= lit' ;;
			told-the-wrong-place) df=rm_displays.c dline='check failed: (d.size[0] == (float)x0) && (d.size[1] == (float)y0)' ;;
			frame-bleeds) df=rm_displays.c dline='check failed: t_is(t_px(&p, 30, 8, 8, 0), T_BLACK)' ;;
			light-is-lost) df=header/rm_detail.h dline='check failed: (bright >= 0.9f) && (bright <= 1.1f)' ;;
			no-band) df=rm_displays.c dline='check failed: (bright >= 0.9f) && (bright <= 1.1f)' ;;
			strokes-as-dim-as-the-ink) df=rm_displays.c dline='check failed: top > t_shown(T_INK2)[0] * 5 / 4' ;;
			both-are-seen) df=common/mtl_display_math.h dline='check failed: mtl_display_sharp(0.2f, 0.4f) == 1.0f' ;;
			raster-takes-light) df=common/mtl_display_math.h dline='check failed: fabsf(sum / (float)n - 1.0f) < 0.002f' ;;
			soft-is-outlined) df=rm_displays.c dline='check failed: between >= p.k / 2' ;;
		esac
		case $dm in
			far-still-sharp) sed 's/^#define MTL_DISPLAY_STROKE 1\.5f$/#define MTL_DISPLAY_STROKE 0.2f/' ;;
			scaler-not-counted) sed 's/^	return texels \* (((view > 0\.0f) && (view < 1\.0f)) ? view : 1\.0f);$/	return texels * (((view > 0.0f) \&\& (view < 0.25f)) ? view : 1.0f);/' ;;
			raster-beats) sed 's/^#define MTL_DISPLAY_RASTER_NONE 0\.0833333f$/#define MTL_DISPLAY_RASTER_NONE 0.6f/' ;;
			letter-by-content) sed 's/const int glyph = rm_display_glyph(cx, ly, wide < st->cw);/const int glyph = rm_display_glyph(cx + p->texels[ly * p->s->w + cx], ly, wide < st->cw);/' ;;
			word-is-a-bar) sed 's/^	nstrips = rm_display_strips(row, &strips);$/	nstrips = 0 * rm_display_strips(row, \&strips);/' ;;
			stairs-stay) sed 's/const int rule = t < times - RM_DISPLAY_TOOTH;/const int rule = 0;/' ;;
			edge-moves) sed 's/out\[0\] = (rule && (c == a) && (c != d) && (a != b)) ? a : p;/out[0] = (rule \&\& (c != d)) ? c : p;/' ;;
			glare-is-lit) sed 's/^#define RM_DISPLAY_LIT 36$/#define RM_DISPLAY_LIT 8/' ;;
			faint-line-hard) sed 's/^			if (lit == 1)$/			if (lit == 3)/' ;;
			dim-edge-soft) sed 's/^						lit = 1;$/						lit = 0;/' ;;
			dead-by-frame) sed 's/display_hash(n, (unsigned)(w \* 31 + h));/display_hash(n + (unsigned)row, (unsigned)(w * 31 + h));/' ;;
			no-dead-spot) sed 's|^	spots = (unsigned)((x1 - x0) \* (y1 - y0)) / RM_DISPLAY_DEAD;$|	spots = 0;|' ;;
			letters-touch) sed 's/const float bx = half + 0\.5f + 0\.07f \* w, by = half + 0\.5f + 0\.04f \* h;/const float bx = 0.0f * w, by = half + 0.5f + 0.04f * h;/' ;;
			no-glow) sed 's/^#define RM_DISPLAY_GLOW 0\.35f /#define RM_DISPLAY_GLOW 0.0f /' ;;
			told-the-wrong-place) sed 's/^	d->size\[0\] = (float)x0;$/	d->size[0] = 0.0f;/' ;;
			frame-bleeds) sed 's/ && (p\.kind\[at\] & KIND_GLASS) && !(p\.kind\[at\] & KIND_TEXT))$/ \&\& !(p.kind[at] \& KIND_TEXT))/' ;;
			light-is-lost) sed 's/^#define RM_DISPLAY_LIGHT 1\.0f /#define RM_DISPLAY_LIGHT 0.61f /' ;;
			no-band) sed 's/^				band = (band > 0\.0f) ? ((band < RM_DISPLAY_BAND \* stroke) ? band : RM_DISPLAY_BAND \* stroke) : 0\.0f;$/				band = 0.0f * band;/' ;;
			strokes-as-dim-as-the-ink) sed 's/^				stroke = (stroke < 1\.0f) ? stroke : 1\.0f;$/				stroke = (stroke < most) ? stroke : most;/' ;;
			both-are-seen) sed 's/^#define MTL_DISPLAY_HAND 0\.25f$/#define MTL_DISPLAY_HAND 1.4f/' ;;
			raster-takes-light) sed 's/^	return 1\.0f - depth \* 0\.5f \* MTL_SIN(/	return 1.0f - 0.5f * depth - depth * 0.5f * MTL_SIN(/' ;;
			soft-is-outlined) sed 's/ && !rm_display_soft(row)) ? rm_display_lit(/ \&\& !(0 * rm_display_soft(row))) ? rm_display_lit(/' ;;
		esac < "$rm_dir/$df" > "$scr_root/src/client/refresh/metal/$df"
		if cmp -s "$rm_dir/$df" "$scr_root/src/client/refresh/metal/$df"; then
			bad "the displays' mutant ($dm) changed nothing"
		elif ! dsp_build; then
			cat "${tmp:?}/cc.out"
			bad "the displays' mutant ($dm) does not compile"
		elif "$scr_root/t452" > "${tmp:?}/out" 2>&1; then
			bad "tests/unit/test_rm_displays.c passes the displays' mutant ($dm)"
		elif ! grep -qF -- "$dline" "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "tests/unit/test_rm_displays.c refuses the displays' mutant ($dm) for another reason"
		else
			dsp_mutants=$((dsp_mutants + 1))
		fi
		cp "$rm_dir/$df" "$scr_root/src/client/refresh/metal/$df"
	done
fi
seg 3.15 "; displays ${dsp:-host test}, $dsp_mutants mutants refused"
# TASK429, second part: the walls with detail, every row of the table in rm_detail.c, and the worked shape of most of
# them: rm_relief.c, which makes it, and the rule that rm_gbuf.metal shares (common/mtl_relief_math.h).
# tests/unit/test_rm_relief.c, which `make test` runs with the suite, is built alone as the screens' test above, in
# the same copy, and each mutant must fail it by its own check.
rel=""
rel_mutants=0
if ! { cp tests/unit/test_rm_relief.c "$scr_root/tests/unit/" &&
	cp "$rm_dir/rm_detail.c" "$rm_dir/rm_relief.c" "$scr_root/src/client/refresh/metal/" &&
	cp src/client/refresh/files/md5.h "$scr_root/src/client/refresh/files/" &&
	sed -e 's/rm_screens: %d tests/rm_relief: %d tests/' -e 's/^#include <stdio.h>$/&\
#include <stdlib.h>\
#include <string.h>/' \
		-e 's/^		now = 0;$/		if (getenv("T_LEAVE") \&\& strstr(getenv("T_LEAVE"), c->name)) { continue; }\
&/' "$scr_root/run.c" > "$scr_root/run429.c"; }; then
	bad "the worked walls' test and what it reads could not be copied"
fi
rel_build() { # the copy's test, built: 0 when it compiled; its messages in cc.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$scr_root" -O2 -o "$scr_root/t429" "$scr_root/run429.c" \
		"$scr_root/tests/unit/test_rm_relief.c" "$scr_root/src/client/refresh/metal/rm_detail.c" \
		"$scr_root/src/client/refresh/metal/rm_relief.c" -lm > "${tmp:?}/cc.out" 2>&1
}
if ! rel_build; then
	cat "${tmp:?}/cc.out"
	bad "tests/unit/test_rm_relief.c does not compile alone"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "$scr_root/t429" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/unit/test_rm_relief.c failed"
else
	rel=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_relief: //')
	case $rel in [1-9]*" tests, 0 failed") ;; *) bad "tests/unit/test_rm_relief.c printed no result line"; rel="";; esac
fi
# a line a mutant: its name ~ the file ~ what sed does ~ the check that refuses it. The slow test, which makes every
# wall twice, is left out for them: none of them is refused by it. So is the one of the means, but for those it refuses
if [ -n "$rel" ] && [ "$mskip" != 1 ]; then
	while IFS='~' read -r em ef sed_it eline; do
		rel_slow="rm_relief_every_wall_is_made_from_both_pictures rm_relief_every_wall_has_the_mean_of_its_picture"
		case $eline in *"game[k]"*) rel_slow=${rel_slow% *} ;; esac
		sed "$sed_it" "$rm_dir/$ef" > "$scr_root/src/client/refresh/metal/$ef"
		if cmp -s "$rm_dir/$ef" "$scr_root/src/client/refresh/metal/$ef"; then
			bad "the worked walls' mutant ($em) changed nothing"
		elif ! rel_build; then
			cat "${tmp:?}/cc.out"
			bad "the worked walls' mutant ($em) does not compile"
		elif T_LEAVE="$rel_slow" "$scr_root/t429" > "${tmp:?}/out" 2>&1; then
			bad "tests/unit/test_rm_relief.c passes the worked walls' mutant ($em)"
		elif ! grep -qF -- "$eline" "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "tests/unit/test_rm_relief.c refuses the worked walls' mutant ($em) for another reason"
		else
			rel_mutants=$((rel_mutants + 1))
		fi
		cp "$rm_dir/$ef" "$scr_root/src/client/refresh/metal/$ef"
	done <<'EOF'
rivet-33-first~rm_detail.c~s/^static const detail_at_t metal2_1_rivets\[\] = {$/&{ 5.0f, 5.0f }, { 5.0f, 6.0f }, { 5.0f, 7.0f }, { 5.0f, 8.0f },/~check failed: row.nrivets <= RM_DETAIL_RIVETS
rivet-33-last~rm_detail.c~s/^static const detail_at_t metal2_4_rivets\[\] = {$/&{ 5.0f, 5.0f }, { 5.0f, 6.0f }, { 5.0f, 7.0f }, { 5.0f, 8.0f }, { 5.0f, 9.0f }, { 5.0f, 10.0f }, { 5.0f, 11.0f }, { 5.0f, 12.0f }, { 5.0f, 13.0f }, { 5.0f, 14.0f },/~check failed: row.nrivets <= RM_DETAIL_RIVETS
rivet-off-the-plate~rm_detail.c~s/{ 117\.4f, 107\.6f },/{ 129.4f, 107.6f },/~(d.rivets[k][0] < d.size[0])
wrong-size~rm_detail.c~s/{ "e2u3\/lead1_2", 10980, /{ "e2u3\/lead1_2", 21860, /~check failed: row.size == 100 + row.w * row.h * 85L / 64
off-is-on~rm_detail.c~s/^	d->on = d->on ? MTL_RELIEF_ON : 0;$/	d->on = MTL_RELIEF_ON;/~check failed: d.on == 0
first-wall-changed~rm_detail.c~s/^		d->worn\[1\] = later ? 1\.0f : 0\.0f;$/		d->worn[1] = (later >= 0) ? 1.0f : 0.0f;/~check failed: d.worn[1] == (i ? 1.0f : 0.0f)
moss-shuffled~rm_detail.c~s/^		d->worn\[0\] = keeps ? 1\.0f : 0\.0f;$/		d->worn[0] = (keeps < 0) ? 1.0f : 0.0f;/~check failed: d.worn[0] == (strcmp(row.name, "e1u1/metal2_4") ? 0.0f : 1.0f)
seam-at-the-edge~rm_relief.c~s/^	const int x0 = (int)floorf((px - round) \* MTL_DETAIL_DENSITY), x1 = /	const int x0 = (px < 1.0f) ? 0 : (int)floorf((px - round) * MTL_DETAIL_DENSITY), x1 = /~check failed: over <= in * 1.05f + 0.001f
too-deep~rm_relief.c~s/^		z\[i\] = (z\[i\] < -r->deep) ? .*$/		z[i] = z[i] * 1.5f;/~required: (a >= -r->deep) && (a <= r->high)
hole-filled~rm_relief.c~s/^	{ RM_RELIEF_FLAT, 1\.9f, -3\.2f, 4\.1f, 3\.2f, -4\.0f, /	{ RM_RELIEF_FLAT, 1.9f, -3.2f, 4.1f, 3.2f, -3.0f, /~check failed: t_at(z, 128, 128, 3.0f + 6.4f * (float)i, 0.5f) < -3.6f
slots-out-of-step~rm_relief.c~s/0\.35f, 10, 1, 6\.4f, 0\.0f }/0.35f, 10, 1, 6.0f, 0.0f }/~check failed: fabsf(t_at(grate, 128, 128, slot, 127.5f) - t_at(plate, 64, 64, own, 0.5f)) < 0.3f
hole-is-lit~common/mtl_relief_math.h~s/(1\.0f - mtl_detail_step(1\.6f, 3\.4f, d))/(1.0f - 0.85f * mtl_detail_step(1.6f, 3.4f, d))/~check failed: mtl_relief_shade(4.0f, 0.0f, 0.0f, 0.0f).light == 0.0f
bars-alike~rm_relief.c~s/0\.3f \* (mtl_detail_rand(own, \([012]\)) - 0\.5f)/0.0f * (mtl_detail_rand(own, \1) - 0.5f)/~check failed: most - least > 0.1f
grooves-elsewhere~rm_relief.c~s/{ RM_RELIEF_NET, 8\.4f, /{ RM_RELIEF_NET, 0.4f, /~check failed: plate / (float)n - groove / (float)n > 0.25f
bolt-stays-painted~rm_relief.c~s/^		most = (in > most) ? in : most;$/		most = 0.0f * in;/~check failed: abs(bolt[0] - far[0]) < 25
no-ring~rm_relief.c~s/^	if (r->collar > 0\.0f)$/	if (r->collar > 9.0f)/~check failed: t_at(z, 128, 128, 10.4f + 3.2f, 43.2f) - t_at(z, 128, 128, 10.4f + 7.0f, 43.2f) > 0.2f
folds-inside-out~rm_relief.c~s/^		const float v = 2\.2f \* (light/		const float v = -2.2f * (light/~check failed: t_at(z, 64, 128, 6.8f
glares~rm_relief.c~s/^#define RM_RELIEF_MORE 1\.0f$/#define RM_RELIEF_MORE 4.0f/~check failed: (most <= 138) && (most >= 50)
grate-too-dark~rm_relief.c~s/^#define RM_RELIEF_LIFT 1\.8f$/#define RM_RELIEF_LIFT 1.0f/~check failed: fabsf(mean[k] - game[k]) < 4.0f
floor-a-chessboard~common/mtl_relief_math.h~s/^#define MTL_RELIEF_TONE 0\.025f$/#define MTL_RELIEF_TONE 0.19f/~check failed: (i == 0) || (fabsf(panel[k] - game[k]) < 4.0f)
floor-plates-of-rust~common/mtl_relief_math.h~s/^#define MTL_RELIEF_SHARE 0\.04f$/#define MTL_RELIEF_SHARE 0.27f/~required: (fabsf(o.share) <= 0.0401f)
first-wall-even~common/mtl_relief_math.h~s/^	if (!later)$/	if (later < 0)/~required: (first.share == 0.3f - 0.55f * mtl_detail_rand(panel, 3))
slant-unbounded~common/mtl_relief_math.h~s/^	return (facing > 0\.25f) ? /	return (facing > 0.001f) ? /~check failed: mtl_relief_slant(0.01f) == 4.0f
rust-is-moss~common/mtl_relief_math.h~s/mtl_detail_step(0\.86f, 0\.98f, g \/ all)/mtl_detail_step(0.3f, 0.4f, g \/ all)/~check failed: mtl_relief_moss(0.35f, 0.18f, 0.07f) == 0.0f
half-slot-alone~rm_relief.c~s/{ RM_RELIEF_FLAT, -2\.9f, 1\.6f, 2\.9f, 4\.0f, /{ RM_RELIEF_FLAT, 0.1f, 1.6f, 2.9f, 4.0f, /~check failed: (t_at(z, w, w, 0.5f, slot) < -3.6f)
last-bar-missing~rm_relief.c~s/^	{ RM_RELIEF_RIB, 5\.8f, 4\.0f, 59\.0f, 7\.9f, 0\.3f, -1\.1f, 0\.3f, 1, 10, /	{ RM_RELIEF_RIB, 5.8f, 4.0f, 59.0f, 7.9f, 0.3f, -1.1f, 0.3f, 1, 9, /~check failed: t_at(z, 64, 64, 32.0f, 5.9f + 6.45f * (float)i) > 0.0f
stone-without-faces~rm_relief.c~s/0\.6f \* relief_face(low, t->cell\[0\], w, h, 16, /0.0f * relief_face(low, t->cell[0], w, h, 16, /;s/0\.25f \* relief_face(low, t->cell\[1\], w, h, 8, /0.0f * relief_face(low, t->cell[1], w, h, 8, /~check failed: edges > n / 100
stone-is-steel~rm_relief.c~s/0\.0f, 0\.0f, MTL_RELIEF_STONE, /0.0f, 0.0f, 1, /~check failed: rm_relief(RM_RELIEF_ROCKS19_1)->whole == MTL_RELIEF_STONE
no-shade-beside~rm_relief.c~s/^#define RM_RELIEF_SHADOW 0\.75f$/#define RM_RELIEF_SHADOW 0.0f/~check failed: under < open * 0.9f
light-from-below~rm_relief.c~s/^	static const float part\[8\] = { 2\.0f, 2\.0f, 2\.0f, 1\.0f, 1\.0f, 0\.5f, 0\.5f, 0\.5f };$/	static const float part[8] = { 0.1f, 0.1f, 0.1f, 1.0f, 1.0f, 4.0f, 4.0f, 4.0f };/~check failed: under < over
moss-everywhere~rm_relief.c~s/^			moss = fall > 0\.2f - wet;$/			moss = fall > -99.0f - wet;/~check failed: upper * 4 < lower
moss-gone~rm_relief.c~s/^			moss = fall > 0\.2f - wet;$/			moss = fall > 99.0f - wet;/~check failed: lower > 200
EOF
fi
seg 3.17 "; worked walls ${rel:-host test}, $rel_mutants mutants refused"
# TASK455: the light that a screen gives: rm_screenlight.c, which the first of the two tests calls, and
# rm_screenlightscene.c, which the second includes whole (T_SCREENLIGHT_SCENE names the copy). `make test` runs both
# with the suite; here they are built alone with the runner of the screens' test, and each mutant, a copy of one of
# the two files, must fail them by the check that is its own.
scl=""
scl_mutants=0
scl_dir=${tmp:?}/scl
mkdir -p "$scl_dir"
scl_build() { # <rm_screenlight.c> <rm_screenlightscene.c>: both tests built over them; the compiler's messages in cc.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' "-DT_SCREENLIGHT_SCENE=\"$2\"" -I"$rm_dir" -I"$scr_root" \
		-o "$scl_dir/t" "$scr_root/run.c" tests/unit/test_rm_screenlight.c tests/unit/test_rm_screenlightscene.c \
		"$1" "$rm_dir/rm_screens.c" "$rm_dir/rm_detail.c" "$rm_dir/rm_relief.c" -lm > "${tmp:?}/cc.out" 2>&1
}
scl_scene=$(cd "$rm_dir" && pwd -P)/rm_screenlightscene.c
if ! scl_build "$rm_dir/rm_screenlight.c" "$scl_scene"; then
	cat "${tmp:?}/cc.out"
	bad "the tests of the screens' light do not compile alone"
elif ! "$scl_dir/t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "the tests of the screens' light failed"
else
	scl=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_screens: //')
	case $scl in [1-9]*" tests, 0 failed") ;; *) bad "the tests of the screens' light printed no result line"; scl="";; esac
fi
# a line a mutant: its name ~ the file ~ what sed does ~ the check that refuses it
if [ -n "$scl" ] && [ "$mskip" != 1 ]; then
	while IFS='~' read -r sm sf sed_it sline; do
		sed "$sed_it" "$rm_dir/$sf.c" > "$scl_dir/$sf.c"
		scl_a=$rm_dir/rm_screenlight.c scl_b=$scl_scene
		case $sf in
			rm_screenlight) scl_a=$scl_dir/$sf.c ;;
			rm_screenlightscene) scl_b=$scl_dir/$sf.c ;;
		esac
		if cmp -s "$rm_dir/$sf.c" "$scl_dir/$sf.c"; then
			bad "the mutant of the screens' light ($sm) changed nothing"
		elif ! scl_build "$scl_a" "$scl_b"; then
			cat "${tmp:?}/cc.out"
			bad "the mutant of the screens' light ($sm) does not compile"
		elif "$scl_dir/t" > "${tmp:?}/out" 2>&1; then
			bad "the tests of the screens' light pass a mutant ($sm)"
		elif ! grep -qF -- "$sline" "${tmp:?}/out"; then
			cat "${tmp:?}/out"
			bad "the tests of the screens' light refuse a mutant ($sm) for another reason"
		else
			scl_mutants=$((scl_mutants + 1))
		fi
	done <<'EOF'
dark-glass-glows~rm_screenlight~s/sum\[0\] += t\.r \* lit;/sum[0] += t.r;/~check failed: !rm_screenlight_glow(row, t_pic, (const unsigned *)t_pal, c)
no-frame-light~rm_screenlight~s/{ 32\.0f, 6\.0f, 44\.0f, 4\.0f },/{ 32.0f, 6.0f, 44.0f, 0.1f },/~check failed: (frame > 0.2f) && (frame < 0.6f)
no-floor-light~rm_screenlight~s/{ 96\.0f, 12\.0f, 104\.0f, 2\.3f },/{ 96.0f, 12.0f, 104.0f, 0.1f },/~check failed: (floor > 0.03f) && (floor < 0.3f)
room-aglow~rm_screenlight~s/{ 96\.0f, 12\.0f, 104\.0f, 2\.3f },/{ 96.0f, 12.0f, 300.0f, 2.3f },/~t_lit(n, 32, -130, 40, 0, 1, 0) == 0.0f
behind-the-glass~rm_screenlight~s/mid\[k\] + n\[k\] \* kind->front/mid[k] - n[k] * kind->front/~check failed: (t_l[i].pos[1] < -3.0f) && (t_l[i].pos[1] > -16.0f)
large-is-a-lamp~rm_screenlight~s/area \/ sqrtf(whole)/area \/ SL_SIZE + 0.0f * whole/~check failed: (large > small) && (large < 2.5f * small)
pane-not-cut~rm_screenlight~s/(y + 1) \/ (float)v, -1\.0f, b)/(y + 9) \/ (float)v, -1.0f, b)/~check failed: (fabsf(across - 32.0f) < 0.01f) && (fabsf(up - (64.0f - 31.5f)) < 0.01f)
past-the-room~rm_screenlight~s/if (n >= cap)/if (n > cap)/~n == RM_SCREENLIGHT_MAX: got 513, want 512
style-of-a-light~rm_screenlight~s/l\[i\]\.color\[3\] != (float)s/l[i].color[3] != (float)-s/~s == 253: got 255, want 253
blink-jumps~rm_screenlight~s/part = (part < 1\.0f) ? .*/part = 1.0f;/~check failed: (was < 0.0f) || (fabsf(c[0] - was) < 0.25f * 0.4f)
counted-twice~rm_screenlightscene~s/(SURF_LIGHT | SURF_SKY/(SURF_SKY/~RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD) > 0 == faces[i].lit: got 1, want 0
dark-one-lights~rm_screenlightscene~s/style = lit ? /style = (lit | 1) ? /~RM_ScreenLight_Gather(&t_model, t_l, 0, RM_RTDIR_MAX_UPLOAD) > 0 == faces[i].lit: got 1, want 0
with-the-exposure~rm_screenlightscene~s/SCREENLIGHT_MOST) \/ exposure/SCREENLIGHT_MOST)/~check failed: fabsf(styles[3 * s] - (want ? 4.0f * want[0] : 1.0f)) < 1e-5f
off-is-on~rm_screenlightscene~s/SCREENLIGHT_MOST) > 0\.0f/SCREENLIGHT_MOST) > -2.0f/~check failed: !RM_ScreenLight_On()
EOF
fi
seg 3.2 "; the screens' light ${scl:-host test}, $scl_mutants mutants refused"

# the pure part of the dynamic-light shadows (RT3, TASK55): rm_rtshadow.c and common/mtl_rts_math.h,
# held to gl1's falloff and lightmap store (rm_pure.c), with rm_rt.c for the material ids
rts=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_rtshadow_test" tests/metal/rm_rtshadow_test.c \
	"$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
	"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtshadow_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtshadow_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtshadow_test.c failed"
else
	rts=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtshadow_test: //')
	case $rts in *", 0 failed") ;; *) bad "tests/metal/rm_rtshadow_test.c printed no result line"; rts="";; esac
fi
seg 4 "; shadows ${rts:-host test}"

# the pure part of the ambient occlusion (RT5, TASK57): rm_rtao.c and common/mtl_rtao_math.h, with
# rm_rtshadow.c for the view's inverse, rm_rt.c for the instances AO rays test and rm_pure.c
ao=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_rtao_test" tests/metal/rm_rtao_test.c \
	"$rm_dir/rm_rtao.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
	"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtao_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtao_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtao_test.c failed"
else
	ao=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtao_test: //')
	case $ao in *", 0 failed") ;; *) bad "tests/metal/rm_rtao_test.c printed no result line"; ao="";; esac
fi
seg 5 "; AO ${ao:-host test}"

# the temporal accumulation (RT7, TASK59 slices 1 and 1b): rm_rttemporal.c and common/mtl_rtt_math.h,
# the rejection rule, the blend, the resets, the shadows' light set and the histories' one reset
# state; then the same test against mutants of those two files, each of which must compile and fail
# it, while the real files pass; then the kernels' and the back ends' calls, pinned as text.
rtt=""
rtt_tree() { # <dir>: a copy of the test and the two files, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal/header" "$1/src/client/refresh/metal/common" "$1/tests/metal"
	cp "$rm_dir/header/rm_rttemporal.h" "$1/src/client/refresh/metal/header/"
	cp "$rm_dir/common/mtl_rtt_math.h" "$rm_dir/common/mtl_rts_math.h" "$rm_dir/common/mtl_shader_math.h" \
		"$rm_dir/common/mtl_gbuf_math.h" "$1/src/client/refresh/metal/common/"
	cp "$rm_dir/rm_rttemporal.c" "$1/src/client/refresh/metal/"
	cp tests/metal/rm_rttemporal_test.c "$1/tests/metal/"
}
rtt_build() { # <tree>: 0 when the tree's test builds
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -o "$1/t" "$1/tests/metal/rm_rttemporal_test.c" "$1/src/client/refresh/metal/rm_rttemporal.c" -lm \
		> "${tmp:?}/cc.out" 2>&1
}
rtt_run() { # <tree>: 0 when the tree's test builds and passes
	rtt_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
rtt_tree "${tmp:?}/rtt"
if ! rtt_run "${tmp:?}/rtt"; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rttemporal_test.c fails on the real files"
else
	rtt=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rttemporal_test: //')
	case $rtt in *", 0 failed") ;; *) bad "tests/metal/rm_rttemporal_test.c printed no result line"; rtt="";; esac
fi
# the mutants: a rejection reason dropped (material, lights, depth, off screen), the view's reset
# ignored, the frame without an accumulated view not resetting, a map load not resetting; slice 1b's:
# the light set's flags not masked, a history that skipped a view still read (the early return), a
# history made again still read, the views' number restarting on a map load; TASK126 slice 2's: the
# scale reason dropped, the divisor not compared, the divisor forgotten when a history is made again
# (so the history remade at an effect's new size no longer says why); TASK126 slice 6's: the
# upsample's size change judged on the width alone, the size not forgotten at divisor 1, a frame's
# pixels not added, a map load forgetting the size, the empty total printed; its review round 1's: the
# frame-order test dropped, so a frame handed over late moves the size back; the map's first frame not
# kept, and its test dropped, so the last map's frames in flight join the new map's totals. Each must compile (a
# mutant the compiler refuses tests nothing, review TASK59 slice 1, I1) and fail the test.
rtt_mutants=0
if [ "$mskip" != 1 ]; then
for m in mat lights depth off reset frameend mapload lightsmask histgap histreset seqkeep scalereason scalecmp scalekeep \
	upcmp upforget upadd upmapsize upempty uporder upfrom upfromkeep; do
	rtt_tree "${tmp:?}/rttm"
	h=${tmp:?}/rttm/src/client/refresh/metal/common/mtl_rtt_math.h
	c=${tmp:?}/rttm/src/client/refresh/metal/rm_rttemporal.c
	case $m in
		mat) sed 's/if (mat != hmat)/if ((mat != hmat) \&\& 0)/' "$rm_dir/common/mtl_rtt_math.h" > "$h" ;;
		lights) sed 's/if (lights != hlights)/if ((lights != hlights) \&\& 0)/' "$rm_dir/common/mtl_rtt_math.h" > "$h" ;;
		depth) sed 's/if (!mtl_rtt_depth_ok(dist, hdist, move))/if (!mtl_rtt_depth_ok(dist, hdist, move) \&\& 0)/' \
			"$rm_dir/common/mtl_rtt_math.h" > "$h" ;;
		off) sed 's/return r | MTL_RTT_REJ_OFF;/r |= 0;/' "$rm_dir/common/mtl_rtt_math.h" > "$h" ;;
		reset) sed 's/r |= MTL_RTT_REJ_RESET;/r |= 0;/' "$rm_dir/common/mtl_rtt_math.h" > "$h" ;;
		frameend) sed 's/st->valid = 0;/st->valid = 1;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		mapload) sed 's/memset(st, 0, sizeof(\*st));/st->drew = 0;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		lightsmask) sed 's/return packed & MTL_RTT_LIGHTS_MASK;/return packed | (MTL_RTT_LIGHTS_MASK \& 0);/' \
			"$rm_dir/common/mtl_rtt_math.h" > "$h" ;;
		histgap) sed 's/if (!h->valid || (t->seq != h->seq + 1u))/if (!h->valid || ((t->seq != h->seq + 1u) \&\& 0))/' \
			"$rm_dir/rm_rttemporal.c" > "$c" ;;
		histreset) sed 's/	h->valid = 0;/	h->valid = h->valid;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		seqkeep) sed 's/	st->seq = seq;/	st->seq = seq \& 0;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		scalereason) sed 's/r |= RM_RTT_RESET_SCALE;/r |= 0;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		scalecmp) sed 's/(h->div != d)/((h->div != d) \&\& 0)/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		scalekeep) sed 's/	h->valid = 0;/	h->valid = 0; h->div = 0;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		upcmp) sed 's/changed = (tw != u->tw) || (th != u->th);/changed = (tw != u->tw);/' "$rm_dir/rm_rttemporal.c" \
			> "$c" ;;
		upforget) sed 's/		u->tw = u->th = 0;/		(void)0;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		upadd) sed 's/	u->pixels += pixels;/	(void)pixels;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		upmapsize) sed 's/^	u->pixels = 0;$/	u->pixels = 0; u->tw = 0;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		upempty) sed 's/	if (!u->pixels)$/	if (!u->pixels \&\& 0)/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		uporder) sed 's/^	if (frame < u->frame)$/	if ((frame < u->frame) \&\& 0)/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		upfrom) sed 's/^	if (frame < u->from)$/	if ((frame < u->from) \&\& 0)/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
		upfromkeep) sed 's/^	u->from = from;$/	(void)from;/' "$rm_dir/rm_rttemporal.c" > "$c" ;;
	esac
	if cmp -s "$rm_dir/common/mtl_rtt_math.h" "$h" && cmp -s "$rm_dir/rm_rttemporal.c" "$c"; then
		bad "the temporal mutant ($m) changed nothing"
	elif ! rtt_build "${tmp:?}/rttm"; then
		cat "${tmp:?}/cc.out"
		bad "the temporal mutant ($m) does not compile, so it tests nothing"
	elif rtt_run "${tmp:?}/rttm"; then
		bad "tests/metal/rm_rttemporal_test.c passes the temporal mutant ($m)"
	else
		rtt_mutants=$((rtt_mutants + 1))
	fi
done
fi
# the kernels' calls, as pinned (TASK59 slices 1 and 1b): the rule with every reason's inputs and the
# view's reset passed on (the shadows' light set the masked packed indices on both sides, 0 for the AO
# and the sun), and the reprojection with the motion vector as it is (review slice 1, N4). Each pin
# has mutants it must refuse: the reset not passed, the light set dropped or the material compared
# with itself, the motion's sign flipped. TASK417: the AO's history at the traced size
# (rm_rtao_hist_lo) reads the four traced pixels about the point (mutant: the second and the third
# swapped, so that each has the other's weight) and takes one that holds the pixel's own surface, a
# sample, and a distance the rule keeps (mutants: each of the three tests dropped).
rtt_pin() { # <file> <kernel> <call>: 0 when the kernel's body holds the call exactly as pinned
	awk -v fn="$2" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 } b { print }' "$1" | tr -s ' \t' '  ' |
		grep -qF "$3"
}
rtt_rep='mtl_rtt_reproject(px.x, px.y, mv.x, mv.y, w, hh)'
rtt_kmut=0
rtt_kpins=0
for pin in "rm_rtao.metal|rm_rtao_temporal|mtl_rtt_reject(t.reset, r.ok, dist, h.y, t.move, m, hm, 0u, 0u, h.w)|noreset samemat" \
	"rm_rtshadow.metal|rm_rts_temporal|mtl_rtt_reject(t.reset, r.ok, dist, hd, t.move, m, hm, set, hset, hc)|noreset noset" \
	"rm_rtshadow.metal|rm_rts_temporal|const uint set = mtl_rtt_lights(mtl_rts_pack_idx(s.top, s.flags)), hset = hr.x|unmasked" \
	"rm_rtsun.metal|rm_rtsun_temporal|mtl_rtt_reject(t.reset, r.ok, dist, h.y, t.move, m, hm, 0u, 0u, h.w)|noreset samemat" \
	"rm_rtao.metal|rm_rtao_temporal|$rtt_rep|sign" "rm_rtshadow.metal|rm_rts_temporal|$rtt_rep|sign" \
	"rm_rtsun.metal|rm_rtsun_temporal|$rtt_rep|sign" \
	"rm_rtao.metal|rm_rtao_hist_lo|const int qx = b.x + (i & 1), qy = b.y + ((i >> 1) & 1);|tapswap" \
	"rm_rtao.metal|rm_rtao_hist_lo|if (((uint)hq.z == m) && mtl_rtt_atleast1(hq.w) && mtl_rtt_depth_ok(dist, hq.y, move))|losurface losample lodepth"; do
	# four fields: the file, the kernel, the call, its mutants (the call holds no "|")
	kf=${pin%%|*} rest=${pin#*|}
	kn=${rest%%|*} rest=${rest#*|}
	kc=${rest%|*} kms=${rest##*|}
	if ! rtt_pin "$rm_dir/$kf" "$kn" "$kc"; then
		bad "$kf: $kn does not call $kc"
		continue
	fi
	rtt_kpins=$((rtt_kpins + 1))
	# shellcheck disable=SC2086 # kms is a word list
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			noreset) sed 's/mtl_rtt_reject(t\.reset,/mtl_rtt_reject(0u,/' "$rm_dir/$kf" ;;
			samemat) sed 's/t\.move, m, hm,/t.move, m, m,/' "$rm_dir/$kf" ;;
			noset) sed 's/hm, set, hset, hc)/hm, 0u, 0u, hc)/' "$rm_dir/$kf" ;;
			unmasked) sed 's/const uint set = mtl_rtt_lights(mtl_rts_pack_idx(s\.top, s\.flags))/const uint set = mtl_rts_pack_idx(s.top, s.flags)/' \
				"$rm_dir/$kf" ;;
			sign) awk -v fn="$kn" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
				b { sub(/mtl_rtt_reproject\(px\.x, px\.y, mv\.x, mv\.y,/, "mtl_rtt_reproject(px.x, px.y, -mv.x, mv.y,") } { print }' \
				"$rm_dir/$kf" ;;
			tapswap) sed 's/const int qx = b\.x + (i & 1), qy = b\.y + ((i >> 1) & 1);/const int qx = b.x + ((i >> 1) \& 1), qy = b.y + (i \& 1);/' \
				"$rm_dir/$kf" ;;
			losurface) sed 's/if (((uint)hq\.z == m) && mtl_rtt_atleast1(hq\.w)/if (mtl_rtt_atleast1(hq.w)/' "$rm_dir/$kf" ;;
			losample) sed 's/((uint)hq\.z == m) && mtl_rtt_atleast1(hq\.w) &&/((uint)hq.z == m) \&\&/' "$rm_dir/$kf" ;;
			lodepth) sed 's/mtl_rtt_atleast1(hq\.w) && mtl_rtt_depth_ok(dist, hq\.y, move))/mtl_rtt_atleast1(hq.w))/' "$rm_dir/$kf" ;;
		esac > "${tmp:?}/rtt-kernel.metal"
		if cmp -s "$rm_dir/$kf" "${tmp:?}/rtt-kernel.metal"; then
			bad "the temporal kernel mutant ($m of $kn) changed nothing"
		elif rtt_pin "${tmp:?}/rtt-kernel.metal" "$kn" "$kc"; then
			bad "the temporal kernel pin passes the mutant ($m of $kn)"
		else
			rtt_kmut=$((rtt_kmut + 1))
		fi
	done
	fi
done
# the back ends (slice 1b): each encodes a view into its history only where its dispatch is encoded,
# through rm_rtt_hist_take, so that every early return before it leaves the history unread in the
# next view; the mutant passes the view's reasons on without the history's own
rtt_take='tv.reset = rm_rtt_hist_take(&thist, &tview);'
rtt_place() { # <file> <function>: 0 when the take sits after every early return of the function and before a dispatch
	awk -v fn="$2" -v take="$rtt_take" '
		index($0, fn "(") == 1 { b = 1; next }
		!b { next }
		/^}/ { ok = (t == 1) && d && (r == 1) && last; exit }
		index($0, take) { t++; next }
		t && !r && /dispatchThreads/ { d = 1 }
		t && /(^|[^A-Za-z0-9_])return([^A-Za-z0-9_]|$)/ { r++; last = ($0 ~ /^\treturn [^;]*;$/) }
		END { exit !ok }' "$1"
}
rtt_bmut=0
if [ "$mskip" != 1 ]; then
for bf in rmb_rtao.m rmb_rtshadow.m rmb_rtsun.m; do
	if [ "$(grep -cF "$rtt_take" "$rm_dir/$bf")" != 1 ]; then
		bad "$bf: its temporal dispatch does not take the view through $rtt_take"
		continue
	fi
	# round 2 (the slice 1b review's N3): where the call sits, after the trace's last early return
	# (its one return after the call is the function's last statement) and before a dispatch
	case $bf in
		rmb_rtao.m) bfn=rmb_rtao_trace ;;
		rmb_rtshadow.m) bfn=rmb_rts_trace ;;
		*) bfn=rmb_rtsun_trace ;;
	esac
	if ! rtt_place "$rm_dir/$bf" "$bfn"; then
		bad "$bf: $rtt_take is not after every early return of $bfn and before its dispatch"
		continue
	fi
	if [ "$bf" = rmb_rtshadow.m ]; then
		# the call moved above the scene's binding, whose failure returns
		awk -v take="$rtt_take" 'NR == FNR { if (index($0, take)) h = $0; next }
			index($0, take) { next } /if \(!rmb_rt_bind_scene\(/ { print h } { print }' \
			"$rm_dir/$bf" "$rm_dir/$bf" > "${tmp:?}/rtt-back.m"
		if cmp -s "$rm_dir/$bf" "${tmp:?}/rtt-back.m"; then
			bad "the temporal back-end placement mutant of $bf changed nothing"
		elif rtt_place "${tmp:?}/rtt-back.m" "$bfn"; then
			bad "the temporal back-end placement pin passes the mutant of $bf (the call above rmb_rt_bind_scene)"
		else
			rtt_bmut=$((rtt_bmut + 1))
		fi
	fi
	sed 's/tv\.reset = rm_rtt_hist_take(&thist, &tview);/tv.reset = tview.reset;/' "$rm_dir/$bf" > "${tmp:?}/rtt-back.m"
	if cmp -s "$rm_dir/$bf" "${tmp:?}/rtt-back.m"; then
		bad "the temporal back-end mutant of $bf changed nothing"
	elif [ "$(grep -cF "$rtt_take" "${tmp:?}/rtt-back.m")" = 1 ]; then
		bad "the temporal back-end pin passes the mutant of $bf"
	else
		rtt_bmut=$((rtt_bmut + 1))
	fi
done
fi
# the stock shadow trace (slice 1b, round 1): rm_rts_trace and its unit stay as they were before RT7.
# Its helpers shared with rm_rts_temporal in one unit, the compiler stopped inlining rm_rts_visibility
# and mtl_rts_surf_light into it and the stock rt-shadows frames changed. So rm_rts_trace's text is
# pinned by its checksum, the temporal kernel and its copy of the trace's body (rm_rts_shade,
# rm_rts_finish) sit only behind RM_RTS_TEMPORAL_TU, compiled apart by rm_rtshadow_temporal.metal, and
# the copy holds the stock kernel's code lines in their order, so that the two cannot drift apart
# unseen. TASK262: the copy's packed words and term are rm_rts_px_words and rm_rts_px_term
# (common/rm_rts_stages.h), which rm_rts_finish and the render stage's fragments call, read between the
# two helpers. Mutants: the stock kernel edited (the
# checksum and the copy pin refuse it), the copy edited in either helper or in the term, a repeated line
# of the copy dropped or moved (round 2), the guard dropped.
# FIX219 (#826) moved the stock trace's two G-buffer compares onto mtl_rtp_below1 and mtl_rtp_above_half; the hold on 2ba0dc63 showed every stock and rt-* pin byte-identical to main.
rts_trace_sum='389723114 7191'  # cksum of rm_rts_trace's text, from its name to its closing brace (TASK188 slice 3a, re-pinned by FIX219)
rts_text() { # <file>: rm_rts_trace's definition, from its name to its closing brace
	awk '/^rm_rts_trace\(/ { b = 1 } b { print } b && /^}/ { exit }' "$1"
}
rts_code() { # <file> <function>...: the code lines of the bodies in order, braces kept, whitespace squeezed, rm_rts_px's "s." dropped
	awk -v fns="$(shift; echo "$*")" 'BEGIN { n = split(fns, want, " ") }
		{ for (i = 1; i <= n; i++) if (index($0, want[i] "(") == 1) h = 1 }
		h && /^\{/ { h = 0; b = 1; next }
		b && /^\}/ { b = 0; next }
		b { print }' "$1" |
		sed -E 's/^[[:space:]]+//; s/[[:space:]]+/ /g; s/(^|[^A-Za-z0-9_.])s\./\1/g' | grep -vE '^$|^/?\*'
}
# the lines only one side has: the stock kernel's own declarations and its write of the packed words, the
# copy's carrying of what it found in rm_rts_px and its write of the same words, packed once (TASK262: by
# rm_rts_px_words, whose packing line is the stock kernel's, and handed to rm_rts_px_term)
printf '%s\n' 'const bool inside = (px.x < out.get_width()) && (px.y < out.get_height());' \
	'float adds[MTL_RTS_MAX_LIGHTS];' \
	'out.write(uint4(mtl_rts_pack_vis(vis[0], vis[1], vis[2], vis[3]), mtl_rts_pack_idx(top, flags), 0, 0), px);' \
	> "${tmp:?}/rts-stock-only"
printf '%s\n' 'rm_rts_px s;' 'nl = 0;' 'thread float *adds = adds;' 'nl = nl;' 'top = top;' 'flags = flags;' \
	'rays = rays;' 'primary = primary;' 'vis[k] = vis[k];' 'return s;' 'return uint4(pvis, pidx, 0, 0);' \
	'const uint pidx = w.y, pvis = w.x;' 'return t;' 'const uint4 w = rm_rts_px_words(s);' \
	'const float3 t = rm_rts_px_term(s, w, lights);' 'out.write(w, px);' > "${tmp:?}/rts-copy-only"
# the two sequences' whole difference once those lines are out (round 2: in order, braces and repeats
# included): the term's accumulator declared in rm_rts_finish, at its use, instead of at the kernel's
# top; the copy closing the trace's two blocks before its visibilities' copy into s.vis, where the stock
# kernel makes the term inside them
printf '%s\n' '4d3' '< float3 t = float3(0.0f);' '118a118,120' '> }' '> }' '> for (int k = 0; k < MTL_RTS_CAP; k++)' \
	'119a122' '> }' '120a124' '> float3 t = float3(0.0f);' '128,130d131' '< }' '< }' '< }' \
	> "${tmp:?}/rts-diff"
rts_once() { # <lines> <code>: 0 when each of the lines occurs exactly once in the code
	while IFS= read -r l; do
		[ "$(grep -cxF -e "$l" "$2")" = 1 ] || return 1
	done < "$1"
}
rts_alike() { # <rm_rtshadow.metal> <common/rm_rts_stages.h>: 0 when rm_rts_shade, rm_rts_px_words, rm_rts_px_term and rm_rts_finish are rm_rts_trace's code in its order, but for the pinned difference
	rts_code "$1" rm_rts_trace > "${tmp:?}/rts-stock"
	{ rts_code "$1" rm_rts_shade; rts_code "$2" rm_rts_px_words rm_rts_px_term; rts_code "$1" rm_rts_finish; } > "${tmp:?}/rts-copy"
	[ -s "${tmp:?}/rts-stock" ] && [ -s "${tmp:?}/rts-copy" ] &&
		rts_once "${tmp:?}/rts-stock-only" "${tmp:?}/rts-stock" &&
		rts_once "${tmp:?}/rts-copy-only" "${tmp:?}/rts-copy" || return 1
	grep -vxF -f "${tmp:?}/rts-stock-only" "${tmp:?}/rts-stock" > "${tmp:?}/rts-stock-seq"
	grep -vxF -f "${tmp:?}/rts-copy-only" "${tmp:?}/rts-copy" > "${tmp:?}/rts-copy-seq"
	diff "${tmp:?}/rts-stock-seq" "${tmp:?}/rts-copy-seq" > "${tmp:?}/rts-got" || :
	cmp -s "${tmp:?}/rts-diff" "${tmp:?}/rts-got"
}
rts_unit() { # <file>: 0 when rm_rts_trace is outside RM_RTS_TEMPORAL_TU and the temporal kernel and its copy inside
	awk '/^#ifndef RM_RTS_TEMPORAL_TU$/ { if (s == 0) s = 1; next }
		/^#else \/\* RM_RTS_TEMPORAL_TU \*\/$/ { if (s == 1) s = 2; next }
		/^#endif \/\* RM_RTS_TEMPORAL_TU \*\/$/ { if (s == 2) s = 3; next }
		/^rm_rts_trace\(/ { if (s != 1) bad = 1; tr++ }
		/^(rm_rts_temporal|rm_rts_shade|rm_rts_finish)\(/ { if (s != 2) bad = 1; tp++ }
		END { exit !(s == 3 && !bad && tr == 1 && tp == 3) }' "$1"
}
rts_pins=0 rts_mut=0
rts_f=$rm_dir/rm_rtshadow.metal rts_h=$rm_dir/common/rm_rts_stages.h
if [ "$(rts_text "$rts_f" | cksum)" != "$rts_trace_sum" ]; then
	bad "rm_rtshadow.metal: rm_rts_trace's text is not the pinned stock kernel's (cksum $rts_trace_sum)"
else
	rts_pins=$((rts_pins + 1))
fi
if ! rts_alike "$rts_f" "$rts_h"; then
	[ -f "${tmp:?}/rts-got" ] && diff "${tmp:?}/rts-diff" "${tmp:?}/rts-got" || :
	bad "rm_rtshadow.metal: rm_rts_shade, rm_rts_px_words, rm_rts_px_term and rm_rts_finish are not rm_rts_trace's code in its order (or a side-only line is not there once)"
else
	rts_pins=$((rts_pins + 1))
fi
if ! rts_unit "$rts_f"; then
	bad "rm_rtshadow.metal: rm_rts_trace not alone outside RM_RTS_TEMPORAL_TU, or the temporal kernel outside it"
elif ! grep -qxF '#define RM_RTS_TEMPORAL_TU 1' "$rm_dir/rm_rtshadow_temporal.metal" ||
	! grep -qxF '#include "rm_rtshadow.metal"' "$rm_dir/rm_rtshadow_temporal.metal" ||
	! grep -qF 'src/client/refresh/metal/rm_rtshadow_temporal.air' Makefile; then
	bad "rm_rtshadow_temporal.metal does not compile the temporal kernel apart into ref_metal.metallib"
else
	rts_pins=$((rts_pins + 1))
fi
if [ "$mskip" != 1 ]; then
for m in stock shade finish slab-continue-dropped adds-zero-moved guard; do
	# the file each mutant edits: rm_rtshadow.metal, or for the term the header (TASK262)
	rts_mf=$rts_f
	[ "$m" = finish ] && rts_mf=$rts_h
	case $m in
		# round 2, lines the copy repeats: a pixel without light to add no longer skipped, and its add
		# cleared only after the skip, so that rm_rts_finish reads it unset
		slab-continue-dropped)
			awk '/^rm_rts_shade\(/ { b = 1 } b && /^}/ { b = 0 }
				b && /^[[:space:]]+if \(!slab\)$/ { s = 1 } s && /^[[:space:]]+continue;$/ { s = 0; next } { print }' \
				"$rts_f" ;;
		adds-zero-moved)
			awk '/^rm_rts_shade\(/ { b = 1 } b && /^}/ { b = 0 }
				b && /^[[:space:]]+adds\[i\] = 0\.0f;$/ { h = $0; next }
				b && (h != "") && /^[[:space:]]+if \(!slab\)$/ { s = 1 }
				s && /^[[:space:]]+}$/ { print; print h; h = ""; s = 0; next } { print }' \
				"$rts_f" ;;
		stock|shade|finish)
			kn=rm_rts_trace
			[ "$m" = shade ] && kn=rm_rts_shade
			[ "$m" = finish ] && kn=rm_rts_px_term
			# the shadow ray's end in the trace, the term's test in the outputs: one copy only
			awk -v fn="$kn" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
				b { sub(/len - 0\.5f\)/, "len - 0.25f)"); sub(/adds\[i\] > 0\.0f\)/, "adds[i] >= 0.0f)") } { print }' \
				"$rts_mf" ;;
		guard) sed '/^#else \/\* RM_RTS_TEMPORAL_TU \*\/$/d; /^#endif \/\* RM_RTS_TEMPORAL_TU \*\/$/d' "$rts_f" ;;
	esac > "${tmp:?}/rts-mut.metal"
	if cmp -s "$rts_mf" "${tmp:?}/rts-mut.metal"; then
		bad "the stock-trace mutant ($m) changed nothing"
		continue
	fi
	# the pair the pins read: the mutant in its file's place
	rts_mt=$rts_f rts_mh=$rts_h
	if [ "$rts_mf" = "$rts_h" ]; then rts_mh=${tmp:?}/rts-mut.metal; else rts_mt=${tmp:?}/rts-mut.metal; fi
	case $m in
		stock)
			if [ "$(rts_text "$rts_mt" | cksum)" = "$rts_trace_sum" ]; then
				bad "the stock-trace checksum pin passes the mutant ($m)"
			elif rts_alike "$rts_mt" "$rts_mh"; then
				bad "the copy pin passes the mutant ($m)"
			else
				rts_mut=$((rts_mut + 1))
			fi ;;
		shade|finish|slab-continue-dropped|adds-zero-moved)
			if rts_alike "$rts_mt" "$rts_mh"; then
				bad "the copy pin passes the mutant ($m)"
			else
				rts_mut=$((rts_mut + 1))
			fi ;;
		guard)
			if rts_unit "$rts_mt"; then
				bad "the unit pin passes the mutant ($m)"
			else
				rts_mut=$((rts_mut + 1))
			fi ;;
	esac
done
fi
seg 5.5 "; temporal ${rtt:-host test}, $rtt_mutants rule mutants, $rtt_kpins kernel pins with $rtt_kmut kernel mutants and $rtt_bmut back-end mutants refused, $rts_pins stock-trace pins with $rts_mut mutants refused"

# the pure part of the water reflections (RT6, TASK58): rm_rtwater.c and common/mtl_rtw_math.h, with
# rm_rtshadow.c for the view's inverse, rm_rt.c for the instances the rays test and rm_pure.c for gl1's warp
rtw=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_rtwater_test" tests/metal/rm_rtwater_test.c \
	"$rm_dir/rm_rtwater.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
	"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtwater_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtwater_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtwater_test.c failed"
else
	rtw=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtwater_test: //')
	case $rtw in *", 0 failed") ;; *) bad "tests/metal/rm_rtwater_test.c printed no result line"; rtw="";; esac
fi
seg 6 "; water ${rtw:-host test}"

# the pure part of the sun and sky shadow (RT4, TASK56): rm_rtsun.c and common/mtl_rtsun_math.h, with
# rm_rtshadow.c for the view's inverse, rm_rt.c for the material ids, rm_pure.c and rm_rttemporal.c
# (the stats line's traced part, TASK126); it reads the committed table scripts/rt/sun-angles.txt
# from this directory
rtsun=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_rtsun_test" tests/metal/rm_rtsun_test.c \
	"$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
	"$rm_dir/common/mtl_ring.c" "$rm_dir/rm_rttemporal.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtsun_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtsun_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtsun_test.c failed"
else
	rtsun=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtsun_test: //')
	case $rtsun in *", 0 failed") ;; *) bad "tests/metal/rm_rtsun_test.c printed no result line"; rtsun="";; esac
fi
seg 7 "; sun ${rtsun:-host test}"

# a test of a header's arithmetic alone, and scratch mutants of the header that it must fail (TASK426)
math_test() { # <test> <a directory with common/, searched first>: builds and runs tests/metal/<test>.c; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -I"$2" -I"$rm_dir" -I"$2/common" -I"$rm_dir/common" -o "${tmp:?}/$1" "tests/metal/$1.c" -lm > "${tmp:?}/out" 2>&1 || return 99
	"${tmp:?}/$1" > "${tmp:?}/out" 2>&1
}
math_plain() { # <test>: runs it on the renderer's own headers; its result in math_said
	math_said="" math_mut=0
	if ! math_test "$1" "$rm_dir"; then
		cat "${tmp:?}/out"
		bad "tests/metal/$1.c failed or does not compile"
	else
		math_said=$(tail -n 1 "${tmp:?}/out" | sed "s/^$1: //")
		case $math_said in *", 0 failed") ;; *) bad "tests/metal/$1.c printed no result line"; math_said="";; esac
	fi
}
math_mutants() { # <test> <header>: the sed lines on stdin, each a mutant of common/<header>; counts the refused in math_mut
	if [ -z "$math_said" ] || [ "$mskip" = 1 ]; then return 0; fi
	rm -rf "${tmp:?}/mathm"
	mkdir -p "${tmp:?}/mathm/common"
	while IFS= read -r math_m; do
		sed "$math_m" "$rm_dir/common/$2" > "${tmp:?}/mathm/common/$2"
		rc=0
		math_test "$1" "${tmp:?}/mathm" || rc=$?
		if cmp -s "$rm_dir/common/$2" "${tmp:?}/mathm/common/$2" || [ "$rc" = 99 ]; then
			bad "the mutant of $2 ($math_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/$1.c passes a mutant of $2 ($math_m)"
		else
			math_mut=$((math_mut + 1))
		fi
	done
}

# the light seen in the air (TASK426)
math_plain rm_rtair_test
math_mutants rm_rtair_test mtl_rtair_math.h <<'EOT'
s/return !(v > lo) ? lo :/return (v < lo) ? lo :/
s/return (1.0f - g \* g) \/ (b \* MTL_SQRT(b));/return (1.0f - g * g) \/ b;/
s/if (!mtl_rtdir_reach(intensity, dist, stopdot))/if (!mtl_rtdir_reach(intensity, dist, stopdot) \&\& (dist < 0.0f))/
s/return (spotdot > 0.0f) ?/return (spotdot > -2.0f) ?/
s/((e < MTL_RTA_LAMP) ? e : MTL_RTA_LAMP)/e/
s/if (!(spotdot > stopdot))/if (spotdot < -2.0f)/
s/return len \/ (1.0f + len \/ MTL_RTA_OPEN);/return len;/
s/return MTL_RTA_VEIL \/ (MTL_RTA_VEIL + most);/return 1.0f + 0.0f * most;/
s/return q \* q \/ (1.0f + q \* q);/return q \/ (1.0f + q);/
s/return q \* q \/ (1.0f + q \* q);/return q * q;/
s/return (0.5f + ((float)i + u)/return (1.0f + ((float)i + u)/
s/return MTL_RTA_HIDE \* /return /
s/return v \/ (1.0f + v);/return v;/
s/return mtl_rta_clamp(v, 0.0f, MTL_RTA_STORE);/return v;/
s/const float m = (a < b) ? a : b;/const float m = a;/
EOT
seg 7.05 "; air ${math_said:-host test}, $math_mut mutants refused"

# water and glass bend what is behind them (TASK439): the rule of the place a pixel looks at, and what the depth does
math_plain rm_refract_test
math_mutants rm_refract_test mtl_refract_math.h <<'EOT'
s/return look \&\& mtl_rtt_finite(value)/return (look || 1) \&\& mtl_rtt_finite(value)/
s/ || !(c > 0.0f) || !(k > 0.0f))/ || !(c > 0.0f))/
s/ || !(c > 0.0f) || !(k > 0.0f))/ || !(k > 0.0f))/
s/if (!mtl_rfr_ok(i) || !mtl_rfr_ok(n) || /if (!mtl_rfr_ok(i) || /
s/!mtl_rtt_finite(eta) || !(eta > 0.0f) || /!mtl_rtt_finite(eta) || /
s/eta \* c - MTL_SQRT(k), n);/eta * c + MTL_SQRT(k), n);/
s/return (depth < limit) ? depth : limit;/return depth;/
s/if (!(depth > 0.0f) || !(limit > 0.0f))/if (depth < 0.0f)/
s/const float r = mtl_rfr_reach(depth, limit);/const float r = (depth > 0.0f) ? limit : 0.0f;/
s/return side < -MTL_RFR_EDGE;/return side < MTL_RFR_EDGE;/
s/return side < -MTL_RFR_EDGE;/return !(side >= -MTL_RFR_EDGE);/
s/if (!mtl_rtt_finite(d) || !mtl_rtt_finite(at))/if (!mtl_rtt_finite(at))/
s/d = (d > most) ? most : ((d < -most) ? -most : d);/d = (d > most) ? d : ((d < -most) ? d : d);/
s/return at + d \* mtl_rfr_border(at, lo, hi, MTL_RFR_BORDER \* most);/return at + d * ((hi < lo) ? 0.0f : 1.0f);/
s/return at + d \* mtl_rfr_border(at, lo, hi, MTL_RFR_BORDER \* most);/return (at + d < lo) ? lo : ((at + d > hi) ? hi : at + d);/
s/mtl_rfr_01(((at - lo < hi - at) ? at - lo : hi - at) \/ width);/mtl_rfr_01(((hi < lo) ? hi : at - lo) \/ width);/
s/mtl_rfr_01(((at - lo < hi - at) ? at - lo : hi - at) \/ width);/mtl_rfr_01(((hi < lo) ? lo : hi - at) \/ width);/
s/^#define MTL_RFR_BORDER 6.0f/#define MTL_RFR_BORDER 2.0f/
s/MTL_RFR_SIN(across \* 0.125f + time) +/MTL_RFR_SIN(across * 0.125f) +/
s/if (!(amp > 0.0f) || !mtl_rtt_finite(ps) || !mtl_rtt_finite(pt))/if (!(amp > 0.0f))/
s/return 1.0f - MTL_RFR_EXP(-depth \/ MTL_RFR_DEEP);/return depth \/ MTL_RFR_DEEP;/
s/? a + (MTL_RFR_FULL - a) \* absorb : alpha;/? a + (MTL_RFR_FULL - a) * 0.0f * absorb : alpha;/
s/const float a = alpha \* MTL_RFR_CLEAR;/const float a = alpha;/
s/return 1.0f - (1.0f - MTL_RFR_DARK) \* absorb;/return 1.0f - 0.0f * absorb;/
s/return MTL_RFR_F0 + (1.0f - MTL_RFR_F0) \* m \* m \* m;/return MTL_RFR_F0 + (1.0f - MTL_RFR_F0) * m;/
s/return (cosi < 0.0f) ? 1.0f : 0.0f;/return 1.0f;/
s/const float low = MTL_RFR_F0 + (MTL_RFR_SHINE - MTL_RFR_F0) \* k;/const float low = MTL_RFR_F0 + 0.0f * k;/
s/return !(share > low) ? low : ((share < 1.0f) ? share : 1.0f);/return !(share > low) ? share : ((share < 1.0f) ? share : 1.0f);/
s/return k \* k \* (3.0f - 2.0f \* k);/return 1.0f + 0.0f * k;/
s/const float k = mtl_rfr_01(under \/ MTL_RFR_SHALLOW);/const float k = mtl_rfr_01(under);/
s/return mtl_rfr_01((luma - MTL_RFR_FOAM_LO) \/ (MTL_RFR_FOAM_HI - MTL_RFR_FOAM_LO));/return mtl_rfr_01(luma \/ MTL_RFR_FOAM_HI);/
s/return !(v > 0.0f) ? 0.0f : ((v < 1.0f) ? v : 1.0f);/return (v < 0.0f) ? 0.0f : ((v < 1.0f) ? v : 1.0f);/
s/return !(cosi >= 0.0f) ? ((cosi < 0.0f) ? 1.0f : 0.0f) : k \* k \* (3.0f - 2.0f \* k);/return !(cosi >= 0.0f) ? ((cosi < 0.0f) ? 1.0f : 0.0f) : k;/
s/return !(cosi >= 0.0f) ? ((cosi < 0.0f) ? 1.0f : 0.0f) : k \* k \* (3.0f - 2.0f \* k);/return k * k * (3.0f - 2.0f * k);/
s/(1.0f - mtl_rfr_01(cosi) - MTL_RFR_VEIL_LO)/(1.0f - mtl_rfr_01(cosi))/
s/return own + (alpha - own) \* veil;/return own + (alpha - own) * 0.0f * veil;/
s/(((alpha > thin) ? alpha : thin) - thin) \* foam;/(alpha - thin) * foam;/
s/return own + (1.0f - own) \* veil;/return own + (1.0f - own) * 0.0f * veil;/
s/const float own = dim + (1.0f - dim) \* foam;/const float own = dim + (1.0f - dim) * 0.0f * foam;/
EOT
# the view's matrix back to the world: the inverse of common/mtl_matrix.h, which the same test holds
math_mutants rm_refract_test mtl_matrix.h <<'EOT'
s/if (fabs(a\[i\]\[k\]) > best)/if (fabs(a[i][k]) > best + 1.0e30)/
s/a\[i\]\[j\] -= s \* a\[k\]\[j\];/a[i][j] += s * a[k][j];/
s/if (!(best > MTL_MAT_TINY))/if (best < 0.0)/
s/out\[j \* 4 + i\] = (float)a\[i\]\[j + 4\];/out[i * 4 + j] = (float)a[i][j + 4];/
EOT
seg 7.055 "; refraction ${math_said:-host test}, $math_mut mutants refused"

# the ripples of light under water (TASK440): the pattern, its clock, what the depth, a pixel and a bright floor do to it, which faces make it
math_plain rm_caustic_test
math_mutants rm_caustic_test mtl_caustic_math.h <<'EOT'
s/#define MTL_CTC_MEAN 0.030f/#define MTL_CTC_MEAN 0.080f/
s/#define MTL_CTC_MEAN 0.030f/#define MTL_CTC_MEAN 0.0f/
s/#define MTL_CTC_CAP 6.0f/#define MTL_CTC_CAP 60.0f/
s/#define MTL_CTC_CAP 6.0f/#define MTL_CTC_CAP 1.5f/
s/#define MTL_CTC_FOCUS 0.78f/#define MTL_CTC_FOCUS 1.6f/
s/#define MTL_CTC_FOCUS 0.78f/#define MTL_CTC_FOCUS 0.2f/
s/#define MTL_CTC_STEPS 4/#define MTL_CTC_STEPS 0/
s/{ 40.0f, 10.0f, 163.0f,/{ 40.5f, 10.0f, 163.0f,/
s/{ 40.0f, 10.0f, 163.0f,/{ 40.0f, 10.0f, 163.5f,/
s/{ 9.0f, 40.0f, 167.0f,/{ 9.0f, 40.0f, 1670.0f,/
s/#define MTL_CTC_FLOW 32.0f/#define MTL_CTC_FLOW 32.5f/
s/ + t \* w.mt \/ MTL_CTC_LOOP + w.turn;/ + w.turn;/
s/? t - MTL_CTC_LOOP \* MTL_CTC_FLOOR(t \/ MTL_CTC_LOOP) : 0.0f;/? t : 0.0f;/
s/return mtl_rtt_finite(t) ? t - /return (t == t || t != t) ? t - /
s/return (!mtl_rtt_finite(v) || !(v > 0.0f)) ? 0.0f : ((v < MTL_CTC_MOST) ? v : MTL_CTC_MOST);/return !(v > 0.0f) ? 0.0f : ((v < MTL_CTC_MOST) ? v : MTL_CTC_MOST);/
s/return (!mtl_rtt_finite(v) || !(v > 0.0f)) ? 0.0f : ((v < MTL_CTC_MOST) ? v : MTL_CTC_MOST);/return (!mtl_rtt_finite(v) || !(v > 0.0f)) ? 0.0f : v;/
s/return (depth > 0.0f) ? MTL_CTC_FOCUS \* depth \/ (depth + MTL_CTC_NEAR) : 0.0f;/return (depth > 0.0f) ? MTL_CTC_FOCUS : 0.0f;/
s/return (depth > 0.0f) ? MTL_CTC_FOCUS \* depth \/ (depth + MTL_CTC_NEAR) : 0.0f;/return MTL_CTC_FOCUS * depth \/ (depth + MTL_CTC_NEAR);/
s/MTL_CTC_EXP(-depth \/ MTL_CTC_DEEP) \* mtl_ctc_01(/mtl_ctc_01(/
s/ \* mtl_ctc_01(2.0f - 2.0f \* depth \/ MTL_CTC_END) : 0.0f;/ : 0.0f;/
s/const float k = (size >= 0.0f) ? mtl_ctc_01(/const float k = (size >= 0.0f || 1) ? mtl_ctc_01(/
s/return k \* k \* (3.0f - 2.0f \* k);/return 1.0f + 0.0f * k;/
s/const float w = mtl_ctc_01(s) \/ MTL_CTC_INDEX;/const float w = mtl_ctc_01(s) * 0.999f;/
s/return w \/ MTL_SQRT(1.0f - w \* w);/return w;/
s/if (!mtl_rtt_finite(x) || /if (/
s/ || !mtl_rtt_finite(y) || / || /
s/ || !mtl_rtt_finite(t) || / || /
s/ || !(focus > 0.0f))/)/
s/return !mtl_rtt_finite(f) ? 1.0f : ((f > 0.0f) ? f : 0.0f);/return (f > 0.0f) ? f : 0.0f;/
s/return !mtl_rtt_finite(f) ? 1.0f : ((f > 0.0f) ? f : 0.0f);/return !mtl_rtt_finite(f) ? 1.0f : f;/
s/return strength \* rest \* mtl_ctc_fade(depth) \* mtl_ctc_far(size);/return strength * mtl_ctc_fade(depth) * mtl_ctc_far(size) + 0.0f * rest;/
s/return strength \* rest \* mtl_ctc_fade(depth) \* mtl_ctc_far(size);/return strength * rest * mtl_ctc_far(size) + 0.0f * depth;/
s/return strength \* rest \* mtl_ctc_fade(depth) \* mtl_ctc_far(size);/return strength * rest * mtl_ctc_fade(depth) + 0.0f * size;/
s/return 1.0f - MTL_CTC_GIVE \* r \* r \* mtl_ctc_01(contrast);/return 1.0f - MTL_CTC_GIVE * mtl_ctc_01(contrast) + 0.0f * r;/
s/return 1.0f - MTL_CTC_GIVE \* r \* r \* mtl_ctc_01(contrast);/return 1.0f - MTL_CTC_GIVE * r * r + 0.0f * contrast;/
s/mtl_ctc_01(lit \/ top)/mtl_ctc_01(lit)/
s/if (!(z > 0.7f) || !below || above)/if ((z < -9.0f) || !below || above)/
s/if (!(z > 0.7f) || !below || above)/if (!(z > 0.7f) || (below == -9) || above)/
s/if (!(z > 0.7f) || !below || above)/if (!(z > 0.7f) || !below || (above == -9))/
s/const float z = (nz < 0.0f) ? -nz : nz;/const float z = nz;/
s/return MTL_CTC_STILL;/return MTL_CTC_NONE;/
s/((unsigned)((fy \/ l + 1.0f)/((unsigned)((fx \/ l + 1.0f)/
s/return ((word \& 15u) != MTL_CTC_FLOWS) ? 0.0f : /return /
EOT
seg 7.057 "; ripples ${math_said:-host test}, $math_mut mutants refused"

# the ripples' scene side (TASK440): tests/metal/rm_causticscene_test.c over rm_caustic.c, the map and the back end stubbed.
# The mutants: the switch not asked, each thing that leaves a face out not looked at, a file's numbers not checked, the
# highest water wrong, the table made in every view or kept while off; of one water whose faces do not flow the same
# way, one keeps its flow, or a water that flows one way loses it, or another model's or another height's is taken for it
ctcsc="" ctcsc_mut=0
ctcsc_test() { # <rm_caustic.c>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags and san are word lists
	cco $flags $san '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -o "${tmp:?}/rm_causticscene_test" tests/metal/rm_causticscene_test.c "$1" src/common/shared/shared.c -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_causticscene_test" > "${tmp:?}/out" 2>&1
}
if ! ctcsc_test "$rm_dir/rm_caustic.c"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_causticscene_test.c failed or does not compile"
else
	ctcsc=$(sed -n 's/^rm_causticscene_test: //p' "${tmp:?}/out" | tail -n 1)
	case $ctcsc in *", 0 failed") ;; *) bad "tests/metal/rm_causticscene_test.c printed no result line"; ctcsc="";; esac
	if [ -n "$ctcsc" ] && [ "$mskip" != 1 ]; then
	mkdir "${tmp:?}/ctcsc"
	while IFS= read -r ctcsc_m; do
		sed "$ctcsc_m" "$rm_dir/rm_caustic.c" > "${tmp:?}/ctcsc/rm_caustic.c"
		rc=0
		ctcsc_test "${tmp:?}/ctcsc/rm_caustic.c" || rc=$?
		if cmp -s "$rm_dir/rm_caustic.c" "${tmp:?}/ctcsc/rm_caustic.c" || [ "$rc" = 99 ]; then
			bad "the mutant of the ripples' scene ($ctcsc_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_causticscene_test.c passes a mutant ($ctcsc_m)"
		else
			ctcsc_mut=$((ctcsc_mut + 1))
		fi
	done <<'EOT'
s/ri.Cvar_Get("r_rt_caustics", "0", CVAR_ARCHIVE)/ri.Cvar_Get("r_rt_caustics", "1", CVAR_ARCHIVE)/
s/ || !(fa->texinfo->flags & SURF_WARP)//
s/strstr(fa->texinfo->image->name, "mud")/strstr(fa->texinfo->image->name, "slush")/
s/(fa->num_vertices > (unsigned long)wm->world->size.verts - fa->first_vertex)/(fa->num_vertices > 1000000)/
s/(under & MASK_WATER) == CONTENTS_WATER/(under \& CONTENTS_WATER)/
s/(over & (MASK_WATER | CONTENTS_SOLID)) != 0/(over \& MASK_WATER) != 0/
s/(over & (MASK_WATER | CONTENTS_SOLID)) != 0/(over \& CONTENTS_SOLID) != 0/
s/at\[2\] = mid\[2\] - 2;/at[2] = mid[2] + 2;/
s/if (fa->texinfo->flags & SURF_FLOWING)/if (0)/
s/fy = fa->texinfo->vecs\[0\]\[1\];/fy = fa->texinfo->vecs[0][0];/
s/(f >= wm->numsurfaces) || (f >= (long)w->size.surfs) ||/(f >= 1000000) ||/
s/words\[tops\[i\].first + k\] = tops\[i\].word;/words[tops[i].first] = tops[i].word;/
s/ctc_one_way(tops, ctc_faces);/ctc_one_way(tops, 0);/
s/t\[k\].word = MTL_CTC_STILL;/t[k].word = MTL_CTC_NONE;/
s/(t\[i\].model == t\[i - 1\].model) && //
s/ && !(t\[i\].z - t\[i - 1\].z > CTC_LEVEL)//
s/#define CTC_LEVEL 1.0f/#define CTC_LEVEL 0.0f/
s/ways |= t\[k\].word != t\[from\].word;/ways |= t[k].word != MTL_CTC_STILL;/
s/ways |= t\[k\].word != t\[from\].word;/ways |= (t[k].word ^ t[from].word) \& 15u;/
s/qsort(t, (size_t)n, /qsort(t, 1, /
s/^		from = i;$//
s/z = m ? MTL_CTC_ANYWHERE : z;/z = z + 0.0f;/
s/(!ctc_faces || (z > ctc_top)) ? z : ctc_top;/z;/
s/(s < sub->nummodelsurfaces) && (head >= 0)/(s < sub->nummodelsurfaces) \&\& (head >= -1)/
s/v.time = mtl_ctc_time(r_newrefdef.time);/v.time = r_newrefdef.time;/
s/mtl_ctc_strength(RM_Effect(r_rt_caustics))/RM_Effect(r_rt_caustics)/
s/if (!ctc_faces || RM_RTSun_ViewNoWater())/if (!ctc_faces)/
s/if (!ctc_faces || RM_RTSun_ViewNoWater())/if (RM_RTSun_ViewNoWater())/
s/^	if (!ctc_made)$/	if (1)/
s/^		rmb_caustic_close();$/		;/
EOT
	rm -rf "${tmp:?}/ctcsc"
	fi
fi
seg 7.058 "; ripples' scene ${ctcsc:-host test}, $ctcsc_mut mutants refused"

# the dust in the air (TASK443): where the specks are, how wide and how bright one is drawn, how uneven the haze is
math_plain rm_dust_test
math_mutants rm_dust_test mtl_dust_math.h <<'EOT'
s/if (solid \&\& solid(p, ctx))/if (solid \&\& solid(p, ctx) \&\& (n > max))/
s/if (n >= max)/if (n >= 4u * max)/
s/if (!(dist > MTL_DUST_NEAR) || !(dist < far) ||/if (!(dist > 0.0f) || !(dist < far) ||/
s/if (!(dist > MTL_DUST_NEAR) || !(dist < far) ||/if (!(dist > MTL_DUST_NEAR) || !(dist < 2.0f * far) ||/
s/if ((ml > far + slack) ||/if ((ml > far - slack) ||/
s/< cosang \* ml - 2.0f \* slack))/< cosang * ml + slack))/
s/c\[i\] = (int)MTL_FLOOR((eye\[i\] - wind\[i\]) \/ side);/c[i] = (int)MTL_FLOOR(eye[i] \/ side);/
s/if (!(time >= 0.0f) || !(time < MTL_DUST_TIME_MAX))/if (time < 0.0f)/
s/for (level = 0; level < MTL_DUST_LEVELS; level++)/for (level = 0; level < 1u; level++)/
s/#define MTL_DUST_W1 0.12f/#define MTL_DUST_W1 0.5f/
s/#define MTL_DUST_WIND_X 0.9f/#define MTL_DUST_WIND_X 9.0f/
s/+ MTL_DUST_WIND_Z \* time + mtl_dust_wander(h, 2u, time);/+ mtl_dust_wander(h, 2u, time);/
s/m.seed = (float)level + 0.999f \* mtl_dust_unit(h, 15u);/m.seed = (float)level + 0.999f * mtl_dust_unit(h + (unsigned)(time * 8.0f), 15u);/
s/(unsigned)z \* 0xc2b2ae3du + 0x27d4eb2fu/(unsigned)(z \& 1) + 0x27d4eb2fu/
s/const unsigned h = mtl_dust_hash(mtl_dust_cell(cx, cy, cz) + level \* 0x68bc21ebu);/const unsigned h = mtl_dust_hash(mtl_dust_cell(cx, cy, cz));/
s/const float a = mtl_dust_01((dist - MTL_DUST_NEAR) \/ MTL_DUST_NEAR);/const float a = (dist > MTL_DUST_NEAR) ? 1.0f : 0.0f;/
s/const float b = mtl_dust_01((far - dist) \/ (0.3f \* far));/const float b = (dist < far) ? 1.0f : 0.0f;/
s/return (e > most) ? most : e;/return (e > 4.0f * most) ? most : e;/
s/const float e = (d > fine) ? d : fine;/const float e = d;/
s/const float f = MTL_DUST_THIN \* height;/const float f = 0.0f * height;/
s/const float k = mtl_dust_01(((sharp > fine) ? sharp : fine) \/ width);/const float k = mtl_dust_01(((sharp > fine) ? sharp : 0.25f * fine) \/ width);/
s/#define MTL_DUST_WIDE (1.0f \/ 360.0f)/#define MTL_DUST_WIDE (1.0f \/ 90.0f)/
s/return (k > 0.0f) ? MTL_DUST_LENS \* focal \* k : 0.0f;/return MTL_DUST_LENS * focal * k;/
s/return k \* MTL_SQRT(k);/return 1.0f + 0.0f * k;/
s/return 0.25f + 0.75f \* s \* s;/return 1.0f + 0.0f * s;/
s/return (w > MTL_DUST_FINE) ? w : MTL_DUST_FINE;/return (w > MTL_DUST_FINE) ? w : 2.0f * MTL_DUST_FINE;/
s/const float k = mtl_dust_01(width \* scale \/ drawn);/const float k = mtl_dust_01(width * scale * scale \/ drawn);/
s/return 0.65f + 0.35f \* MTL_SIN(time \* (0.6f + 1.4f \*/return 0.65f + 0.35f * MTL_SIN(time * (6.0f + 1.4f */
s/return 1.0f + amount \* (1.3f \* (a - 0.5f) + 0.7f \* (b - 0.5f));/return 1.0f + amount * (1.3f * a + 0.7f * (b - 0.5f));/
s/return 1.0f + amount \* (1.3f \* (a - 0.5f) + 0.7f \* (b - 0.5f));/return 1.1f + amount * (1.3f * (a - 0.5f) + 0.7f * (b - 0.5f));/
s/const float fz = z - MTL_DUST_FLOW \* MTL_DUST_WIND_Z \* time;/const float fz = z - 40.0f * MTL_DUST_FLOW * time;/
s/#define MTL_DUST_WISP 61.0f/#define MTL_DUST_WISP 3.0f/
s/return !(v > 0.0f) ? 0.0f : ((v < MTL_DUST_STRENGTH_MAX) ? v : MTL_DUST_STRENGTH_MAX);/return (v < 0.0f) ? 0.0f : ((v < MTL_DUST_STRENGTH_MAX) ? v : MTL_DUST_STRENGTH_MAX);/
s/const float g = (q2 < 1.0f) ? q2 : 1.0f;/const float g = 1.0f;/
s/return q2 \/ (1.0f + q2) \* (g \* g \* g);/return q2 \/ (1.0f + q2) * g;/
s/const float g = (q2 < 1.0f) ? q2 : 1.0f;/const float g = q2;/
s/const float q2 = q \* q;/const float q2 = q;/
s/const float q = (!(v > 0.0f) ? 0.0f : ((v < 1.0e6f) ? v : 1.0e6f)) \/ MTL_DUST_KNEE;/const float q = v \/ MTL_DUST_KNEE;/
s/d->from\[0\] = vp\[0\] + jx;/d->from[0] = vp[0];/
s/d->from\[1\] = vp\[1\] + jy;/d->from[1] = jy;/
s/d->off\[0\] = -jx \/ k;/d->off[0] = jx \/ k;/
s/d->off\[1\] = -jy \/ k;/d->off[1] = -jy;/
s/^	d->scale \/= k;$//
s/if (!(k > 0.0f))/if (k < 0.0f)/
s/		vp\[i\] = rect\[i\];/		vp[i] = vp[i];/
EOT
seg 7.06 "; dust ${math_said:-host test}, $math_mut mutants refused"

# the dust's scene side (TASK443): tests/metal/rm_dustscene_test.c over rm_dust.c, the map and the back end stubbed.
# The mutants: the switch not asked, the air made uneven while off, water, the outside of the map and a wall's solid
# not looked at, an eye under water, the strength not held, and no speck kept out at strength 0
dustsc="" dustsc_mut=0
dustsc_test() { # <rm_dust.c>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags and san are word lists
	cco $flags $san '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -o "${tmp:?}/rm_dustscene_test" tests/metal/rm_dustscene_test.c "$1" -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_dustscene_test" > "${tmp:?}/out" 2>&1
}
if ! dustsc_test "$rm_dir/rm_dust.c"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_dustscene_test.c failed or does not compile"
else
	dustsc=$(sed -n 's/^rm_dustscene_test: //p' "${tmp:?}/out" | tail -n 1)
	case $dustsc in *", 0 failed") ;; *) bad "tests/metal/rm_dustscene_test.c printed no result line"; dustsc="";; esac
	if [ -n "$dustsc" ] && [ "$mskip" != 1 ]; then
	mkdir "${tmp:?}/dustsc"
	while IFS= read -r dustsc_m; do
		sed "$dustsc_m" "$rm_dir/rm_dust.c" > "${tmp:?}/dustsc/rm_dust.c"
		rc=0
		dustsc_test "${tmp:?}/dustsc/rm_dust.c" || rc=$?
		if cmp -s "$rm_dir/rm_dust.c" "${tmp:?}/dustsc/rm_dust.c" || [ "$rc" = 99 ]; then
			bad "the mutant of the dust's scene ($dustsc_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_dustscene_test.c passes a mutant ($dustsc_m)"
		else
			dustsc_mut=$((dustsc_mut + 1))
		fi
	done <<'EOT'
s/(r_rt_dust->value == 0) || //
s/^		return;$/		a->haze = MTL_DUST_HAZE;/
s/(CONTENTS_SOLID | MASK_WATER)/(CONTENTS_SOLID)/
s/(CONTENTS_SOLID | MASK_WATER)/(MASK_WATER)/
s/(leaf->cluster == -1) || //
s/ \&\& !(r_newrefdef.rdflags \& RDF_UNDERWATER)//
s/strength = mtl_dust_strength(r_rt_dust_strength->value);/strength = r_rt_dust_strength->value;/
s/if ((strength > 0.0f) \&\&/if ((strength >= 0.0f) \&\&/
s/a->time = r_newrefdef.time;/a->time = 0.0f;/
s/d.count = n;/d.count = n + 1u;/
s/d.cool = a->cool;/d.cool = 0.0f;/
s/d.scale = (float)view->vp.h \/ d.height;/d.scale = 1.0f;/
s/const int rows = RM_ViewOutRows();/const int rows = 0;/
s/r_rt_dust = ri.Cvar_Get("r_rt_dust", "0", 0);/r_rt_dust = ri.Cvar_Get("r_rt_dust", "1", 0);/
EOT
	rm -rf "${tmp:?}/dustsc"
	fi
fi
seg 7.07 "; dust's scene ${dustsc:-host test}, $dustsc_mut mutants refused"

# floors and metal that answer the room's lamps (TASK430, r_rt_gloss): tests/metal/rm_gloss_test.c over common/mtl_gloss_math.h, the
# classes of rm_material.c (one unit with it) and the text of rm_rtgloss.h and of the kernel's lines that call it
math_plain rm_gloss_test
gloss_shader=$(sed -n 's/^rm_gloss_test: \([0-9][0-9]*\) shader mutants refused$/\1/p' "${tmp:?}/out" | tail -n 1)
[ "${gloss_shader:-0}" = 28 ] || bad "tests/metal/rm_gloss_test.c refused ${gloss_shader:-no} shader mutants, not its 28"
math_mutants rm_gloss_test mtl_gloss_math.h <<'EOT'
s/return !(v > 0.0f) ? 0.0f : ((v < MTL_GLOSS_MOST) ? v : MTL_GLOSS_MOST);/return (v < MTL_GLOSS_MOST) ? v : MTL_GLOSS_MOST;/
s/#define MTL_GLOSS_MOST 2.0f/#define MTL_GLOSS_MOST 4.0f/
s/#define MTL_GLOSS_FLOOR 0x10000u/#define MTL_GLOSS_FLOOR 0x8000u/
s/(mtl_gloss_byte(blur) << 8) | (floor ? MTL_GLOSS_FLOOR : 0u);/(mtl_gloss_byte(blur) << 8) | (floor ? 0u : 0u);/
s/return (float)((w >> 8) \& 255u) \* (1.0f \/ 255.0f);/return (float)(w \& 255u) * (1.0f \/ 255.0f);/
s/((v >= 1.0f) ? 255u : (unsigned)(v \* 255.0f + 0.5f));/((v >= 1.0f) ? 255u : (unsigned)(v * 255.0f));/
s/#define MTL_GLOSS_STEP 0.25f/#define MTL_GLOSS_STEP 0.1f/
s/#define MTL_GLOSS_FULL 0.6f/#define MTL_GLOSS_FULL 0.9f/
s/^	return t \* t \* (3.0f - 2.0f \* t);/	return t;/
s/const float t = mtl_clamp01((polish - MTL_GLOSS_STEP) \* (1.0f \/ (MTL_GLOSS_FULL - MTL_GLOSS_STEP)));/const float t = mtl_clamp01(polish * (1.0f \/ MTL_GLOSS_FULL));/
s/#define MTL_GLOSS_BLUR_DULL 0.15f/#define MTL_GLOSS_BLUR_DULL 0.4f/
s/return MTL_GLOSS_BLUR_DULL + (MTL_GLOSS_BLUR_FINE - MTL_GLOSS_BLUR_DULL) \* t;/return MTL_GLOSS_BLUR_DULL + 0.0f * t;/
s/return (f < MTL_GLOSS_LEAST) ? MTL_GLOSS_LEAST : ((f > MTL_GLOSS_LIGHTEST) ? MTL_GLOSS_LIGHTEST : f);/return f;/
s/#define MTL_GLOSS_LEAST 0.45f/#define MTL_GLOSS_LEAST 0.1f/
s/const float o = !(own > 0.5f) ? 0.5f : ((own < 1.5f) ? own : 1.5f);/const float o = own;/
s/(1.0f - (1.0f - MTL_GLOSS_STAINED) \* mtl_clamp01(stained));/(1.0f - 0.0f * mtl_clamp01(stained));/
s/return (up > MTL_GLOSS_LIES) ? 1.0f : MTL_GLOSS_WALL;/return (up > -2.0f) ? 1.0f : MTL_GLOSS_WALL;/
s/#define MTL_GLOSS_WALL 0.55f/#define MTL_GLOSS_WALL 1.0f/
s/MTL_GLOSS_FRONT + (1.0f - MTL_GLOSS_FRONT) \* (s \* s) : MTL_GLOSS_FRONT;/MTL_GLOSS_FRONT + (1.0f - MTL_GLOSS_FRONT) * s : MTL_GLOSS_FRONT;/
s/#define MTL_GLOSS_FRONT 0.04f/#define MTL_GLOSS_FRONT 0.4f/
s/return !(f > 0.0f) ? 0.0f : ((f < MTL_GLOSS_SHARE_MOST) ? f : MTL_GLOSS_SHARE_MOST);/return !(f > 0.0f) ? 0.0f : f;/
s/const float f = mtl_gloss_strength(strength) \* mtl_gloss_smooth(polish) \* worn/const float f = mtl_gloss_strength(1.0f + 0.0f * strength) * mtl_gloss_smooth(polish) * worn/
s/const float f = mtl_gloss_strength(strength) \* mtl_gloss_smooth(polish) \* worn/const float f = mtl_gloss_strength(strength) * mtl_gloss_smooth(polish + 1.0f) * worn/
s/mtl_gloss_smooth(polish) \* worn \* mtl_gloss_slant(nv);/mtl_gloss_smooth(polish) * (1.0f + 0.0f * worn) * mtl_gloss_slant(nv);/
s/mtl_gloss_smooth(polish) \* worn \* mtl_gloss_slant(nv);/mtl_gloss_smooth(polish) * worn * mtl_gloss_slant(0.0f * nv);/
s/return share > MTL_GLOSS_SHARE_LEAST;/return share >= 0.0f;/
s/return 1.0f \/ ((mean > MTL_GLOSS_DARK) ? mean : MTL_GLOSS_DARK);/return 1.0f \/ mean;/
s/const float k = (low \* MTL_GLOSS_LOW > 1.0f) ? 1.0f \/ low : MTL_GLOSS_LOW;/const float k = 1.0f \/ low;/
s/return ((g > 0.0f) \&\& (nl > 0.0f) \&\& (a2 > 0.0f)) ? g \* g \* k \/ a2 : 0.0f;/return ((g > 0.0f) \&\& (a2 > 0.0f)) ? g * g * k \/ a2 : 0.0f;/
s/(a2 > 0.0f)) ? g \* g \* k \/ a2 : 0.0f;/(a2 > 0.0f)) ? g * g * k : 0.0f;/
s/(a2 > 0.0f)) ? g \* g \* k \/ a2 : 0.0f;/(a2 > 0.0f)) ? g * k \/ a2 : 0.0f;/
s/#define MTL_GLOSS_LOW 8.0f/#define MTL_GLOSS_LOW 80.0f/
s/return (steps > 1.0f) ? mtl_clamp01((steps - 1.0f) \* (1.0f \/ (MTL_GLOSS_FADE - 1.0f))) : 0.0f;/return (steps > 1.0f) ? 1.0f : 0.0f;/
s/#define MTL_GLOSS_FADE 6.0f/#define MTL_GLOSS_FADE 1.5f/
s/return (t < MTL_GLOSS_LEAN) ? t : MTL_GLOSS_LEAN;/return t;/
s/#define MTL_GLOSS_LEAN 0.5f/#define MTL_GLOSS_LEAN 0.9f/
s/t = blur \* MTL_SQRT(u \/ (1.0f - ((u < 0.96f) ? u : 0.96f)));/t = blur * MTL_SQRT(u);/
s/return !(most > 0.0f) ? 0.0f : ((most > top) ? top \/ most : 1.0f);/return !(most > 0.0f) ? 0.0f : ((most > top) ? 1.0f : 1.0f);/
s/const float top = MTL_GLOSS_TOP \* head;/const float top = MTL_GLOSS_TOP + 0.0f * head;/
s/#define MTL_GLOSS_TOP 0.75f/#define MTL_GLOSS_TOP 4.0f/
s/return (1.0f - MTL_GLOSS_TAKES \* s) \* (1.0f - MTL_GLOSS_DAMP_DARK \* d);/return (1.0f - MTL_GLOSS_TAKES * s) * (1.0f - 0.0f * d);/
s/return (1.0f - MTL_GLOSS_TAKES \* s) \* (1.0f - MTL_GLOSS_DAMP_DARK \* d);/return (1.0f - 0.0f * s) * (1.0f - MTL_GLOSS_DAMP_DARK * d);/
s/#define MTL_GLOSS_TAKES 0.6f/#define MTL_GLOSS_TAKES 1.1f/
s/? 0.0f : room \/ (room + most);/? 0.0f : ((most > room) ? room \/ most : 1.0f);/
s/return MTL_GLOSS_CEIL \* top - dull;/return top - dull;/
s/return MTL_GLOSS_CEIL \* top - dull;/return MTL_GLOSS_CEIL * top - 0.0f * dull;/
s/#define MTL_GLOSS_CEIL 0.7f/#define MTL_GLOSS_CEIL 1.0f/
s/return (float)(h \& 0xffffffu) \* (1.0f \/ 16777216.0f);/return (float)(h \& 0xffu) * (1.0f \/ 16777216.0f);/
s/const float sx = tx \* tx \* (3.0f - 2.0f \* tx), sy = ty \* ty \* (3.0f - 2.0f \* ty);/const float sx = tx, sy = ty;/
s/return (near > 0.0f) ? t \* t \* (3.0f - 2.0f \* t) : 0.0f;/return (near > 0.0f) ? ((t > 0.5f) ? 1.0f : 0.0f) : 0.0f;/
s/#define MTL_GLOSS_PATCH 150.0f/#define MTL_GLOSS_PATCH 15.0f/
s/(n \* MTL_SQRT(mtl_clamp01(near)) - 0.36f)/(n * 1.0f - 0.36f)/
s/return ((reach > 0.0f) \&\& (dist < reach)) ? 1.0f - dist \/ reach : 0.0f;/return (reach > 0.0f) ? 1.0f - dist \/ reach : 0.0f;/
s/return polish + (MTL_GLOSS_WET - polish) \* mtl_clamp01(damp);/return polish + 0.0f * mtl_clamp01(damp);/
s/return blur + (MTL_GLOSS_BLUR_WET - blur) \* mtl_clamp01(damp);/return blur + 0.0f * mtl_clamp01(damp);/
EOT
seg 7.08 "; gloss ${math_said:-host test}, ${gloss_shader:-0} shader mutants and $math_mut mutants refused"

# what the sun and the water ask the map (TASK420): rm_rtsunscene.c whole, on small maps, over two starts of the
# renderer. The mutants, "~" between the function, what is taken out and what is put in: the marks kept over a start,
# the sky and the water of a brush entity not looked at, each term of the bound of the work, the visibility set, the
# sweep and the second cluster left out
sunsc="" sunsc_mut=0 sunsc_rows=0
sunsc_test() { # <rm_rtsunscene.c>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -Wno-sign-compare '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -I"$rm_dir/header" -o "${tmp:?}/rm_rtsunscene_test" \
		tests/metal/rm_rtsunscene_test.c "$1" "$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" \
		"$rm_dir/rm_rttemporal.c" "$rm_dir/rm_rtgate.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
		src/common/shared/shared.c -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_rtsunscene_test" > "${tmp:?}/out" 2>&1
}
if ! sunsc_test "$rm_dir/rm_rtsunscene.c"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtsunscene_test.c failed or does not compile"
else
	sunsc=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtsunscene_test: //')
	case $sunsc in *", 0 failed") ;; *) bad "tests/metal/rm_rtsunscene_test.c printed no result line"; sunsc="";; esac
	cat > "${tmp:?}/sunsc" <<'EOF'
RM_RTSun_Init~RM_RTSun_SkyForget();~
RM_RTSun_Line~low && RM_Effect(r_rt_sun_low)~low && !RM_Effect(r_rt_sun_low)
RM_RTSun_Primary~rm_rtsun_table_find_low(sun_table, sun_ntable, key)~NULL
RM_RTSun_Measure~sun_entry_low = rm_rtsun_table_find_low(sun_table, sun_ntable, key);~
RM_RTSun_NoSky~ || RM_RTSun_EntityHas(RM_RTSun_FaceSky)~
RM_RTSun_ViewNoWater~RM_RTSun_EntityHas(RM_RTSun_FaceWarp)~0
RM_RTSun_SkyBuild~(double)m->leafs[i].nummarksurfaces + ~
RM_RTSun_SkyBuild~ + (double)((n + 7) >> 3)~
RM_RTSun_SkyBuild~work += (double)odd * (double)m->numleafs;~
RM_RTSun_SkyBuild~work += (double)sun_sky_nlist * (double)m->numleafs;~
RM_RTSun_SkyAsk~(f->cluster != l->cluster) &&~(f->cluster != l->cluster) && (y > 1) &&
RM_RTSun_SkyAsk~y = rm_rtsun_swept(lo, hi, fs, SUN_SKY_ROOM);~y = (fs != NULL);
RM_RTSun_NoSky~const int c = pass ? r_viewcluster2 : r_viewcluster;~const int c = r_viewcluster;
RM_RTSun_ViewNoWater~const int c = pass ? r_viewcluster2 : r_viewcluster;~const int c = r_viewcluster;
RM_RTSun_ViewNoWater~ || r_novis->value~
RM_RTSun_ViewNoWater~ || r_lockpvs->value~
RM_RTSun_SkyBuild~l->contents & SUN_SKY_ODD~l->contents & (SUN_SKY_ODD & ~CONTENTS_WINDOW)
RM_RTSun_SkyBuild~l->contents & SUN_SKY_ODD~l->contents & (SUN_SKY_ODD & ~CONTENTS_AUX)
RM_RTSun_SkyBuild~l->contents & SUN_SKY_ODD~l->contents & (SUN_SKY_ODD & ~CONTENTS_LAVA)
RM_RTSun_SkyBuild~l->contents & SUN_SKY_ODD~l->contents & (SUN_SKY_ODD & ~CONTENTS_SLIME)
RM_RTSun_SkyBuild~l->contents & SUN_SKY_ODD~l->contents & (SUN_SKY_ODD & ~CONTENTS_MIST)
EOF
	if [ "$mskip" != 1 ]; then
	while IFS='~' read -r ss_fn ss_from ss_to; do
		sunsc_rows=$((sunsc_rows + 1))
		ss_t=$(fn_sub "$rm_dir/rm_rtsunscene.c" "$ss_fn" "$ss_from" "$ss_to" "${tmp:?}/rm_rtsunscene_mut.c")
		rc=0
		sunsc_test "${tmp:?}/rm_rtsunscene_mut.c" || rc=$?
		if [ "$ss_t" != 1 ] || [ "$rc" = 99 ]; then
			cat "${tmp:?}/out"
			bad "the sun's scene mutant of $ss_fn ($ss_from) does not compile, or its target is there $ss_t times, not once"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_rtsunscene_test.c passes the mutant of $ss_fn ($ss_from -> $ss_to)"
		else
			sunsc_mut=$((sunsc_mut + 1))
		fi
	done < "${tmp:?}/sunsc"
	[ "$sunsc_mut" = "$sunsc_rows" ] || bad "tests/metal/rm_rtsunscene_test.c refused $sunsc_mut of its $sunsc_rows mutants"
	fi
fi
seg 7.1 "; the sun's map ${sunsc:-host test}, $sunsc_mut mutants refused"
# the brightness that follows the light in view, and the live returned light's choice of a light (TASK433)
math_plain rm_rtexp_test
math_mutants rm_rtexp_test mtl_rtexp_math.h <<'EOT'
s/return ((v >= lo) && (v <= hi)) ? 1 : 0;/return ((v < lo) || (v > hi)) ? 0 : 1;/
s/0.0722f \* b) \/ k + /0.0722f * b) + /
s/ + MTL_RTEXP_AIR \* air) : 0.0f;/ + 0.0f * air) : 0.0f;/
s/return mtl_rtexp_in(k, MTL_RTEXP_MIN, 1.0f) ? k : 1.0f;/return mtl_rtexp_in(k, MTL_RTEXP_MIN, MTL_RTEXP_MAX) ? k : 1.0f;/
s/return mtl_rtexp_in(k, MTL_RTEXP_MIN, 1.0f) ? k : 1.0f;/return (k > 0.0f) ? 1.0f : 1.0f;/
s/if (!(l > 0.0f))/if (l < 0.0f)/
s/return n ? MTL_RTEXP_EXP2/return (n + 1u) ? MTL_RTEXP_EXP2/
s/MTL_RTEXP_EXP2(amount \* MTL_RTEXP_LOG2(want \/ mean))/MTL_RTEXP_EXP2(MTL_RTEXP_LOG2(want \/ mean))/
s/return (g < lo) ? lo : (g > hi) ? hi : g;/return (g < lo) ? lo : g;/
s/		dt -= fast;//
s/	a \*= MTL_RTEXP_EXP2(-1.442695f \* dt \/ MTL_RTEXP_TAU);/	a *= 0.9f;/
s/	if (a > knee)/	if (a < 0.0f)/
s/(over < dt) ? over : dt);/(over < dt) ? dt : dt);/
s/^		s.wait = 0.0f;//
s/float l = m \* MTL_RTEXP_HEAD;/float l = m;/
s/	if (l > MTL_RTEXP_KNEE)/	if (l > 99.0f)/
s/MTL_RTEXP_EXP2(contrast \* /MTL_RTEXP_EXP2(1.0f * contrast * 0.0f + /
EOT
math_mutants rm_rtexp_test mtl_rtlive_math.h <<'EOT'
s/	if (!(w > 0.0f))/	if (w < 0.0f)/
s/if (u \* p.sum < w)/if (u < 0.5f)/
s/return (p.w > 0.0f) ? p.sum \/ p.w : 0.0f;/return (p.w > 0.0f) ? 1.0f : 0.0f;/
s/if (!(facing > 0.9f) || !(off < room))/if (!(facing > 0.9f))/
s/if (!(facing > 0.9f) ||/if (!(facing > -9.0f) ||/
s/ \/ (1.0f + 0.15f \* (float)(dx \* dx + dy \* dy));/ + 0.0f * (float)(dx + dy);/
s/const int px = (a < 2) ? a : a + 3;/const int px = 2 * a;/
s/return (d < 0) ? -px : px;/return px;/
s/return mtl_rtlive_next(x + mtl_rtlive_next(y + mtl_rtlive_next(f)));/return mtl_rtlive_next(x + y + mtl_rtlive_next(f));/
EOT
seg 7.2 "; brightness and returned light ${math_said:-host test}, $math_mut mutants refused"
# the moving lights of the live light: an explosion is a ball of fire (TASK453)
math_plain rm_rtmove_test
math_mutants rm_rtmove_test mtl_rtmove_math.h <<'EOT'
s/const float whole = (float)(int)((left > 0.0f) ? ((left < 17.0f) ? left + 0.5f : 17.0f) : 0.0f);/const float whole = left;/
s/return (float)MTL_RTFIRE_STEPS - whole + /return whole + /
s/	if ((r != 1.0f) || (g != 0.5f)/	if ((r != 1.0f) || (g < 0.0f)/
s/!(whole <= (float)MTL_RTFIRE_STEPS)/(whole < 0.0f)/
s/!(off > -0.01f)/!(off > -0.9f)/
s/while ((i < 5) /while ((i < 4) /
s/if (!(age >= 0.0f) ||/if (/
s/	f.g = v\[1\] \* v\[2\];/	f.g = v[2];/
s/sum += ((w \& 1) ? -bow : bow)/sum += bow/
s/const float x = t \* \(.*\) + seed \* .*;/const float x = t * \1 + 0.0f * seed;/
s/if (!(h > 0.0f) ||/if (!(h > -99.0f) ||/
s/ \* (1.0f - x) \* (1.0f - x);/;/
s/ \/ (d2 + size \* size) / \/ (100.0f * MTL_RTS_SQRT(d2) + size * size) /
s/((h + soft) \/ /((MTL_RTS_SQRT(d2) + soft) \/ /
s/return (size > 0.0f) ? mtl_rtfire_add/return (size < 0.0f) ? mtl_rtfire_add/
s/if ((size > 0.0f) \&\& (size <= MTL_RTSHOT))/if (size < 0.0f)/
s/return (size > MTL_RTSHOT) ? MTL_RTFIRE_RETURN/return (size > 0.0f) ? MTL_RTFIRE_RETURN/
s/#define MTL_RTSHOT 0.25f/#define MTL_RTSHOT 90.0f/
s/#define MTL_RTSHOT_WHOLE 128.0f/#define MTL_RTSHOT_WHOLE 1.0f/
s/#define MTL_RTSHOT_WHOLE 128.0f/#define MTL_RTSHOT_WHOLE 190.0f/
s/left \* t \* t \* (3.0f - 2.0f \* t)/left * (float)(t >= 0.5f)/
s/MTL_RTS_SQRT((along > 0.0f) ? along : 0.0f)/mtl_rts_octagon((int)q.x, (along > 0.0f) ? (int)q.y : 0)/
s/return ((h >= 0.0f) \&\& (left > 0.0f))/return (left > 0.0f)/
s/return (size > MTL_RTSHOT) ? MTL_RTFIRE_RETURN : 1.0f;/return (size > MTL_RTSHOT) ? MTL_RTFIRE_RETURN : MTL_RTFIRE_RETURN;/
s/if (s.ok \&\& !(ha > 0.0f))/if (s.ok \&\& (ha < -1.0e9f))/
s/else if (s.ok \&\& !(hb > 0.0f))/else if (s.ok \&\& (hb < -1.0e9f))/
s/(to \/ rb - from \/ ra)/(to \/ rb + from \/ ra)/
s/ + mtl_rts_dot(n, u) \* (1.0f \/ ra - 1.0f \/ rb);/;/
s/h2 = mtl_rts_dot(q, q) + thick \* thick;/h2 = mtl_rts_dot(q, q) + 0.0f * thick;/
s/MTL_RTBEAM_POWER \* sum \* (1.0f - x) \* (1.0f - x)/MTL_RTBEAM_POWER * sum/
s/return mtl_rtbeam_add(p, n, o, e, reach, -size);/return mtl_rtbeam_add(p, n, o, e, reach, -2.0f * size);/
s/(t < 1.0f - end) ? t : 1.0f - end) : end/(t < 1.0f) ? t : 1.0f) : 0.0f/
s/end = (len > 2.0f \* MTL_RTBEAM_END) ? MTL_RTBEAM_END \/ len : 0.5f;/end = MTL_RTBEAM_END \/ len;/
s/	s = mtl_rtbeam_before(p, n, o, e);/	s.a = mtl_rts_v3(o.x - p.x, o.y - p.y, o.z - p.z); s.b = mtl_rts_v3(e.x - p.x, e.y - p.y, e.z - p.z); s.ok = (int)(0.0f * n.x);/
EOT
seg 7.3 "; moving lights ${math_said:-host test}, $math_mut mutants refused"

# the mood of the Ray traced look (TASK446): common/mtl_mood_math.h. What keeps its colour, the cold dark that
# is still read, the light that loses warmth and not brightness, and the limits of the brightness with the mood.
math_plain rm_mood_test
math_mutants rm_mood_test mtl_mood_math.h <<'EOT'
s/return 0.06f \* r + 0.58f \* g + 0.36f \* b;/return 0.2126f * r + 0.7152f * g + 0.0722f * b;/
s/#define MTL_MOOD_LIFT 2.0f/#define MTL_MOOD_LIFT 0.0f/
s/#define MTL_MOOD_COLD_R 0.72f/#define MTL_MOOD_COLD_R 1.2f/
s/#define MTL_MOOD_BROWN_LO 0.55f/#define MTL_MOOD_BROWN_LO 0.12f/
s/return mtl_mood_step(MTL_MOOD_SAT_LO, MTL_MOOD_SAT_HI, (mx - mn) \/ mx) \*/return/
s/o.b = b + (y \* 1.17f - b) \* k;/o.b = b + (y * 0.5f - b) * k;/
s/#define MTL_MOOD_ADAPT_MAX 1.6f/#define MTL_MOOD_ADAPT_MAX 4.0f/
s/	if (!(v > lo))/	if (v < lo)/
s/#define MTL_MOOD_FADE_DARK 0.6f/#define MTL_MOOD_FADE_DARK 0.0f/
s/const float dark = 1.0f - mtl_mood_step(0.0f, MTL_MOOD_DARK_END, y);/const float dark = 1.0f;/
s/return n + MTL_MOOD_LIFT \* n \* q \* q;/return n + 12.0f * MTL_MOOD_LIFT * n * q * q;/
s/float q = 1.0f - ((n < 1.0f) ? n : 1.0f);/float q = 1.0f - n;/
s/ \* (1.0f - mtl_mood_step(0.78f, 0.96f, t));/;/
s/#define MTL_MOOD_LIVE 0.12f/#define MTL_MOOD_LIVE 1.0f/
s/#define MTL_MOOD_FLASH 0.5f/#define MTL_MOOD_FLASH 1.0f/
s/#define MTL_MOOD_FLASH_REACH 0.3f/#define MTL_MOOD_FLASH_REACH 1.0f/
s/	o.g \*= gain;/	o.g *= 1.0f;/
s/	if (!(y >= least))/	if (y < 0.0f)/
s/		o.b += add \* 1.17f;/		o.b += add * 0.5f;/
s/return mtl_mood_step(0.25f, 0.4f, t) \*/return mtl_mood_step(0.08f, 0.25f, t) */
s/	if (!on || !(v > 0.0f))/	if (!on)/
s/const float w = s \* (1.0f - mtl_mood_keep(r, g, b));/const float w = (0.5f + 0.5f * s) * (1.0f - mtl_mood_keep(r, g, b));/
s/	if (!(up < 1.0f + MTL_MOOD_LIFT))/	if (up < 0.0f)/
s/mtl_mood_light(r, g, b, mtl_mood_cool(MTL_MOOD_MODEL, s));/mtl_mood_light(r, g, b, MTL_MOOD_MODEL);/
s/return (full > 0.0f) ? powf(full, s) : 0.0f;/return (full > 0.0f) ? powf(full, 0.5f + 0.5f * s) : 0.0f;/
s/return without + (with - without) \* s;/return without + (with - without) * s * s;/
s/return k \* s \* (2.0f - s);/return k * s;/
s/return n + MTL_MOOD_LIFT \* n \* q \* q;/return n + MTL_MOOD_LIFT * n;/
s/return share + (1.0f - share) \* knee \/ (p + knee);/return share + (1.0f - share) * knee \/ (p + 1.0f);/
s/const float p = (y > 0.0f) ? y : 0.0f;/const float p = y;/
s/return (g > 0.0f) ? (int)((float)i \* g + 0.5f) : 0;/return i;/
s/const float gain = 1.0f + (MTL_MOOD_MODEL_DIM - 1.0f) \* s, /const float gain = 1.0f, /
EOT
seg 7.22 "; mood ${math_said:-host test}, $math_mut mutants refused"

# the RT-primary presentation's direct light (TASK188, PM6): rm_rtdir.c and common/mtl_rtdir_math.h, with
# rm_rtshadow.c for the view's inverse, rm_rtgate.c for the mode and its overlay (and the effect table's host
# stubs it takes its switches from), rm_rt.c and rm_pure.c
rtdir=""
rtdir_sky=0
rtdir_bounce=0
rtdir_detail=0
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"$rm_dir" \
	-o "${tmp:?}/rm_rtdir_test" tests/metal/rm_rtdir_test.c "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
	"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
	"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtdir_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtdir_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtdir_test.c failed"
else
	rtdir=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtdir_test: //')
	case $rtdir in *", 0 failed") ;; *) bad "tests/metal/rm_rtdir_test.c printed no result line"; rtdir="";; esac
	# the sky light's and the sun's mutants (TASK189), refused inside the test, which counts them
	rtdir_sky=$(sed -n 's/^rm_rtdir_test: \([0-9][0-9]*\) sky mutants refused$/\1/p' "${tmp:?}/out" | tail -n 1)
	case $rtdir_sky in [1-9]*) ;; *) bad "tests/metal/rm_rtdir_test.c printed no sky mutant count"; rtdir_sky=0;; esac
	# the bounce's mutants (TASK189 slice 2), likewise
	rtdir_bounce=$(sed -n 's/^rm_rtdir_test: \([0-9][0-9]*\) bounce mutants refused$/\1/p' "${tmp:?}/out" | tail -n 1)
	case $rtdir_bounce in [1-9]*) ;; *) bad "tests/metal/rm_rtdir_test.c printed no bounce mutant count"; rtdir_bounce=0;; esac
	# the wall detail's mutants (TASK432), likewise
	rtdir_detail=$(sed -n 's/^rm_rtdir_test: \([0-9][0-9]*\) detail mutants refused$/\1/p' "${tmp:?}/out" | tail -n 1)
	case $rtdir_detail in [1-9]*) ;; *) bad "tests/metal/rm_rtdir_test.c printed no detail mutant count"; rtdir_detail=0;; esac
fi
seg 7.5 "; direct light ${rtdir:-host test}"
# Scratch mutants of rm_rtdir.c the test must fail (TASK188 slice 3c): the exposure fit's line test with a
# leaf never solid, a split segment's first half sent down the wrong side, a point at 0 put behind, the
# depth cap a level deeper, the visit cap gone; the fixtures sampled; the luxel's s without texturemins;
# the sample stride rounded down; and five of TASK433's rules, three of TASK453's and five of TASK454's, named below
rtdir_mutants=0
if [ -n "$rtdir" ]; then
	mkdir "${tmp:?}/dirm"
	if [ "$mskip" != 1 ]; then
	for dm in leaf-never-solid sides-swapped front-zero-behind depth-cap-off visits-uncapped fixtures-sampled \
		luxel-s-unshifted every-floor head-not-told adapt-no-sky reach-for-all no-sun-lit live-every-view \
		fire-by-steps fire-unmarked fire-shades \
		beam-flickers beam-of-a-point beam-thin beams-over-lights beams-in-order; do
		case $dm in
			leaf-never-solid) sed 's/return !(nd.contents & RM_RTDIR_CONTENTS_SOLID);/return 1;/' ;;
			sides-swapped) sed 's/rm_rtdir_clear_node(t, nd.child\[side\], a, mid, depth + 1)/rm_rtdir_clear_node(t, nd.child[!side], a, mid, depth + 1)/' ;;
			front-zero-behind) sed 's/side = front < 0;/side = front <= 0;/' ;;
			depth-cap-off) sed 's/(depth > RM_RTDIR_FIT_DEPTH)/(depth > RM_RTDIR_FIT_DEPTH + 1)/' ;;
			visits-uncapped) sed 's/if (t->visits >= t->cap)/if (0)/' ;;
			fixtures-sampled) sed 's/(RM_RTDIR_SURF_LIGHT | RM_RTDIR_SURF_TRANS33/(RM_RTDIR_SURF_TRANS33/' ;;
			luxel-s-unshifted) sed 's/vecs\[a\]\[3\] - texturemins\[a\]/vecs[a][3] - (a ? texturemins[a] : 0)/' ;;
			# TASK433: the exposure the light is shown at; a term left out; a rocket's reach an explosion's; a map without a sun; a debug view
			head-not-told) sed 's/v->bounce\[1\] = v->exposure \* MTL_RTEXP_HEAD;/v->bounce[1] = v->exposure;/' ;;
			adapt-no-sky) sed 's/^\t\tv->sky\[i\] \*= k;//' ;;
			reach-for-all) sed 's/- 1.0f) \* size \* size;/- 1.0f) * ((size > 0.0f) ? 1.0f : 0.0f);/' ;;
			no-sun-lit) sed 's/if (!(m > 0.0f) || !(strength > 0.0f))/if (m < 0.0f)/' ;;
			live-every-view) sed 's/mtl_rtsky_bounces(show, scale)/mtl_rtsky_bounces(0u * show, scale)/' ;;
			# TASK453: a ball of fire that jumps with the client's steps; one lit by gl1's rule; an explosion's model that shades
			fire-by-steps) sed 's/d->color\[2\], steps - floorf(steps));/d->color[2], 0.0f * steps);/' ;;
			fire-unmarked) sed 's/^\td->color\[3\] = f.size;//' ;;
			fire-shades) sed 's/return (flags \& (RM_RF_FULLBRIGHT | RM_RF_NOSHADOW | RM_RF_WEAPONMODEL)) ==/return (flags \& RM_RF_WEAPONMODEL) ==/' ;;
			# TASK454: a laser in the colour of this picture; a spark that lights; a fat one no stronger; one that takes a light's place; the first ones, not the nearest
			beam-flickers) sed 's/const int at = .*;/const int at = (index \& 0xff) + 0 * i;/' ;;
			beam-of-a-point) sed 's/!(len2 > 1.0f) ||/(len2 < 0.0f) ||/' ;;
			beam-thin) sed 's/ \* sqrtf(thick \/ RM_RTDIR_BEAM_THIN)//' ;;
			beams-over-lights) sed 's/^\t\td\[k++\] = beams\[at\];/\t\td[--max] = beams[at];/' ;;
			beams-in-order) sed 's/if ((i == 0) || (far < best))/if ((i == 0) || (far < best - 1.0e12f))/' ;;
			every-floor) sed 's|return 1 + (total - 1) / cap;|return total / cap;|' ;;
		esac < "$rm_dir/rm_rtdir.c" > "${tmp:?}/dirm/rm_rtdir.c"
		if cmp -s "$rm_dir/rm_rtdir.c" "${tmp:?}/dirm/rm_rtdir.c"; then
			bad "the exposure-fit mutant ($dm) changed nothing"
		# shellcheck disable=SC2086 # flags is a word list
		elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"$rm_dir" \
			-o "${tmp:?}/dirm/t" tests/metal/rm_rtdir_test.c "${tmp:?}/dirm/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
			"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
			"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/dirm.out" 2>&1; then
			cat "${tmp:?}/dirm.out"
			bad "the exposure-fit mutant ($dm) does not compile"
		elif "${tmp:?}/dirm/t" > "${tmp:?}/dirm.out" 2>&1; then
			bad "tests/metal/rm_rtdir_test.c passes the exposure-fit mutant ($dm)"
		else
			rtdir_mutants=$((rtdir_mutants + 1))
		fi
	done
	fi
fi
# FIX197: the reload key with the lightmap array's term dropped (lmtex-dropped) must fail the reload test
# by its own line, a same-name reload at the same address with a new array kept
rtdir_reload=0
if [ -n "$rtdir" ]; then
	sed 's/ && (last_lmtex == lmtex);/ \&\& ((last_lmtex == lmtex) || 1);/' < "$rm_dir/rm_rtdir.c" > "${tmp:?}/dirm/rm_rtdir.c"
	if cmp -s "$rm_dir/rm_rtdir.c" "${tmp:?}/dirm/rm_rtdir.c"; then
		bad "the reload mutant (lmtex-dropped) changed nothing"
	# shellcheck disable=SC2086 # flags is a word list
	elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"$rm_dir" \
		-o "${tmp:?}/dirm/t" tests/metal/rm_rtdir_test.c "${tmp:?}/dirm/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
		"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
		"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/dirm.out" 2>&1; then
		cat "${tmp:?}/dirm.out"
		bad "the reload mutant (lmtex-dropped) does not compile"
	elif "${tmp:?}/dirm/t" > "${tmp:?}/dirm.out" 2>&1; then
		bad "tests/metal/rm_rtdir_test.c passes the reload mutant (lmtex-dropped)"
	elif ! grep -qxF 'reload: a same-name reload with a new lightmap array is not built again' "${tmp:?}/dirm.out"; then
		cat "${tmp:?}/dirm.out"
		bad "tests/metal/rm_rtdir_test.c refuses the reload mutant (lmtex-dropped) for another reason"
	else
		rtdir_reload=1
	fi
fi
# TASK432: the tilt of a bump packed on one pair of axes and read on another, by the round trip's own line:
# the two swapped and one turned about, one turned about in the packing, the second left out, and the
# trace's pair taken for another wall
if [ -n "$rtdir" ] && [ "$mskip" != 1 ]; then
	mkdir -p "${tmp:?}/dirm/inc/common"
	for dm in axes-swapped axis-turned axis-dropped axes-apart; do
		case $dm in
			axes-swapped) sed 's/LEAN(n, mtl_detail_unpack(first), a, mtl_detail_unpack(second), b))/LEAN(n, mtl_detail_unpack(second), a, -mtl_detail_unpack(first), b))/' ;;
			axis-turned) sed 's/a = second ? MTL_DETAIL_CROSS(n, first) : first;/a = second ? MTL_DETAIL_CROSS(first, n) : first;/' ;;
			axis-dropped) sed 's/a, mtl_detail_unpack(second), b))/a, 0.0f * mtl_detail_unpack(second), b))/' ;;
			axes-apart) sed 's/a = mtl_detail_axis(n), b = MTL_DETAIL_CROSS(n, a);/a = mtl_detail_axis(MTL_DETAIL_V3(-n.x, n.y, n.z)), b = MTL_DETAIL_CROSS(n, a);/' ;;
		esac < "$rm_dir/common/mtl_detail_math.h" > "${tmp:?}/dirm/inc/common/mtl_detail_math.h"
		if cmp -s "$rm_dir/common/mtl_detail_math.h" "${tmp:?}/dirm/inc/common/mtl_detail_math.h"; then
			bad "the detail's tilt mutant ($dm) changed nothing"
		# shellcheck disable=SC2086 # flags is a word list
		elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"${tmp:?}/dirm/inc" -I"$rm_dir" \
			-o "${tmp:?}/dirm/t" tests/metal/rm_rtdir_test.c "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
			"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
			"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/dirm.out" 2>&1; then
			cat "${tmp:?}/dirm.out"
			bad "the detail's tilt mutant ($dm) does not compile"
		elif "${tmp:?}/dirm/t" > "${tmp:?}/dirm.out" 2>&1; then
			bad "tests/metal/rm_rtdir_test.c passes the detail's tilt mutant ($dm)"
		elif ! grep -qxF 'detail: a bump is not read back as it was packed' "${tmp:?}/dirm.out"; then
			cat "${tmp:?}/dirm.out"
			bad "tests/metal/rm_rtdir_test.c refuses the detail's tilt mutant ($dm) for another reason"
		else
			rtdir_detail=$((rtdir_detail + 1))
		fi
	done
fi
# TASK429: the rivets' arithmetic in the same header, each rule left out once and refused by the line of
# test_detail_rivets that is its own: no rivet worn flat, all of a panel with one number, all of one size, the
# outline a circle, the outline beyond its limits, the head ending at the circle and not at its outline, the
# crown as steep as the foot, and a place that gives no number: the middle, a blur that is none, a place that
# is none
rtdir_rivets=0
if [ -n "$rtdir" ] && [ "$mskip" != 1 ]; then
	mkdir -p "${tmp:?}/dirm/inc/common"
	for dm in states-no-flat rivets-one-number sizes-alike outline-circle outline-wide head-round crown-steep \
		middle-unguarded blur-unheld place-unguarded; do
		case $dm in
			states-no-flat) dline="detail: the rivets' states are not in their shares"
				sed 's/(s < MTL_DETAIL_RIVET_FLAT) ? MTL_DETAIL_RIVET_IS_FLAT/(s < MTL_DETAIL_RIVET_GONE) ? MTL_DETAIL_RIVET_IS_FLAT/' ;;
			rivets-one-number) dline="detail: a rivet has not its own number"
				sed 's/return mtl_detail_hash(panel ^ ((unsigned)i \* 0x27d4eb2du + 77u));/return mtl_detail_hash(panel ^ ((unsigned)i * 0u + 77u));/' ;;
			sizes-alike) dline="detail: a rivet's shape is not its own"
				sed 's/r\.size = 1\.38f + 0\.48f \* mtl_detail_rand(own, 4);/r.size = 1.38f + 0.48f * 0.5f;/' ;;
			outline-circle) dline="detail: a rivet's outline is a circle"
				sed 's/r\.oval = 0\.025f + 0\.04f \* mtl_detail_rand(own, 11);/r.oval = 0.0f * mtl_detail_rand(own, 11);/' ;;
			outline-wide) dline="detail: a rivet's outline leaves its limits"
				sed 's/r\.lobes = 0\.034f \* mtl_detail_rand(own, 12);/r.lobes = 0.34f * mtl_detail_rand(own, 12);/' ;;
			head-round) dline="detail: a rivet's head does not end at its outline"
				sed 's|rad = d / mtl_detail_rivet_edge(r, ux, uy);|rad = d;|' ;;
			crown-steep) dline="detail: a rivet's head is no flattened dome"
				sed 's|return r\.high \* (0\.2f \* mtl_clamp01(way / r\.crown) + t \* (0\.28f + 0\.52f \* t));|return r.high * (1.0f * mtl_clamp01(way / r.crown) + t * (0.28f + 0.52f * t));|' ;;
			middle-unguarded) dline="detail: a rivet's head gives what is no number"
				sed 's|k = (d > 1\.0e-6f) ? 1\.0f / d : 0\.0f;|k = 1.0f / d;|' ;;
			blur-unheld) dline="detail: a rivet's head gives what is no number"
				sed 's/const float e = (soft > 0\.02f) ? ((soft < 0\.5f) ? soft : 0\.5f) : 0\.02f;/const float e = soft;/' ;;
			place-unguarded) dline="detail: a rivet's head gives what is no number"
				sed 's/if (!(d2 < 64\.0f))/if (d2 >= 64.0f)/' ;;
		esac < "$rm_dir/common/mtl_detail_math.h" > "${tmp:?}/dirm/inc/common/mtl_detail_math.h"
		if cmp -s "$rm_dir/common/mtl_detail_math.h" "${tmp:?}/dirm/inc/common/mtl_detail_math.h"; then
			bad "the rivets' mutant ($dm) changed nothing"
		# shellcheck disable=SC2086 # flags is a word list
		elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"${tmp:?}/dirm/inc" -I"$rm_dir" \
			-o "${tmp:?}/dirm/t" tests/metal/rm_rtdir_test.c "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
			"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
			"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/dirm.out" 2>&1; then
			cat "${tmp:?}/dirm.out"
			bad "the rivets' mutant ($dm) does not compile"
		elif "${tmp:?}/dirm/t" > "${tmp:?}/dirm.out" 2>&1; then
			bad "tests/metal/rm_rtdir_test.c passes the rivets' mutant ($dm)"
		elif ! grep -qxF "$dline" "${tmp:?}/dirm.out"; then
			cat "${tmp:?}/dirm.out"
			bad "tests/metal/rm_rtdir_test.c refuses the rivets' mutant ($dm) for another reason"
		else
			rtdir_rivets=$((rtdir_rivets + 1))
		fi
	done
fi
# TASK451: a wall's shine by its class (common/mtl_material_math.h), each mutant refused by the line of test_material
# that is its own: a wall by its class sending a mirror ray, a class's code that is a tilt's, the wear past its
# limits, grey steel taken for a stain, a stain that shines as the steel, a shine that never fades with the
# distance, a place without polish that shines, one width for every class, a worn edge darker than its plate, a
# slant that is not 1 straight on, a highlight past the picture's limit, a wear whose ends have an edge, a light
# texel that keeps all of its polish, and a blurred texel read at every distance
rtdir_material=0
if [ -n "$rtdir" ] && [ "$mskip" != 1 ]; then
	mkdir -p "${tmp:?}/dirm/incm/common"
	for dm in class-mirrors code-a-tilt wear-unheld steel-stained stain-shines never-fades dirt-shines widths-alike \
		edge-darker slant-none top-none ease-none even-none blurs-far; do
		case $dm in
			class-mirrors) dline="material: a wall by its class sends a mirror ray"
				sed 's/return !classed && (polish \* 3\.0f/return (classed >= 0) \&\& (polish * 3.0f/' ;;
			code-a-tilt) dline="material: a class's code is a tilt's or none"
				sed 's/return (float)(1 + ((width > 0)/return (float)(4 + ((width > 0)/' ;;
			wear-unheld) dline="material: the wear leaves its limits"
				sed 's/return !(w > -1\.0f) ? -1\.0f : (w > 1\.0f) ? 1\.0f : w;/return w;/' ;;
			steel-stained) dline="material: grey steel is stained or rust is not"
				sed 's/#define MTL_MATERIAL_GREY 0\.2f/#define MTL_MATERIAL_GREY 0.0f/' ;;
			stain-shines) dline="material: a stain shines as the steel"
				sed 's/ \* (1\.0f - mtl_clamp01(dulls) \* mtl_clamp01(stained));/ * (1.0f - 0.0f * mtl_clamp01(dulls) * mtl_clamp01(stained));/' ;;
			never-fades) dline="material: the shine does not fade with the distance"
				sed 's/return (f > 0\.0f) ? ((f < 1\.0f) ? f : 1\.0f) : 0\.0f;/return (f > 0.0f) ? 1.0f : 0.0f;/' ;;
			dirt-shines) dline="material: a place without polish shines"
				sed 's/return MTL_MATERIAL_GAIN \* p \* p;/return MTL_MATERIAL_GAIN * (0.25f + 0.75f * p);/' ;;
			widths-alike) dline="material: a rough class's highlight is no wider than a smooth one's"
				sed 's/((width >= MTL_MATERIAL_NARROW) ? 0\.48f : (width == MTL_MATERIAL_MIDDLE) ? 0\.62f : 0\.75f)/((width >= MTL_MATERIAL_NARROW) ? 0.62f : 0.62f)/' ;;
			edge-darker) dline="material: a worn edge is darker than its plate"
				sed 's/((p < MTL_MATERIAL_DARKEST) ? p : MTL_MATERIAL_DARKEST)/p/' ;;
			slant-none) dline="material: the slant is not 1 straight on and more along the face"
				sed 's/return (s > 0\.0f) ? 1\.0f + MTL_MATERIAL_SLANT \* (s \* s \* s) : 1\.0f;/return 1.0f + MTL_MATERIAL_SLANT * (s * s * s);/' ;;
			ease-none) dline="material: a worn place has an edge"
				sed 's/return w \* (1\.5f - 0\.5f \* (w \* w));/return w;/' ;;
			even-none) dline="material: a light texel shines towards white"
				sed 's/return MTL_SQRT(1\.0f - s \* (1\.0f - level \/ own));/return (s >= 0.0f) ? 1.0f : 0.0f;/' ;;
			blurs-far) dline="material: a far wall's wear is read at a fixed level"
				sed 's/mtl_clamp01(2\.0f - 2\.0f \* texels)/1.0f/' ;;
			top-none) dline="material: a class's highlight passes the picture's limit"
				sed 's/return (classed && (lim > MTL_MATERIAL_TOP)) ? MTL_MATERIAL_TOP : lim;/return (classed \&\& (lim > 1.0e9f)) ? MTL_MATERIAL_TOP : lim;/' ;;
		esac < "$rm_dir/common/mtl_material_math.h" > "${tmp:?}/dirm/incm/common/mtl_material_math.h"
		if cmp -s "$rm_dir/common/mtl_material_math.h" "${tmp:?}/dirm/incm/common/mtl_material_math.h"; then
			bad "the material's mutant ($dm) changed nothing"
		# shellcheck disable=SC2086 # flags is a word list
		elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"${tmp:?}/dirm/incm" -I"$rm_dir" \
			-o "${tmp:?}/dirm/t" tests/metal/rm_rtdir_test.c "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
			"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
			"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/dirm.out" 2>&1; then
			cat "${tmp:?}/dirm.out"
			bad "the material's mutant ($dm) does not compile"
		elif "${tmp:?}/dirm/t" > "${tmp:?}/dirm.out" 2>&1; then
			bad "tests/metal/rm_rtdir_test.c passes the material's mutant ($dm)"
		elif ! grep -qxF "$dline" "${tmp:?}/dirm.out"; then
			cat "${tmp:?}/dirm.out"
			bad "tests/metal/rm_rtdir_test.c refuses the material's mutant ($dm) for another reason"
		else
			rtdir_material=$((rtdir_material + 1))
		fi
	done
fi
seg 7.6 ", $rtdir_detail detail mutants, $rtdir_rivets rivet mutants, $rtdir_material material mutants, $rtdir_mutants fit mutants, $rtdir_reload reload mutant, $rtdir_sky sky mutants and $rtdir_bounce bounce mutants refused"

# TASK435: work that TASK414 and TASK419 leave out, counted on the host (test_counts of rm_rtdir_test.c, which ran with the
# rest above; "-counts" runs it alone): the cells tried and the lights listed when a map loads, and the shadow rays of a
# pixel. Mutants that do each of them again are built into one program, and it must fail by the names of them all and
# by no other. Fields of a table: the build, file, function, from, to, the count's name.
cnt_take() { # <build> <table> <dir>: that build's mutants made in <dir>, over copies of the files they change; their names in <dir>/want
	cnt_n=0
	: > "$3/want"
	while IFS='~' read -r cn_b cn_f cn_fn cn_from cn_to cn_name; do
		[ "$cn_b" = "$1" ] || continue
		[ -f "$3/$cn_f.mut" ] || cp "$rm_dir/$cn_f" "$3/$cn_f"
		mv "$3/$cn_f" "$3/$cn_f.mut"
		cn_t=$(fn_sub "$3/$cn_f.mut" "$cn_fn" "$cn_from" "$cn_to" "$3/$cn_f")
		[ "$cn_t" = 1 ] || bad "the count's mutant of $cn_fn: its target is there $cn_t times, not once: $cn_from"
		echo "$cn_name" >> "$3/want"
		cnt_n=$((cnt_n + 1))
	done < "$2"
	LC_ALL=C sort -o "$3/want" "$3/want"
}
cnt_named() { # <status> <output> <dir>: 0 when a run failed by the names in <dir>/want and by no other
	sed -n 's/^FAIL .* (\(.*\), step .*/\1/p' "$2" | LC_ALL=C sort -u > "$3/got"
	[ "$1" != 0 ] && [ "$cnt_n" -gt 0 ] && cmp -s "$3/want" "$3/got" && ! grep '^FAIL ' "$2" | grep -vF ', step ' > /dev/null && return 0
	cat "$2"
	bad "the counts are not red by name (status $1; < the work done again, > what the test named)"
	diff "$3/want" "$3/got"
	return 1
}
cnt_dir=${tmp:?}/cnt cnt_mut=0
mkdir -p "$cnt_dir/$rm_dir" "$cnt_dir/tests/metal"
if [ -n "$rtdir" ] && [ "$mskip" != 1 ]; then
	cp -R "$rm_dir/common" "$rm_dir/header" "$rm_dir/rm_rtdir.c" "$cnt_dir/$rm_dir/"
	cp -R src/client/refresh/constants "$cnt_dir/src/client/refresh/"
	cp tests/metal/rm_rtdir_test.c tests/metal/rm_rtfx_host.h "$cnt_dir/tests/metal/"
	cat > "$cnt_dir/sites" <<'EOF'
1~rm_rtdir.c~rm_rtdir_grid_pass~dim[2] * cell) > r * r)~dim[2] * cell) < 0.0)~cells tried for far lights
1~rm_rtdir.c~rm_rtdir_grid_span~*a = (fa > 0.0) ? (unsigned)fa : 0u;~*a = 0u;~cells tried for a map's lights
1~rm_rtdir.c~rm_rtdir_grid_pass~if (dy + rm_rtdir_grid_gap2(~if (0.0 * dy * rm_rtdir_grid_gap2(~lights listed in the cells
1~common/mtl_rtdir_math.h~mtl_rtdir_weight~return (w < 1.0f) ? ((w > 0.0f) ? w : 0.0f) : 1.0f;~return (w < 1.0f) ? 1.0f : 1.0f;~shadow rays
EOF
	cnt_take 1 "$cnt_dir/sites" "$cnt_dir/$rm_dir"
	# shellcheck disable=SC2086 # flags is a word list
	if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"$rm_dir" \
		-o "$cnt_dir/t" "$cnt_dir/tests/metal/rm_rtdir_test.c" "$cnt_dir/$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
		"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
		"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
		cat "${tmp:?}/cc.out"
		bad "the counts' mutants of rm_rtdir.c do not compile"
	else
		rc=0
		"$cnt_dir/t" -counts > "$cnt_dir/out" 2>&1 || rc=$?
		! cnt_named "$rc" "$cnt_dir/out" "$cnt_dir/$rm_dir" || cnt_mut=$cnt_n
	fi
fi
seg 7.61 "; work left out counted on the host, $cnt_mut mutants refused by name"

# TASK447: the sun's width and the table's low rows. test_sun_width of rm_rtdir_test.c ("-sun" runs it alone) and
# test_low of rm_rtsun_test.c ran above; each mutant here must compile and fail its test. "~" between the test, the file,
# the function, what is taken out and what is put in: the rays gathered in the middle, a ray no longer of unit length,
# a disc that is an ellipse, one turned over where the sun is under the horizon, a width of 0 that moves the ray, the
# rays of a pixel in one line or all in one ring, the width taken for its half, no end to the width, a width that is no number; the word "low" read without its blank, a
# low row taken for a second row of its map, and the look-ups that give each other's rows
sunw_dir=${tmp:?}/sunw sunw_mut=0 sunw_rows=0
if [ -n "$rtdir" ] && [ -n "$rtsun" ] && [ "$mskip" != 1 ]; then
	mkdir -p "$sunw_dir/$rm_dir" "$sunw_dir/tests/metal"
	cp -R "$rm_dir/common" "$rm_dir/header" "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtsun.c" "$sunw_dir/$rm_dir/"
	cp -R src/client/refresh/constants "$sunw_dir/src/client/refresh/"
	cp tests/metal/rm_rtdir_test.c tests/metal/rm_rtsun_test.c tests/metal/rm_rtfx_host.h "$sunw_dir/tests/metal/"
	cat > "$sunw_dir/rows" <<'EOF'
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_dir~spread * MTL_SQRT(w)~spread * w
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_dir~1.0f / MTL_SQRT(1.0f + r * r)~1.0f + 0.0f * r
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_dir~c = r * MTL_RTAO_COS(~c = 0.5f * r * MTL_RTAO_COS(
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_dir~(l.z >= 0.0f) ? 1.0f : -1.0f~(l.z >= -2.0f) ? 1.0f : -1.0f
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_dir~if (!(spread > 0.0f))~if (spread < 0.0f)
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_ray~0.38196601f * (float)k~0.0f * (float)k
rtdir~common/mtl_rtdir_math.h~mtl_rtdir_sun_ray~((float)k + w) / (float)MTL_RTDIR_SUN_RAYS~w
rtdir~rm_rtdir.c~rm_rtdir_view_soft~M_PI / 360.0~M_PI / 180.0
rtdir~rm_rtdir.c~rm_rtdir_view_soft~(degrees < MTL_RTDIR_SUN_WIDTH_MAX)~(degrees < 1e9f)
rtdir~rm_rtdir.c~rm_rtdir_view_soft~!isfinite(degrees) || ~
rtsun~rm_rtsun.c~rm_rtsun_take_low~ || !rm_rtsun_blank(e[-4])~
rtsun~rm_rtsun.c~rm_rtsun_table_parse~e.low ? rm_rtsun_table_find_low(out, n, e.map) : ~
rtsun~rm_rtsun.c~rm_rtsun_table_row~(t[i].low == low) && ~(low < 2) && 
EOF
	while IFS='~' read -r sw_t sw_f sw_fn sw_from sw_to; do
		sunw_rows=$((sunw_rows + 1))
		sw_n=$(fn_sub "$rm_dir/$sw_f" "$sw_fn" "$sw_from" "$sw_to" "$sunw_dir/$rm_dir/$sw_f")
		rc=0
		if [ "$sw_t" = rtdir ]; then
			# shellcheck disable=SC2086 # flags is a word list
			cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -DRM_RTFX_HOST -Itests/metal -I"$rm_dir" \
				-o "$sunw_dir/t" "$sunw_dir/tests/metal/rm_rtdir_test.c" "$sunw_dir/$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtgate.c" \
				"$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
				"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1 || rc=99
		else
			# shellcheck disable=SC2086 # flags is a word list
			cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$sunw_dir/t" "$sunw_dir/tests/metal/rm_rtsun_test.c" \
				"$sunw_dir/$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" \
				"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" "$rm_dir/rm_rttemporal.c" \
				src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1 || rc=99
		fi
		if [ "$sw_n" != 1 ] || [ "$rc" = 99 ]; then
			cat "${tmp:?}/cc.out"
			bad "the sun's width: the mutant of $sw_fn does not compile, or its target is there $sw_n times, not once: $sw_from"
		elif "$sunw_dir/t" -sun > "$sunw_dir/out" 2>&1; then
			bad "tests/metal/rm_${sw_t}_test.c passes the mutant of $sw_fn ($sw_from -> $sw_to)"
		elif ! grep -q '^FAIL ' "$sunw_dir/out"; then
			cat "$sunw_dir/out"
			bad "the sun's width: the mutant of $sw_fn stops the test, which names nothing: $sw_from"
		else
			sunw_mut=$((sunw_mut + 1))
		fi
		cp "$rm_dir/$sw_f" "$sunw_dir/$rm_dir/$sw_f"
	done < "$sunw_dir/rows"
	[ "$sunw_mut" = "$sunw_rows" ] || bad "the sun's width: the tests refused $sunw_mut of $sunw_rows mutants"
fi
seg 7.62 "; the sun's width and its low rows, $sunw_mut mutants refused"

# RT-primary's light on alias models (TASK191 slice 1, PM9): rm_rtmodel.c, common/mtl_rtm_math.h and
# common/rm_gun_reader.h (the weapon in the scene, FIX474), held
# to gl1's model colour (rm_pure.c) and to the G-buffer's split (rm_gbuf.c), with rm_rtshadow.c for the
# weapon's view and rm_rt.c, which it needs
rtm_tree() { # <dir>: the test, rm_rtmodel.c and the headers, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal" "$1/tests/metal"
	cp -R "$rm_dir/header" "$rm_dir/common" "$1/src/client/refresh/metal/"
	cp "$rm_dir/rm_rtmodel.c" "$1/src/client/refresh/metal/"
	cp tests/metal/rm_rtmodel_test.c "$1/tests/metal/"
}
rtm_run() { # <tree>: 0 when the tree's test builds (1 when not) and passes (2 when not)
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$1/t" "$1/tests/metal/rm_rtmodel_test.c" \
		"$1/src/client/refresh/metal/rm_rtmodel.c" "$rm_dir/rm_gbuf.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" \
		"$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c \
		-lm > "${tmp:?}/cc.out" 2>&1 || return 1
	UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1 || return 2
}
rtm=""
rtm_tree "${tmp:?}/rtm"
r=0
rtm_run "${tmp:?}/rtm" || r=$?
case $r in
	0)
		rtm=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtmodel_test: //')
		case $rtm in *", 0 failed") ;; *) bad "tests/metal/rm_rtmodel_test.c printed no result line"; rtm="";; esac ;;
	1) cat "${tmp:?}/cc.out"; bad "tests/metal/rm_rtmodel_test.c does not compile" ;;
	*) cat "${tmp:?}/out"; bad "tests/metal/rm_rtmodel_test.c failed" ;;
esac
# the mutants, each of which must compile and fail the test: the shadedot applied twice, the minlight floor
# skipped, the glow pulse's sign flipped, the split with a fullbright model traced, the tag's decode dropping
# a bit, the weapon unprojected with the view's projection; slice 2's: the weapon's depth hack read as the
# crosshair's, a model tagged without its normals, the colour index's NaN and sign guard on the bit pattern
# dropped; slice 3's: the weapon sent forward again (weapon-forward), a glowing or minlight model sent forward
# again (flagged-forward), a weapon without its depth hack traced (weapon-nohack), a model without a flag
# tagged (tag-unflagged), the weapon kept in the ray-traced scene under the traced models (gunshadow-kept), a
# model read as a wall by the pull-back ray (wall-alias), the weapon view's flag set when there is none
# (weapon-flag); its review's: the models wanted traced with the model pass refused (wants-refused), the
# tag written over the stock colour as a grey (tag-grey)
rtm_mutants=0
if [ -n "$rtm" ]; then
	if [ "$mskip" != 1 ]; then
	for m in shadedot-twice minlight-skipped glow-sign fullbright-traced tag-bit weapon-view-inv \
		depthhack-weapon tag-no-normals nan-guard weapon-forward flagged-forward weapon-nohack tag-unflagged \
		gunshadow-kept wall-alias weapon-flag wants-refused tag-grey; do
		rtm_tree "${tmp:?}/rtmm"
		h=${tmp:?}/rtmm/src/client/refresh/metal/common/mtl_rtm_math.h
		c=${tmp:?}/rtmm/src/client/refresh/metal/rm_rtmodel.c
		g=${tmp:?}/rtmm/src/client/refresh/metal/common/rm_gun_reader.h
		case $m in
			shadedot-twice) sed 's/const float f = dot \* s \* 255.0f;/const float f = dot * dot * s * 255.0f;/' \
				"$rm_dir/common/mtl_rtm_math.h" > "$h" ;;
			minlight-skipped) sed 's/if (f & MTL_RTM_MINLIGHT)/if ((f \& MTL_RTM_MINLIGHT) \&\& 0)/' \
				"$rm_dir/common/mtl_rtm_math.h" > "$h" ;;
			glow-sign) sed 's/const float g = s + scale;/const float g = s - scale;/' "$rm_dir/common/mtl_rtm_math.h" > "$h" ;;
			fullbright-traced) sed 's/return rm_rtm_stock_light(flags, rdflags) || /return (rm_rtm_stock_light(flags, rdflags) \&\& !(flags \& RM_RF_FULLBRIGHT)) || /' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			depthhack-weapon) sed 's/(((flags & RM_RF_DEPTHHACK) != 0) != ((flags & RM_RF_WEAPONMODEL) != 0))/(flags \& RM_RF_DEPTHHACK)/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			weapon-forward) sed 's/if ((flags & RM_RF_WEAPONMODEL) && (kind != RM_GB_KIND_ALIAS))$/if (flags \& RM_RF_WEAPONMODEL)/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			flagged-forward) sed 's/!= ((flags & RM_RF_WEAPONMODEL) != 0));$/!= ((flags \& RM_RF_WEAPONMODEL) != 0)) || (flags \& (RM_RF_GLOW | RM_RF_MINLIGHT));/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			weapon-nohack) sed 's/(((flags & RM_RF_DEPTHHACK) != 0) != ((flags & RM_RF_WEAPONMODEL) != 0))/((flags \& RM_RF_DEPTHHACK) \&\& !(flags \& RM_RF_WEAPONMODEL))/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			tag-unflagged) sed 's/ || (rm_rtm_flags(flags) == 0u))$/)/' "$rm_dir/rm_rtmodel.c" > "$c" ;;
			wants-refused) sed 's/return device \&\& !refused \&\& /return device \&\& (refused >= 0) \&\& /' "$rm_dir/common/rm_gun_reader.h" > "$g" ;;
			tag-grey) sed 's/v\[i\].color\[3\] = mtl_rtm_tag(c, f).a;/v[i].color[0] = v[i].color[1] = v[i].color[2] = 128 \/ 255.0f; v[i].color[3] = mtl_rtm_tag(c, f).a;/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			gunshadow-kept) sed 's/return gunshadow && !models;/return gunshadow \&\& (models >= 0);/' "$rm_dir/common/rm_gun_reader.h" > "$g" ;;
			weapon-flag) sed 's/p->weapon = (unsigned)rm_rtm_weapon_view(/p->weapon = 1u | (unsigned)rm_rtm_weapon_view(/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			wall-alias) sed 's/return !alias && (mat != MTL_GB_MAT_WATER)/return (alias >= 0) \&\& (mat != MTL_GB_MAT_WATER)/' "$rm_dir/common/mtl_rtm_math.h" > "$h" ;;
			tag-no-normals) sed 's/if (!extra_ok)$/if (!extra_ok \&\& 0)/' "$rm_dir/rm_rtmodel.c" > "$c" ;;
			tag-bit) sed 's/(mtl_rtm_byte(c.a) - MTL_RTM_TAG_BASE) & MTL_RTM_FLAGS;/(mtl_rtm_byte(c.a) - MTL_RTM_TAG_BASE) \& 3u;/' \
				"$rm_dir/common/mtl_rtm_math.h" > "$h" ;;
			weapon-view-inv) sed 's/rm_weapon_projection(p, w->fovy, w->gunfov, w->hand, w->width/rm_projection(p, w->fovy, w->width/' \
				"$rm_dir/rm_rtmodel.c" > "$c" ;;
			nan-guard) sed 's/if (u > MTL_RTM_BITS_INF)$/if (0)/' "$rm_dir/common/mtl_rtm_math.h" > "$h" ;;
		esac
		r=0
		rtm_run "${tmp:?}/rtmm" || r=$?
		if cmp -s "$rm_dir/common/mtl_rtm_math.h" "$h" && cmp -s "$rm_dir/rm_rtmodel.c" "$c" &&
			cmp -s "$rm_dir/common/rm_gun_reader.h" "$g"; then
			bad "the model-light mutant ($m) changed nothing"
		elif [ "$r" -eq 1 ]; then
			cat "${tmp:?}/cc.out"
			bad "the model-light mutant ($m) does not compile, so it tests nothing"
		elif [ "$r" -eq 0 ]; then
			bad "tests/metal/rm_rtmodel_test.c passes the model-light mutant ($m)"
		else
			rtm_mutants=$((rtm_mutants + 1))
		fi
	done
	fi
	[ "$mskip" = 1 ] || [ "$rtm_mutants" -eq 18 ] || bad "tests/metal/rm_rtmodel_test.c refused $rtm_mutants of the 18 model-light mutants"
fi
# slice 2: under Metal the minlight floor's test is s >= 0.1f, gl1's double test s > 0.1 (the host test holds
# the two the same for every float near 0.1); the host keeps the double test
if [ "$(grep -cxF '#define MTL_RTM_ABOVE(s) ((s) >= MTL_RTM_FLOOR)' "$rm_dir/common/mtl_rtm_math.h")" != 1 ] ||
	[ "$(grep -cxF '#define MTL_RTM_ABOVE(s) ((s) > MTL_RTM_FLOOR)' "$rm_dir/common/mtl_rtm_math.h")" != 1 ] ||
	! awk '/^#ifdef __METAL_VERSION__$/ { m = 1; next } m && /^#define MTL_RTM_ABOVE/ { print; exit }' \
		"$rm_dir/common/mtl_rtm_math.h" | grep -qF '>= MTL_RTM_FLOOR'; then
	bad "common/mtl_rtm_math.h: the minlight floor's test under Metal is not s >= 0.1f"
fi
seg 7.9 "; model light ${rtm:-host test}, $rtm_mutants of 18 mutants refused"

# the ray-traced presentation's data (TASK187, PM5): rm_rtlights.c alone, the entity-lump parser
# (an asset loader: every malformed case runs under the sanitizers when the compiler has them)
rtl=""
# no -fwrapv here: the lights parser must not overflow a signed integer, and UBSAN reports it only without it
# shellcheck disable=SC2086 # psan is a word list
if ! cco -std=gnu99 -Wall -Wextra -Werror -g -O1 -fno-strict-aliasing ${psan:-} -o "${tmp:?}/rm_rtlights_test" tests/metal/rm_rtlights_test.c "$rm_dir/rm_rtlights.c" -lm \
	> "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtlights_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtlights_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtlights_test.c failed"
else
	rtl=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtlights_test: //')
	case $rtl in *", 0 failed") ;; *) bad "tests/metal/rm_rtlights_test.c printed no result line"; rtl="";; esac
fi
seg 8 "; RT data ${rtl:-host test}"

# the pure part of the MetalFX scalers (TASK111): rm_metalfx.c alone
fx=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rm_fx_test" tests/metal/rm_fx_test.c \
	"$rm_dir/rm_metalfx.c" -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_fx_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_fx_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_fx_test.c failed"
else
	fx=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_fx_test: //')
	case $fx in *", 0 failed") ;; *) bad "tests/metal/rm_fx_test.c printed no result line"; fx="";; esac
fi
# Scratch mutants of rm_metalfx.c the test must fail (TASK109 slice 2): the effect reason dropped; its
# comparison inverted (an effect turned off resets, one turned on does not); the reset line's two
# fields swapped (the scaler's reasons named as RT7's and the other way); TASK113 adds four for
# r_rt_denoiser and TASK113 slice 2 three for the mode choice of rm_fx_view_mode (the effect
# dropped, inverted, and the denoised scaler run with no effect). Each must compile and fail, and all ten must be refused.
fx_mutants=0
if [ -n "$fx" ]; then
	mkdir "${tmp:?}/fxr"
	if [ "$mskip" != 1 ]; then
	for fxr in effectdrop effectinvert lineswap dnnonfinite dnfallbackdrop dnoverlay dnwanted vmeffectdrop vmeffectinvert vmrunalways; do
		rm -rf "${tmp:?}/fxr/common"
		case $fxr in
			effectdrop) sed 's/return RM_FX_RESET_EFFECT;/return 0;/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			effectinvert) sed 's/if (last->valid \&\& !last->rt \&\& rt)/if (last->valid \&\& last->rt \&\& !rt)/' \
				"$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			lineswap) sed -e 's/^			scaler);$/			@SWAP@);/' -e 's/^			temporal);$/			scaler);/' \
				-e 's/^			@SWAP@);$/			temporal);/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			# TASK113: r_rt_denoiser's reading without its finite test; MetalFX never falling back; the accumulation
			# left on under MetalFX; the scaler read as 3 with no effect wanted
			# (TASK260: the reading is common/rm_dn_reader.h, so the mutant is a changed copy of it beside a copy of
			# rm_metalfx.c, which includes the copy first)
			dnnonfinite)
				mkdir -p "${tmp:?}/fxr/common"
				sed 's/if (!isfinite(v) || (v < 1.0f))/if (v < 1.0f)/' "$rm_dir/common/rm_dn_reader.h" \
					> "${tmp:?}/fxr/common/rm_dn_reader.h"
				cp "$rm_dir/rm_metalfx.c" "${tmp:?}/fxr/rm_metalfx.c" ;;
			dnfallbackdrop) sed 's/if ((dn == RM_DN_METALFX) \&\& !(has \& RM_FX_HAS(RM_FX_DENOISED)))/if ((dn == RM_DN_METALFX) \&\& !(has \& RM_FX_HAS(RM_FX_DENOISED)) \&\& !has)/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			dnoverlay) sed 's/return (dn == RM_DN_BILATERAL) ? v : 0.0f;/return (dn != RM_DN_OFF) ? v : 0.0f;/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			vmeffectdrop) sed 's/return rm_fx_run(rm_fx_supported(rm_fx_mode_of(asked_v), has), rt_effect, has);/return rm_fx_run(rm_fx_supported(rm_fx_mode_of(asked_v), has), (rt_effect \& 0), has);/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			vmeffectinvert) sed 's/return rm_fx_run(rm_fx_supported(rm_fx_mode_of(asked_v), has), rt_effect, has);/return rm_fx_run(rm_fx_supported(rm_fx_mode_of(asked_v), has), !rt_effect, has);/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			vmrunalways) sed 's/if ((m == RM_FX_DENOISED) \&\& !rt_effect)/if ((m == RM_FX_DENOISED) \&\& (!rt_effect || 1))/' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
			dnwanted) sed 's/return ((dn == RM_DN_METALFX) \&\& wanted) ? /return ((dn == RM_DN_METALFX) \&\& (wanted || (dn == RM_DN_METALFX))) ? /' "$rm_dir/rm_metalfx.c" > "${tmp:?}/fxr/rm_metalfx.c" ;;
		esac
		if cmp -s "$rm_dir/rm_metalfx.c" "${tmp:?}/fxr/rm_metalfx.c" &&
			{ [ ! -f "${tmp:?}/fxr/common/rm_dn_reader.h" ] || cmp -s "$rm_dir/common/rm_dn_reader.h" "${tmp:?}/fxr/common/rm_dn_reader.h"; }; then
			bad "the MetalFX mutant ($fxr) changed nothing"
		# shellcheck disable=SC2086 # flags is a word list
		elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -o "${tmp:?}/fxr/t" tests/metal/rm_fx_test.c \
			"${tmp:?}/fxr/rm_metalfx.c" -lm > "${tmp:?}/fxr.out" 2>&1; then
			cat "${tmp:?}/fxr.out"
			bad "the MetalFX mutant ($fxr) does not compile, so it tests nothing"
		elif "${tmp:?}/fxr/t" > "${tmp:?}/fxr.out" 2>&1; then
			bad "tests/metal/rm_fx_test.c passes the MetalFX mutant ($fxr)"
		else
			fx_mutants=$((fx_mutants + 1))
		fi
	done
	fi
	[ "$mskip" = 1 ] || [ "$fx_mutants" -eq 10 ] || bad "tests/metal/rm_fx_test.c refused $fx_mutants of the 10 MetalFX mutants"
fi
seg 9 "; MetalFX ${fx:-host test}, $fx_mutants reset mutants refused"

# Retro's texture upload and 480-line view (TASK185, PM3): common/mtl_retro_tex.h alone
retex=""
# shellcheck disable=SC2086 # flags is a word list
if ! $cc $flags -o "${tmp:?}/rm_retro_tex_test" tests/metal/rm_retro_tex_test.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_retro_tex_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_retro_tex_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_retro_tex_test.c failed"
else
	retex=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_retro_tex_test: //')
	case $retex in *", 0 failed") ;; *) bad "tests/metal/rm_retro_tex_test.c printed no result line"; retex="";; esac
fi
seg 10.5 ", Retro textures ${retex:-host test}"

# the bloom's arithmetic (TASK425): common/mtl_bloom_math.h alone, with a model of the whole chain in C
bloomt=""
# shellcheck disable=SC2086 # flags is a word list
if ! $cc $flags -o "${tmp:?}/rm_bloom_test" tests/metal/rm_bloom_test.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_bloom_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_bloom_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_bloom_test.c failed"
else
	bloomt=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_bloom_test: //')
	case $bloomt in *", 0 failed") ;; *) bad "tests/metal/rm_bloom_test.c printed no result line"; bloomt="";; esac
fi
seg 10.55 ", bloom ${bloomt:-host test}"

# a skin's detail up close (TASK437): common/mtl_skin_math.h and rm_skinpure.c on the host. Mutants, a line each:
# name~file~function~from~to~what its FAIL line holds. The setting at 0 changes a border; one steeper than it says; one
# that moves; one narrower than a pixel and a half; paint and a dark texel taken for bare metal; a slope without its
# limit; paint that shines; a grain smaller than a few pixels kept; a picture known by its size alone; a texel of the
# ground's colour inside the painting taken for ground; the colours beside the ground not spread under it; a glow
# picture's colour without its alpha.
skin_build() { # <dir with the two files>: 0 when the test builds against them
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -I"$1" -I"$rm_dir" -o "$1/t" tests/metal/rm_skin_test.c "$1/rm_skinpure.c" "$rm_dir/rm_md5pure.c" -lm > "${tmp:?}/cc.out" 2>&1
}
skint="" skin_mut=0
# the detail is drawn in the looks that R_BloomLook names, as the glow pictures are: a look asked by name misses the menu's Enhanced
if [ "$(grep -c '!R_BloomLook()' "$rm_dir/rm_skin.c")" != 1 ] || grep -q 'RM_PRES_\|rm_presentation\|RM_PresentationMode' "$rm_dir/rm_skin.c"; then
	bad "rm_skin.c does not ask R_BloomLook() for the look of a skin's detail, or asks for a look by name"
fi
mkdir -p "${tmp:?}/skin/common" "${tmp:?}/skinm/common"
cp "$rm_dir/rm_skinpure.c" "${tmp:?}/skin/" && cp "$rm_dir/common/mtl_skin_math.h" "${tmp:?}/skin/common/"
if ! skin_build "${tmp:?}/skin"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_skin_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/skin/t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_skin_test.c failed"
else
	skint=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_skin_test: //')
	case $skint in *", 0 failed") ;; *) bad "tests/metal/rm_skin_test.c printed no result line"; skint="";; esac
	while [ "$mskip" != 1 ] && IFS='~' read -r m m_f m_fn m_from m_to want; do
		cp "${tmp:?}/skin/rm_skinpure.c" "${tmp:?}/skinm/" && cp "${tmp:?}/skin/common/mtl_skin_math.h" "${tmp:?}/skinm/common/"
		if [ "$(fn_sub "$rm_dir/$m_f" "$m_fn" "$m_from" "$m_to" "${tmp:?}/skinm/$m_f")" != 1 ]; then
			bad "the skin mutant ($m)'s target is not there once: $m_from"
		elif ! skin_build "${tmp:?}/skinm"; then
			cat "${tmp:?}/cc.out"
			bad "the skin mutant ($m) does not build, so it tests nothing"
		elif UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/skinm/t" > "${tmp:?}/out" 2>&1; then
			bad "tests/metal/rm_skin_test.c passes the skin mutant ($m)"
		elif ! grep -qF "$want" "${tmp:?}/out"; then
			head -n 20 "${tmp:?}/out"
			bad "tests/metal/rm_skin_test.c refuses the skin mutant ($m), but not in: $want"
		else
			skin_mut=$((skin_mut + 1))
		fi
	done <<-'EOM'
		off~common/mtl_skin_math.h~mtl_skin_edge~contrast) * k~contrast) * (k + 1.0f)~mtl_skin_edge(1.0f, 0.0f) == 0.0f
		gain~common/mtl_skin_math.h~mtl_skin_step~(MTL_SKIN_GAIN - 1.0f) * s~MTL_SKIN_GAIN * s~(0.5f + 0.1f * MTL_SKIN_GAIN)
		moved~common/mtl_skin_math.h~mtl_skin_step~(t - 0.5f) * g~(t - 0.4f) * g~mtl_skin_step(0.5f, fw, 1.0f) == 0.5f
		narrow~common/mtl_skin_math.h~mtl_skin_step~(g < most) ? g : most~(g < most) ? g : g~0.1f / (0.5f * MTL_SKIN_EDGE_PIXELS)
		lit~common/mtl_skin_math.h~mtl_skin_glow~0.15f * strength~1.0f * strength~mtl_skin_glow(1.0f) == 0.15f
		hue~common/mtl_skin_math.h~mtl_skin_keep~(t2 < t) ? t2 / t~(t2 < t) ? 1.0f~mtl_skin_keep(0.25f, 0.0f) == 0.0f
		paint~common/mtl_skin_math.h~mtl_skin_metal~(1.0f - mtl_skin_smooth(0.14f, 0.34f, sat))~(1.0f + 0.0f * sat)~mtl_skin_metal(0.8f, 0.3f, 0.1f) == 0.0f
		dark~common/mtl_skin_math.h~mtl_skin_metal~ * mtl_skin_smooth(0.14f, 0.34f, mx)~~mtl_skin_metal(0.1f, 0.1f, 0.1f) == 0.0f
		limit~common/mtl_skin_math.h~mtl_skin_ratio~(r < MTL_SKIN_RATIO_MAX) ? r : MTL_SKIN_RATIO_MAX~r~mtl_skin_ratio(0.0f, 1.0f) <= MTL_SKIN_RATIO_MAX
		matte~common/mtl_skin_math.h~mtl_skin_shine~ * mtl_skin_sat(metal)~ * (1.0f + 0.0f * metal)~mtl_skin_shine(1.0f, 0.0f, 1.0f) == 0.0f
		small~common/mtl_skin_math.h~mtl_skin_grain~mtl_skin_smooth(MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_COARSE,~mtl_skin_smooth(0.0f,~MTL_SKIN_GRAIN_PIXELS * MTL_SKIN_GRAIN_COARSE) == 0.0f
		sum~rm_skinpure.c~rm_skin_row~ && (r->sum == *sum)~~!rm_skin_row(r->name, r->w, r->h, big, &sum)
		joined~rm_skinpure.c~rm_skin_mask~((x > 0) && mask[i - 1])~(x >= 0)~mask[4 * W + 4] == 0
		spread~rm_skinpure.c~rm_skin_make~pass < RM_SKIN_PAD~pass < 0~AT(hi, 1, 3)[3] == 124
		alpha~rm_skinpure.c~rm_skin_make~glow ? rgba[i * 4 + 3] : 255~glow ? 255 : 255~is(AT(hi, 3, 3), 0, 0, 0)
	EOM
fi
seg 10.56 ", skin detail ${skint:-host test}, $skin_mut mutants refused"

# the effect table (TASK179): rm_rtfx.c is built for the host with its entry points the recording stubs
# of tests/metal/rm_rtfx_host.h (RM_RTFX_HOST), so the gate, which takes its effect switches from it, and
# the table's test link no backend
fxhost="-DYQ2OSTYPE=\"host\" -DYQ2ARCH=\"host\" -DRM_RTFX_HOST -Itests/metal"

# the hardware gate of ray tracing (RT8, TASK60): rm_rtgate.c, with the effect table for its switches
rtg=""
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags $fxhost -o "${tmp:?}/rm_rtgate_test" tests/metal/rm_rtgate_test.c "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtfx.c" -lm \
	> "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtgate_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtgate_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtgate_test.c failed"
else
	rtg=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtgate_test: //')
	case $rtg in *", 0 failed") ;; *) bad "tests/metal/rm_rtgate_test.c printed no result line"; rtg="";; esac
fi
seg 10 "; ray-tracing gate ${rtg:-host test}"

# TASK109 slice 4: the world view's scaler decision (rm_fx_view_mode, rm_metalfx.c) and its internal size,
# over the gate's presentation rules (rm_rtgate.c): no scaler with every effect off and r_metalfx asking for
# none, and the view at its output's size, with its line, without the temporal scaler, without any MetalFX
# scaler and without ray tracing. Scratch mutants it must refuse, each compiled and each on its own line:
# the scaler forced on (forceon); the device's fallback dropped, so a mode the device lacks runs
# (fallbackdrop); RT-primary's clamp to off without the temporal scaler dropped (rtpclampdrop); the
# presentation's fall to stock without ray tracing dropped (nortdrop).
fxg=""
fxg_mutants=0
# shellcheck disable=SC2086 # flags and fxhost are word lists
if ! cco $flags $fxhost -o "${tmp:?}/rm_fxgate_test" tests/metal/rm_fxgate_test.c "$rm_dir/rm_metalfx.c" "$rm_dir/rm_rtgate.c" \
	"$rm_dir/rm_rtfx.c" -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_fxgate_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_fxgate_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_fxgate_test.c failed"
else
	fxg=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_fxgate_test: //')
	case $fxg in *", 0 failed") ;; *) bad "tests/metal/rm_fxgate_test.c printed no result line"; fxg="";; esac
fi
if [ -n "$fxg" ]; then
	mkdir "${tmp:?}/fxg"
	if [ "$mskip" != 1 ]; then
	for fgm in forceon fallbackdrop rtpclampdrop nortdrop; do
		cp "$rm_dir/rm_metalfx.c" "${tmp:?}/fxg/rm_metalfx.c"
		cp "$rm_dir/rm_rtgate.c" "${tmp:?}/fxg/rm_rtgate.c"
		case $fgm in
			forceon) sed 's/return rm_fx_run(rm_fx_supported(rm_fx_mode_of(asked_v), has), rt_effect, has);/return rm_fx_run(rm_fx_supported(rm_fx_mode_of(asked_v) | RM_FX_TEMPORAL, has), rt_effect, has);/' \
				"$rm_dir/rm_metalfx.c" > "${tmp:?}/fxg/rm_metalfx.c" ;;
			fallbackdrop)   # the shared fallback, changed in a copy beside the copy of rm_metalfx.c, which includes it first
				mkdir "${tmp:?}/fxg/common"
				cp "$rm_dir/common/rm_fx_reader.h" "${tmp:?}/fxg/common/"
				sed 's/if (has & (1u << m))/if (has || 1)/' "$rm_dir/common/rm_fx_fallback.h" > "${tmp:?}/fxg/common/rm_fx_fallback.h" ;;
			rtpclampdrop) sed 's/if ((mode == RM_PRES_RTPRIMARY) \&\& (!temporal || show))/if ((mode == RM_PRES_RTPRIMARY) \&\& (!temporal \&\& show))/' \
				"$rm_dir/rm_rtgate.c" > "${tmp:?}/fxg/rm_rtgate.c" ;;
			nortdrop) sed 's/else if (rm_pres_needs_rt((int)requested) \&\& (path == RM_RTG_NONE))/else if (rm_pres_needs_rt((int)requested) \&\& (path < RM_RTG_NONE))/' \
				"$rm_dir/rm_rtgate.c" > "${tmp:?}/fxg/rm_rtgate.c" ;;
		esac
		if cmp -s "$rm_dir/rm_metalfx.c" "${tmp:?}/fxg/rm_metalfx.c" && cmp -s "$rm_dir/rm_rtgate.c" "${tmp:?}/fxg/rm_rtgate.c" &&
			{ [ "$fgm" != fallbackdrop ] || cmp -s "$rm_dir/common/rm_fx_fallback.h" "${tmp:?}/fxg/common/rm_fx_fallback.h"; }; then
			bad "the scaler-decision mutant ($fgm) changed nothing"
		# shellcheck disable=SC2086 # flags and fxhost are word lists
		elif ! cco $flags $fxhost -I"$rm_dir" -o "${tmp:?}/fxg/t" tests/metal/rm_fxgate_test.c "${tmp:?}/fxg/rm_metalfx.c" \
			"${tmp:?}/fxg/rm_rtgate.c" "$rm_dir/rm_rtfx.c" -lm > "${tmp:?}/fxg.out" 2>&1; then
			cat "${tmp:?}/fxg.out"
			bad "the scaler-decision mutant ($fgm) does not compile, so it tests nothing"
		elif "${tmp:?}/fxg/t" > "${tmp:?}/fxg.out" 2>&1; then
			bad "tests/metal/rm_fxgate_test.c passes the scaler-decision mutant ($fgm)"
		else
			fxg_mutants=$((fxg_mutants + 1))
		fi
		rm -f "${tmp:?}/fxg/t" "${tmp:?}/fxg/common/rm_fx_fallback.h"
	done
	fi
	[ "$mskip" = 1 ] || [ "$fxg_mutants" -eq 4 ] || bad "tests/metal/rm_fxgate_test.c refused $fxg_mutants of the 4 scaler-decision mutants"
fi
seg 10.1 "; scaler decision ${fxg:-host test}, $fxg_mutants mutants refused"

# TASK113 slice 2: the denoised scaler's wiring, pinned as text (the Objective-C has no host test): the
# mode choice reads whether an effect is wanted, the line of a mode 3 that runs as 2 waits for the map while only
# the map can say whether the sun runs (FIX370), a view without an effect traced runs the temporal scaler,
# rmb_fx_make makes the scaler with its inputs' formats, the kernel turns the G-buffer's normal and
# albedo into its inputs, the view's camera and G-buffer reach the back end, the scaler is fed every input
# and the inputs are the render size's, and the video menu writes the item. dn_wiring_ok <dir> reads a
# tree of the files by name; the real tree must pass it and each scratch mutant (one needle replaced by
# a word that is not there) must fail it.
dn_needles() {
	cat <<'NEEDLES'
rm_fxscene.c|fx_mode = rm_fx_view_mode(asked_v, fx_has, fx_rt);
rm_fxscene.c|run = rm_fx_run(fx_mode, rm_rtfx_active(), fx_has);
rm_fxscene.c|rmb_fx_prepare(run, &s, jitter[0]
rm_fxscene.c|(RM_FX_EffectOn() != fx_rt)
rm_fxscene.c|fx_owed = rm_fx_line_owed(got, fx_mode);
rm_fxscene.c|rm_fx_line_due(&fx_owed, RM_FX_EffectWaits());
rm_fxscene.c|return RM_RTSun_Waits() && !rm_rtfx_show_asked();
rm_rtsunscene.c|return !r_worldmodel && r_rt_sun && rm_rtsun_wanted(
rmb_metalfx.m|newTemporalDenoisedScalerWithDevice:rmb_device
rmb_metalfx.m|d.normalTextureFormat = RMB_FX_DN_RGBA;
rmb_metalfx.m|d.roughnessTextureFormat = RMB_FX_DN_ROUGH;
rmb_metalfx.m|d.diffuseAlbedoTextureFormat = RMB_FX_DN_RGBA;
rmb_metalfx.m|d.specularAlbedoTextureFormat = RMB_FX_DN_RGBA;
rmb_metalfx.m|fx_denoised.normalTexture = fx_dn_normal;
rmb_metalfx.m|fx_denoised.roughnessTexture = fx_dn_rough;
rmb_metalfx.m|fx_denoised.diffuseAlbedoTexture = fx_dn_albedo;
rmb_metalfx.m|fx_denoised.specularAlbedoTexture = fx_dn_spec;
rmb_metalfx.m|fx_denoised.worldToViewMatrix = w;
rmb_metalfx.m|fx_denoised.viewToClipMatrix = p;
rmb_metalfx.m|fx_denoised.depthReversed = NO;
rmb_metalfx.m|rmb_fx_exact(depth, fx_denoised.depthTextureUsage
rmb_metalfx.m|(mode != RM_FX_DENOISED)
rmb_metalfx.m|fx_proj[c * 4 + 2] = 0.5f * (fx_proj[c * 4 + 2] + fx_proj[c * 4 + 3]);
rmb_metalfx.m|[ce setTexture:fx_gb_normal atIndex:0];
rm_gbuf.metal|rm_fx_dn_inputs(
rm_gbuf.metal|mtl_gb_unnormal(n.r, n.g, n.b, n.a)
rm_gbuf.metal|o_rough.write(float4(1.0f, 0.0f, 0.0f, 0.0f), gid);
rm_gbuf.metal|o_spec.write(float4(0.0f), gid);
rmb_gbuf.m|rmb_fx_set_gbuffer(t_normal, t_albedo);
rm_gbufscene.c|rmb_fx_set_camera(view->world, proj_u);
NEEDLES
}
dn_wiring_ok() { # <dir>: 0 when every needle is in its file under dir
	dn_ok=0
	while IFS='|' read -r f n; do
		grep -qF -- "$n" "$1/$f" 2> /dev/null || { dn_ok=1; echo "missing in $f: $n" >&2; }
	done < "${tmp:?}/needles.txt"
	return $dn_ok
}
dn_menu_ok() { # <dir>: the ray tracing page's row writes r_rt_denoiser, MetalFX only where the mask has the denoised bit
	grep -qF 's_denoiser_list.generic.callback = DenoiserChanged;' "$1/videomenu.c" &&
		grep -qF 'ItemWrite(&s_denoiser_list.generic, "r_rt_denoiser", s_denoiser_list.curvalue);' "$1/videomenu.c" &&
		grep -qF 'if (s_denoiser_list.curvalue < 2 || (MetalModeMask() & VIDMFX_DENOISED))' "$1/videomenu.c"
}
dnw=0
dn_needles > "${tmp:?}/needles.txt"
mkdir "${tmp:?}/dnw"
for f in rm_fxscene.c rm_rtsunscene.c rmb_metalfx.m rm_gbuf.metal rmb_gbuf.m rm_gbufscene.c; do cp "$rm_dir/$f" "${tmp:?}/dnw/$f"; done
cp src/client/menu/videomenu.c src/client/menu/vidrules.c "${tmp:?}/dnw/"
if ! dn_wiring_ok "${tmp:?}/dnw" 2> "${tmp:?}/dnw.out"; then
	cat "${tmp:?}/dnw.out"
	bad "the denoised scaler's wiring is not as the pins say"
elif ! dn_menu_ok "${tmp:?}/dnw"; then
	bad "the video menu's denoiser item is not wired to r_rt_denoiser and the denoised bit"
else
	dnw_total=$(wc -l < "${tmp:?}/needles.txt" | tr -d ' ')
	while IFS='|' read -r f n; do
		rm -rf "${tmp:?}/dnwm"
		mkdir "${tmp:?}/dnwm"
		cp "${tmp:?}/dnw/"* "${tmp:?}/dnwm/"
		awk -v n="$n" '{ i = index($0, n); if (i > 0) { $0 = substr($0, 1, i - 1) "@@GONE@@" substr($0, i + length(n)) } print }' \
			"${tmp:?}/dnw/$f" > "${tmp:?}/dnwm/$f"
		if cmp -s "${tmp:?}/dnw/$f" "${tmp:?}/dnwm/$f"; then
			bad "the wiring mutant of $f ($n) changed nothing"
		elif dn_wiring_ok "${tmp:?}/dnwm" 2> /dev/null; then
			bad "the wiring pins pass a mutant of $f without: $n"
		else
			dnw=$((dnw + 1))
		fi
	done < "${tmp:?}/needles.txt"
	[ "$mskip" = 1 ] || [ "$dnw" -eq "$dnw_total" ] || bad "the wiring pins refused $dnw of the $dnw_total mutants"
fi
seg 10.15 "; denoised scaler wiring, $dnw mutants refused"

# TASK61 slice 1: where the dlight shadows' queries run (rm_rtg_stage, rm_rtgate.c): the render stage only
# with r_rt_stage 1 or more, on the gate's render-stage path, at r_rt_shadows_scale 1, without RT7's
# accumulation and without a development view; the compute dispatch otherwise, and always at the default.
# Scratch mutants it must refuse, each compiled and each on its own line, each target once in the source:
# the default asking for it (askdrop); the device's test dropped, so a compute-path device takes it
# (pathdrop); the scale's (scaledrop); RT7's (accdrop); the development view's (showdrop). Round 2 (I1):
# the line says what the back end took (rm_rtg_stage_taken), so a refused render stage is a compute line;
# its mutants: the back end's refusal ignored (readydrop), the refusal's reason dropped (pipewhy), a
# compute answer taken as the render stage when the back end is ready (askeddrop). Slice 2: a closed pass
# given a refusal's reason (closedwhy); the AO's rule (rm_rtg_stage_ao), one mutant per condition: the
# request (aoaskdrop), the device (aopathdrop), the scale (aoscaledrop) in its call of the shadows' rule;
# the AO's denoiser (dndrop), RT7 (aoaccdrop), r_rt_ao_show (aoshowdrop), the sun (sundrop) and the
# shadows' compute resolve (rtsdrop). Slice 3 (option E): below scale 1 the render stage is the stage's own
# pass at the effect size, so the scale condition refuses only a divisor outside 1 to 3, and nine more
# mutants: the old condition (scaleold), its lower bound (scalezero), the AO's sun and shadows conditions
# held at every divisor (sundiv, rtsdiv), the pass's render line (passline), rm_rtg_stage_in_resolve's divisor and stage (inresdiv, inresstage) and the line's key
# (keydrop, keydiv: rm_rtg_stage_key). Slice 4: RT7 is no condition of the shadows' rule (accdrop's target
# is gone with it); on the render stage the shadows read r_rt_temporal 0 (design section 4), and five more
# mutants: the history kept on the render stage (histdrop) or without RT7 (histacc), the line's note dropped
# (rt7note), and its key's 512 dropped (rt7key) or given to every line, so the default would speak at
# start-up (rt7keyall). TASK25: the water's rule (rm_rtg_stage_water), one mutant for each condition: the
# request (wataskdrop), the device (watpathdrop), the scale (watscaledrop); and its line: the resolve's
# words at every divisor (watline), another effect's name and cvar (watname). The sun's rule (rm_rtg_stage_sun):
# the request (sunaskdrop), the device (sunpathdrop), the scale (sunscaledrop) in its call of the shadows' rule,
# RT7's accumulation ignored (sunaccdrop) or given another reason (sunaccwhy); and its line (sunline, sunname),
# and the line's two (FIX362, FIX364): a line for a stage that did not run (dueran), and a line at every view (duesaid),
# 44 in all.
rst=""
rst_mutants=0
# shellcheck disable=SC2086 # flags and fxhost are word lists
if ! cco $flags $fxhost -o "${tmp:?}/rm_rtstage_test" tests/metal/rm_rtstage_test.c "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtfx.c" -lm \
	> "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtstage_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtstage_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtstage_test.c failed"
else
	rst=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtstage_test: //')
	case $rst in *", 0 failed") ;; *) bad "tests/metal/rm_rtstage_test.c printed no result line"; rst="";; esac
fi
if [ -n "$rst" ]; then
	mkdir "${tmp:?}/rst"
	if [ "$mskip" != 1 ]; then
	for rsm in askdrop pathdrop scaledrop showdrop readydrop pipewhy askeddrop closedwhy \
		aoaskdrop aopathdrop aoscaledrop dndrop aoaccdrop aoshowdrop sundrop rtsdrop \
		scaleold scalezero sundiv rtsdiv passline inresdiv inresstage keydrop keydiv \
		histdrop histacc rt7note rt7key rt7keyall \
		wataskdrop watpathdrop watscaledrop watline watname \
		sunaskdrop sunpathdrop sunscaledrop sunaccdrop sunaccwhy sunline sunname dueran duesaid; do
		case $rsm in
			askdrop) rst_from='if (!(asked >= 1.0f) || !isfinite(asked))'; rst_to='if (!(asked >= 0.0f) || !isfinite(asked))' ;;
			pathdrop) rst_from='else if (path != RM_RTG_RENDER)'; rst_to='else if (path == RM_RTG_NONE)' ;;
			scaledrop) rst_from='else if ((div < 1) || (div > MTL_RTAO_DIV_MAX))'; rst_to='else if (div == 0)' ;;
			showdrop) rst_from='else if (show)'; rst_to='else if (show && 0)' ;;
			readydrop) rst_from='if (ready != RM_RTG_STAGE_READY_YES)'; rst_to='if (ready == RM_RTG_STAGE_READY_CLOSED)' ;;
			pipewhy) rst_from=': RM_RTG_STAGE_WHY_REFUSED;'; rst_to=': RM_RTG_STAGE_WHY_OK;' ;;
			askeddrop) rst_from='if (stage != RM_RTG_STAGE_RENDER)'; rst_to='if (stage < RM_RTG_STAGE_COMPUTE)' ;;
			closedwhy) rst_from='? RM_RTG_STAGE_WHY_CLOSED :'; rst_to='? RM_RTG_STAGE_WHY_REFUSED :' ;;
			aoaskdrop) rst_from='if (rm_rtg_stage(asked, path, div, 0, &w)'; rst_to='if (rm_rtg_stage(asked + 1.0f, path, div, 0, &w)' ;;
			aopathdrop) rst_from='if (rm_rtg_stage(asked, path, div, 0, &w)'; rst_to='if (rm_rtg_stage(asked, path ? RM_RTG_RENDER : path, div, 0, &w)' ;;
			aoscaledrop) rst_from='if (rm_rtg_stage(asked, path, div, 0, &w)'; rst_to='if (rm_rtg_stage(asked, path, div ? 1u : div, 0, &w)' ;;
			dndrop) rst_from='if (ao_dn)'; rst_to='if (ao_dn && 0)' ;;
			aoaccdrop) rst_from='else if (ao_acc)'; rst_to='else if (ao_acc && 0)' ;;
			aoshowdrop) rst_from='else if (ao_show)'; rst_to='else if (ao_show && 0)' ;;
			sundrop) rst_from='else if (sun && (div == 1))'; rst_to='else if (sun && 0)' ;;
			rtsdrop) rst_from='else if (rts && (div == 1))'; rst_to='else if (rts && 0)' ;;
			# slice 3 (option E): the scale condition as it was (scaleold) and without its lower bound
			# (scalezero); the AO's sun and shadows conditions at every divisor (sundiv, rtsdiv); the render line at every divisor the lighting
			# resolve's (passline); the shadows in the resolve below divisor 1 (inresdiv) or on the compute
			# path (inresstage)
			scaleold) rst_from='else if ((div < 1) || (div > MTL_RTAO_DIV_MAX))'; rst_to='else if (div != 1)' ;;
			scalezero) rst_from='else if ((div < 1) || (div > MTL_RTAO_DIV_MAX))'; rst_to='else if (div > MTL_RTAO_DIV_MAX)' ;;
			sundiv) rst_from='else if (sun && (div == 1))'; rst_to='else if (sun)' ;;
			rtsdiv) rst_from='else if (rts && (div == 1))'; rst_to='else if (rts)' ;;
			passline) rst_from='(div > 1) ? "the queries in a fragment pass at the effect size"'
				rst_to='(div > 99) ? "the queries in a fragment pass at the effect size"' ;;
			inresdiv) rst_from='return (stage == RM_RTG_STAGE_RENDER) && (div == 1);'
				rst_to='return (stage == RM_RTG_STAGE_RENDER) && (div >= 1);' ;;
			inresstage) rst_from='return (stage == RM_RTG_STAGE_RENDER) && (div == 1);'
				rst_to='return (stage != RM_RTG_STAGE_NONE) && (div == 1);' ;;
			# the line's key counting the divisor on every line, so the default speaks at start-up
			# (keydrop), or on none (keydiv)
			keydrop) rst_from='(stage == RM_RTG_STAGE_RENDER) && (why == RM_RTG_STAGE_WHY_OK) && (div > 1)'
				rst_to='(div > 1)' ;;
			keydiv) rst_from='&& (div > 1)) ? 256 : 0);'; rst_to='&& (div > 99)) ? 256 : 0);' ;;
			# slice 4: RT7 on the render stage (rm_rtg_stage_hist, rm_rtg_stage_rt7_format, rm_rtg_stage_rt7_key)
			histdrop) rst_from='return acc && (stage != RM_RTG_STAGE_RENDER);'; rst_to='return acc && (stage != RM_RTG_STAGE_RENDER + 99);' ;;
			histacc) rst_from='return acc && (stage != RM_RTG_STAGE_RENDER);'; rst_to='return (acc || 1) && (stage != RM_RTG_STAGE_RENDER);' ;;
			rt7note) rst_from='rt7 ? RTG_STAGE_RT7_NOTE : ""'; rst_to='(rt7 && 0) ? RTG_STAGE_RT7_NOTE : ""' ;;
			rt7key) rst_from='((rt7 && (stage == RM_RTG_STAGE_RENDER) && (why == RM_RTG_STAGE_WHY_OK)) ? 512 : 0)'
				rst_to='((rt7 && 0) ? 512 : 0)' ;;
			rt7keyall) rst_from='((rt7 && (stage == RM_RTG_STAGE_RENDER) && (why == RM_RTG_STAGE_WHY_OK)) ? 512 : 0)'
				rst_to='(rt7 ? 512 : 0)' ;;
			# TASK25: the water's rule and line
			wataskdrop) rst_from='return rm_rtg_stage(asked, path, div, 0, why);'; rst_to='return rm_rtg_stage(asked + 1.0f, path, div, 0, why);' ;;
			watpathdrop) rst_from='return rm_rtg_stage(asked, path, div, 0, why);'; rst_to='return rm_rtg_stage(asked, path ? RM_RTG_RENDER : path, div, 0, why);' ;;
			watscaledrop) rst_from='return rm_rtg_stage(asked, path, div, 0, why);'; rst_to='return rm_rtg_stage(asked, path, div ? 1u : 1u, 0, why);' ;;
			watline) rst_from='return rtg_stage_line("water", stage, why, 2, 0, buf, len);'; rst_to='return rtg_stage_line("water", stage, why, 1, 0, buf, len);' ;;
			watname) rst_from='return rtg_stage_line("water", stage, why, 2, 0, buf, len);'; rst_to='return rtg_stage_line("ao", stage, why, 2, 0, buf, len);' ;;
			# TASK25 slice 2: the sun's rule and line
			sunaskdrop) rst_from='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)'
				rst_to='if ((rm_rtg_stage(asked + 1.0f, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)' ;;
			sunpathdrop) rst_from='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)'
				rst_to='if ((rm_rtg_stage(asked, path ? RM_RTG_RENDER : path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)' ;;
			sunscaledrop) rst_from='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)'
				rst_to='if ((rm_rtg_stage(asked, path, div ? 1u : 1u, 0, &w) == RM_RTG_STAGE_RENDER) && acc)' ;;
			sunaccdrop) rst_from='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)'
				rst_to='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc && 0)' ;;
			sunaccwhy) rst_from='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc)'
				rst_to='if ((rm_rtg_stage(asked, path, div, 0, &w) == RM_RTG_STAGE_RENDER) && acc && ((w = RM_RTG_STAGE_WHY_SHOW) == 0))' ;;
			sunline) rst_from='return rtg_stage_line("sun", stage, why, 2, 0, buf, len);'
				rst_to='return rtg_stage_line("sun", stage, why, 1, 0, buf, len);' ;;
			sunname) rst_from='return rtg_stage_line("sun", stage, why, 2, 0, buf, len);'
				rst_to='return rtg_stage_line("water", stage, why, 2, 0, buf, len);' ;;
			# FIX362, FIX364: when the line is printed (rm_rtg_stage_due)
			dueran) rst_from='&& (ran == stage);'; rst_to='&& ((ran == stage) || 1);' ;;
			duesaid) rst_from='return (key != said) &&'; rst_to='return ((key != said) || 1) &&' ;;
		esac
		rst_n=$(grep -cF "$rst_from" "$rm_dir/rm_rtgate.c")
		if [ "$rst_n" != 1 ]; then
			bad "the stage mutant ($rsm)'s target is in rm_rtgate.c $rst_n times, not once"
			continue
		fi
		awk -v f="$rst_from" -v t="$rst_to" '{ i = index($0, f); if (i) $0 = substr($0, 1, i - 1) t substr($0, i + length(f)); print }' \
			"$rm_dir/rm_rtgate.c" > "${tmp:?}/rst/rm_rtgate.c"
		if cmp -s "$rm_dir/rm_rtgate.c" "${tmp:?}/rst/rm_rtgate.c"; then
			bad "the stage mutant ($rsm) changed nothing"
		# shellcheck disable=SC2086 # flags and fxhost are word lists
		elif ! cco $flags $fxhost -I"$rm_dir" -o "${tmp:?}/rst/t" tests/metal/rm_rtstage_test.c "${tmp:?}/rst/rm_rtgate.c" \
			"$rm_dir/rm_rtfx.c" -lm > "${tmp:?}/rst.out" 2>&1; then
			cat "${tmp:?}/rst.out"
			bad "the stage mutant ($rsm) does not compile, so it tests nothing"
		elif "${tmp:?}/rst/t" > "${tmp:?}/rst.out" 2>&1; then
			bad "tests/metal/rm_rtstage_test.c passes the stage mutant ($rsm)"
		elif ! grep -q '^FAIL ' "${tmp:?}/rst.out"; then
			cat "${tmp:?}/rst.out"
			bad "tests/metal/rm_rtstage_test.c errors on the stage mutant ($rsm) without a FAIL line, so it is not refused"
		else
			rst_mutants=$((rst_mutants + 1))
			# slice 2: the line that refused it, for the record (the first FAIL)
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  stage mutant %s: %s\n' "$rsm" "$(grep -m 1 '^FAIL ' "${tmp:?}/rst.out")"
		fi
		rm -f "${tmp:?}/rst/t"
	done
	fi
	[ "$mskip" = 1 ] || [ "$rst_mutants" -eq 44 ] || bad "tests/metal/rm_rtstage_test.c refused $rst_mutants of the 44 stage mutants"
fi
# TASK262 (architecture review AR-18): the render stage's fragments (rm_rtshadow_rs.metal,
# rm_rtao_rs.metal) no longer copy the compute kernels' code. The term (rm_rts_px_term), the packed words
# (rm_rts_px_words), the traced size's divisor and source pixel (rm_rts_lo, rm_rts_lo_src), the AO's two
# rays (rm_rtao_rays2) and a pixel's 8-bit AO at either size (rm_rtao_world_ao, rm_rtao_lo_ao) are one
# definition each in common/rm_rts_stages.h and common/rm_rtao_stages.h, called by the kernels and the
# fragments alike, so the six text pins that held the copies in step are gone with their mutants. A copy
# comes back with its marker: "as rm_<function>" or "copied here" in a comment. No shader source under
# src/client/refresh/metal/ may hold one outside cm_known: the sources are every .metal file, every
# common/*.h and each other .h a .metal file includes (rm_rtshadow_rs_count.h), and the list holds the
# such lines found when this check came in (23 in .metal files; round 1, review N2, added the headers'
# 5, and struck off rm_rts_up's, whose words and term are now rm_rts_px_words and rm_rts_px_term: 27):
# descriptions of what another kernel writes, and copies other cards own (the position helpers of
# AR-16 and AR-21). The list only shrinks: a marker not on it fails, so does a line on it that is gone,
# so a line is struck off when its copy goes, and the list must hold exactly cm_cap lines, which is
# lowered with each line struck off and never raised (round 1, review N1). The check is a heuristic: a
# copy marked another way ("line for line", "a copy of"), or not marked, or a marker split over two
# lines, passes it. Mutants, each refused by its own line alone: each form planted in a fragment (asfn,
# copied), a marker planted in a shared header (header), a listed line dropped (gone), and a marker
# planted with its line added to the list (grown).
ao_fn_lines() { # <file> <function> <out>: the function's body lines, leading whitespace dropped, squeezed ("stage": an effect's rmb_rtstage_t, FIX364)
	awk -v fn="$2" '$0 ~ "^(" fn "\\(|static rmb_rtstage_t " fn " = )" { b = 1; next } b && /^}/ { exit } b' "$1" |
		sed -E 's/^[[:space:]]+//; s/[[:space:]]+/ /g' > "$3"
}
cm_pat='(^|[^A-Za-z0-9_])as rm_[A-Za-z0-9_]+|copied here'
cm_known() { # the known lines, "<path under the metal dir>: <line, leading whitespace dropped>"
	cat <<'EOF'
rm_rtao.metal: *   the AO and light as rm_rtao_trace writes them;
rm_rtao.metal: * light as rm_rtao_trace writes them, and the pixel counts. TASK126 slice
rm_rtao.metal: /* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */
rm_rtdenoise.metal: * denoised AO as rm_rtao_temporal writes it from the accumulated one.
rm_rtdenoise.metal: * from the denoised visibility as rm_rtsun_temporal writes it from the
rm_rtdir.metal: * tmat as rm_rtdir_seen's (a map triangle outside the table counts as the
rm_rtdir.metal: /* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */
rm_rtmodel.metal: * the depth hack's 0 .. 0.3 (mtl_rtm_weapon_ndc), as rm_rtm_weapon_unproject,
rm_rtmodel.metal: float overbright;   /* gl1_overbrightbits as rm_alias_shade reads it, 0 for none */
rm_rtmtemporal.metal: * point, as rm_rtm_trace's, blended with the history where the G-buffer's
rm_rtmtemporal.metal: /* the world's terms at the model's point and normal, as rm_rtm_trace's */
rm_rtptemporal.metal: /* the world position of a pixel's centre at its depth, as rm_rtdir_position */
rm_rtshadow.metal: * RT7 at the traced size, fused into the trace as rm_rts_temporal: each
rm_rtshadow.metal: * for a brush entity, its world-to-object rows; as rm_rts_gb_lookup (the
rm_rtshadow.metal: /* the world position of a pixel's centre at its depth, as rm_rts_unproject */
rm_rtsun.metal: * (RGBA32Float at the traced size) as rm_rtsun_temporal's; the visibility
rm_rtsun.metal: * RT7 at the traced size, as rm_rtsun_temporal: each traced pixel's
rm_rtsun.metal: * RT7's 5 x 5 denoiser at the traced size, as rm_rtsun_denoise: on the
rm_rtsun.metal: * and the light as rm_rtsun_trace writes them, with the pixel's own
rm_rtsun.metal: * itself, as rm_rtsun_trace; below the floor and facing the sun, the
rm_rtsun.metal: /* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */
rm_rtwater.metal: /* the world point at pixel coordinates pc (a centre is n + 0.5) and depth, as rm_rts_unproject (TASK55) */
common/mtl_gbuf_math.h: /* the material ids of the G-buffer (design section 3), as rm_rt.h's RM_RT_MAT_* */
common/mtl_gbuf_math.h: * frame (mtl_world_lm with env and scale, as rm_fragment_world_lm); an
common/mtl_rtao_math.h: * to [floor, 1], floor being r_rt_ao_min as rm_rtao_floor reads it (0 to
common/mtl_rtup_math.h: * (3) to 1 / v, as rm_rtao_div rounds r_rt_ao_scale (1.5 goes up to 2,
common/mtl_rtw_math.h: /* how far a ray looks when nothing bounds it (the longest a map holds, as RM_RTAO_RANGE_MAX) */
EOF
}
cm_cap=27 # cm_known's length: lowered with each line struck off, never raised
cm_list() { # <metal dir>: its shader sources, sorted: every .metal, every common/*.h, each other .h a .metal includes
	(
		cd "$1" || exit 1
		find . -name '*.metal' -type f
		find ./common -name '*.h' -type f
		find . -name '*.metal' -type f -exec grep -hE '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]+\.h"' {} + |
			sed -E 's/^[^"]*"([^"]+)".*/\1/' | while IFS= read -r ch; do [ -f "$ch" ] && printf './%s\n' "$ch"; done
	) | sed 's|^\./||' | LC_ALL=C sort -u
}
cm_marks() { # <metal dir>: every marker line of its shader sources, as cm_known spells them, sorted
	cm_list "$1" | while IFS= read -r cf; do
		grep -iE "$cm_pat" "$1/$cf" | sed -E 's/^[[:space:]]+//' | while IFS= read -r cl; do
			printf '%s: %s\n' "$cf" "$cl"
		done
	done | LC_ALL=C sort
}
cm_why() { # <metal dir> <known list>: one line per marker not on the list, per listed line gone, and one when the list is not cm_cap lines; none when they agree
	cm_marks "$1" > "${tmp:?}/cm-got"
	LC_ALL=C sort "$2" > "${tmp:?}/cm-want"
	LC_ALL=C comm -23 "${tmp:?}/cm-got" "${tmp:?}/cm-want" | sed 's/^/cm: a copy marker: /'
	LC_ALL=C comm -13 "${tmp:?}/cm-got" "${tmp:?}/cm-want" | sed 's/^/cm: a listed marker is gone, strike it off cm_known: /'
	cm_n=$(wc -l < "$2" | tr -d ' ')
	[ "$cm_n" = "$cm_cap" ] ||
		echo "cm: cm_known holds $cm_n lines, not cm_cap's $cm_cap: the list never grows, and cm_cap is lowered with each line struck off"
}
cm_known > "${tmp:?}/cm-known"
cm_files=$(cm_list "$rm_dir" | grep -c '\.metal$' || :)
cm_hdrs=$(cm_list "$rm_dir" | grep -c '\.h$' || :)
cm_known_n=$(wc -l < "${tmp:?}/cm-known" | tr -d ' ')
cm_mut=0
cm_why "$rm_dir" "${tmp:?}/cm-known" > "${tmp:?}/cm.out"
if [ -s "${tmp:?}/cm.out" ]; then
	cat "${tmp:?}/cm.out"
	bad "a shader source under $rm_dir holds a copy marker outside the known list, a known one is gone, or the list is not cm_cap lines (lines above)"
elif [ "$cm_files" -lt 20 ] || [ "$cm_hdrs" -lt 20 ]; then
	bad "the copy-marker check read $cm_files .metal files and $cm_hdrs headers, fewer than the 20 of each it should"
else
	if [ "$mskip" != 1 ]; then
	for cmk in asfn copied header gone grown; do
		rm -rf "${tmp:?}/cm"
		cp "${tmp:?}/cm-known" "${tmp:?}/cm-known-mut"
		cm_list "$rm_dir" | while IFS= read -r cf; do
			mkdir -p "${tmp:?}/cm/$(dirname "$cf")"
			cp "$rm_dir/$cf" "${tmp:?}/cm/$cf"
		done
		case $cmk in
			asfn) cm_mf=rm_rtshadow_rs.metal cm_want='cm: a copy marker: rm_rtshadow_rs.metal: /* the term, as rm_rts_finish */'
				printf '%s\n' '/* the term, as rm_rts_finish */' >> "${tmp:?}/cm/$cm_mf" ;;
			copied) cm_mf=rm_rtao_rs.metal cm_want="cm: a copy marker: rm_rtao_rs.metal: * so the struct and the source pixel's helper are copied here."
				printf '%s\n' " * so the struct and the source pixel's helper are copied here." >> "${tmp:?}/cm/$cm_mf" ;;
			header) cm_mf=common/rm_rts_stages.h cm_want='cm: a copy marker: common/rm_rts_stages.h: /* the term, as rm_rts_finish */'
				printf '%s\n' '/* the term, as rm_rts_finish */' >> "${tmp:?}/cm/$cm_mf" ;;
			gone) cm_mf=rm_rtsun.metal
				cm_want="cm: a listed marker is gone, strike it off cm_known: rm_rtsun.metal: /* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */"
				grep -vF "/* the world position of a pixel's centre at its depth, as rm_rts_unproject (TASK55) */" \
					"$rm_dir/$cm_mf" > "${tmp:?}/cm/$cm_mf" || : ;;
			# round 1 (review N1): a marker planted and its line added to the list, so only the length refuses it
			grown) cm_mf=rm_rtao_rs.metal
				cm_want="cm: cm_known holds $((cm_cap + 1)) lines, not cm_cap's $cm_cap: the list never grows, and cm_cap is lowered with each line struck off"
				printf '%s\n' '/* grown, as rm_rts_finish */' >> "${tmp:?}/cm/$cm_mf"
				printf '%s\n' 'rm_rtao_rs.metal: /* grown, as rm_rts_finish */' >> "${tmp:?}/cm-known-mut" ;;
		esac
		cm_why "${tmp:?}/cm" "${tmp:?}/cm-known-mut" > "${tmp:?}/cm-mut.out"
		if cmp -s "$rm_dir/$cm_mf" "${tmp:?}/cm/$cm_mf"; then
			bad "the copy-marker mutant ($cmk) changed nothing"
		elif [ ! -s "${tmp:?}/cm-mut.out" ]; then
			bad "the copy-marker check passes the mutant ($cmk)"
		elif [ "$(cat "${tmp:?}/cm-mut.out")" != "$cm_want" ]; then
			cat "${tmp:?}/cm-mut.out"
			bad "the copy-marker mutant ($cmk) is not refused by its own line alone"
		else
			cm_mut=$((cm_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  copy-marker mutant %s: %s\n' "$cmk" "$cm_want"
		fi
	done
	fi
	rm -rf "${tmp:?}/cm" "${tmp:?}/cm-known-mut"
	[ "$mskip" = 1 ] || [ "$cm_mut" -eq 5 ] || bad "the copy-marker check refused $cm_mut of its 5 mutants"
fi
# TASK262 round 1 (review I1): what the removed text pins held beside the copies, the render stage's
# fragments against the back end that draws them. None is a copy, and no recurring check draws a
# render-stage fragment (r_rt_stage defaults to 0; the -stage1 scenarios of FIX362 need game data), so each side is
# a line pinned once in its function (leading whitespace dropped, whitespace squeezed, grep -cxF):
# - the pass textures' colour formats: each pass pipeline's colour attachment (the effect's
#   rmb_rtstage_t, FIX364) and the texture it draws into (t_out_lo, t_ao_lo, made in rmb_rts_prepare_lo
#   and rmb_rtao_prepare_lo): RG32Uint for the shadows, R8Unorm for the AO (rsfmtpipe, rsfmttex,
#   aofmtpipe, aofmttex);
# - the AO's rays: the fragment's two-ray test (v.rays >= 2u in rm_rtao_rs_light) and the back end's
#   kernel for the compute path ((view.rays < 2) ? one_pipe : trace_pipe in rmb_rtao_trace) (raysfrag,
#   rayshost);
# - the light's rounding: rm_rtao_rs_texel's, RGBA16Unorm's or (HD6) RGBA16Float's, each channel's call in rm_rtao_rs_light,
#   and rmb_rtao_prepare's light texture, of the format in force (u16frag, u16r, u16g, u16b, u16a, u16host);
# - the divisor's binding: rm_fragment_rts_lo_rs's buffer 13 and the bytes rmb_rts_trace_rs_lo sets at
#   fragment index 13 (divfrag, divhost).
# TASK25, the water's pass (rm_rtwater_rs.metal, rmb_rtwater.m's stage, rmb_rtw_trace_rs): the two attachments'
# formats in the order of rm_rtw_rs_out's colours, RGBA8Unorm and R32Float (watfmt0, watfmt1); the divisor
# at 17 in both fragments and in the pass (watdiv, watdivws, watdivhost); and the counts of a fragment's
# SIMD group: a helper lane not live (watlive), the adding lane the first live one (watfirst), a helper
# lane's counts masked to 0 (watmask, wateyes, watls) and the listed pixels added (watlisted).
# TASK25 slice 2, the sun's pass (rm_rtsun_rs.metal, rmb_rtsun.m's stage, rmb_rtsun_prepare and its traced-size twin):
# the two attachments' formats in the order of the fragments' colours, R8Uint and, at divisor 1, the light's (RGBA16Unorm here, HD6), below it
# R32Float (sunfmt0, sunfmt1), and the textures they are drawn into (suncls, sunlight, sunclslo, sunvislo); the pixel
# each fragment samples (sunpx, sunsrc); and its counts: a helper lane not live (sunlive), the adding lane the first
# live one (sunfirst), a helper lane's class taken as none (sunmask) and the sums added by that lane alone (sunadd).
# These are presence pins: each mutant edits its own pin's line, in that function alone, so it is
# refused by construction; it shows the grep finds the line, not that the two sides agree on meaning.
hp_count() { # <file> <function> <line>: how many lines of the function's body are line
	ao_fn_lines "$1" "$2" "${tmp:?}/hp-fn"
	grep -cxF "$3" "${tmp:?}/hp-fn" || :
}
hp_pins=0 hp_mut=0
mkdir "${tmp:?}/hp"
for hk in rsfmtpipe rsfmttex aofmtpipe aofmttex raysfrag rayshost u16frag u16r u16g u16b u16a u16host divfrag divhost \
	watfmt0 watfmt1 watdiv watdivws watdivhost watlive watfirst watmask wateyes watls watlisted \
	sunfmt0 sunfmt1 suncls sunlight sunclslo sunvislo sunpx sunsrc sunlive sunfirst sunmask sunadd; do
	case $hk in
		# FIX364: the pipelines' formats are in each effect's table (rmb_rtstage_t, its body named "stage" here)
		rsfmtpipe) h_f=rmb_rtshadow.m h_fn=stage h_line='.fmt = { { MTLPixelFormatBGRA8Unorm }, { MTLPixelFormatRG32Uint } }'
			h_from='MTLPixelFormatRG32Uint' h_to='MTLPixelFormatRG32Float' ;;
		rsfmttex) h_f=rmb_rtshadow.m h_fn=rmb_rts_prepare_lo
			h_line='MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Uint'
			h_from=':MTLPixelFormatRG32Uint' h_to=':MTLPixelFormatRG32Float' ;;
		aofmtpipe) h_f=rmb_rtao.m h_fn=stage
			h_line='.fmt = { { MTLPixelFormatBGRA8Unorm }, { MTLPixelFormatBGRA8Unorm }, { MTLPixelFormatR8Unorm } }'
			h_from='{ MTLPixelFormatR8Unorm }' h_to='{ MTLPixelFormatRGBA8Unorm }' ;;
		aofmttex) h_f=rmb_rtao.m h_fn=rmb_rtao_prepare_lo
			h_line='MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm'
			h_from=':MTLPixelFormatR8Unorm' h_to=':MTLPixelFormatRGBA8Unorm' ;;
		raysfrag) h_f=rm_rtao_rs.metal h_fn=rm_rtao_rs_light
			h_line='const float ao = rm_rtao_world_ao(v, px, m, v.rays >= 2u, depth, normal, tile, ias, inst, tmat, ntris, traced, up,'
			h_from='v.rays >= 2u' h_to='v.rays >= 1u' ;;
		rayshost) h_f=rmb_rtao.m h_fn=rmb_rtao_trace
			h_line='[ce setComputePipelineState:(view.div > 1) ? lo_pipe : (view.rays < 2) ? one_pipe : trace_pipe];'
			h_from='(view.rays < 2)' h_to='(view.rays < 1)' ;;
		u16frag) h_f=rm_rtao_rs.metal h_fn=rm_rtao_rs_texel
			h_line='return (lim > 1.0f) ? float(half(x)) : rint(saturate(x) * 65535.0f) / 65535.0f;'
			h_from='rint(saturate(x) * 65535.0f) / 65535.0f' h_to='saturate(x)' ;;
		u16r|u16g|u16b|u16a) h_c=${hk#u16} h_f=rm_rtao_rs.metal h_fn=rm_rtao_rs_light
			h_line="l.$h_c = rm_rtao_rs_texel(l.$h_c, lim);" h_from="l.$h_c = rm_rtao_rs_texel(l.$h_c, lim);" h_to="l.$h_c = l.$h_c;" ;;
		u16host) h_f=rmb_rtao.m h_fn=rmb_rtao_prepare h_line='d.pixelFormat = lf;'
			h_from='lf;' h_to='MTLPixelFormatRGBA16Float;' ;;
		divfrag) h_f=rm_rtshadow_rs.metal h_fn=rm_fragment_rts_lo_rs h_line='constant rm_rts_lo &lo [[buffer(13)]],'
			h_from='[[buffer(13)]]' h_to='[[buffer(12)]]' ;;
		divhost) h_f=rmb_rtshadow.m h_fn=rmb_rts_trace_rs_lo h_line='[re setFragmentBytes:&lov length:sizeof(lov) atIndex:13];'
			h_from='setFragmentBytes:&lov length:sizeof(lov) atIndex:13];' h_to='setFragmentBytes:&lov length:sizeof(lov) atIndex:12];' ;;
		watfmt0|watfmt1) h_f=rmb_rtwater.m h_fn=stage
			h_line='.fmt = { { MTLPixelFormatRGBA8Unorm, MTLPixelFormatR32Float }, { MTLPixelFormatRGBA8Unorm, MTLPixelFormatR32Float } }'
			h_from='.fmt = { { MTLPixelFormatRGBA8Unorm' h_to='.fmt = { { MTLPixelFormatBGRA8Unorm'
			[ "$hk" = watfmt0 ] || { h_from='MTLPixelFormatR32Float } }'; h_to='MTLPixelFormatR16Float } }'; } ;;
		watdiv|watdivws) h_f=rm_rtwater_rs.metal h_fn=rm_fragment_rtw_trace_rs h_line='constant rm_rtw_lo &lo [[buffer(17)]])'
			h_from='[[buffer(17)]]' h_to='[[buffer(16)]]'
			[ "$hk" = watdiv ] || h_fn=rm_fragment_rtw_trace_ws_rs ;;
		watdivhost) h_f=rmb_rtwater.m h_fn=rmb_rtw_trace_rs h_line='[re setFragmentBytes:&lov length:sizeof(lov) atIndex:17];'
			h_from='[re setFragmentBytes:&lov length:sizeof(lov) atIndex:17];' h_to='[re setFragmentBytes:&lov length:sizeof(lov) atIndex:16];' ;;
		watlive) h_f=rm_rtwater_rs.metal h_fn=rm_rtw_rs_end h_line='const bool live = !simd_is_helper_thread();'
			h_from='!simd_is_helper_thread()' h_to='true' ;;
		watfirst) h_f=rm_rtwater_rs.metal h_fn=rm_rtw_rs_end
			h_line='const bool first = (simd_prefix_exclusive_sum(live ? 1u : 0u) == 0u) && live;'
			h_from='(simd_prefix_exclusive_sum(live ? 1u : 0u) == 0u) && live' h_to='simd_is_first()' ;;
		watmask) h_f=rm_rtwater.metal h_fn=rm_rtw_px_count
			h_line='const uint water = live ? s.water : 0u, trans = live ? s.trans : 0u;'
			h_from='water = live ? s.water : 0u' h_to='water = s.water' ;;
		wateyes) h_f=rm_rtwater.metal h_fn=rm_rtw_px_count
			h_line='const uint c_ey = simd_sum(live ? s.eyes : 0u), c_li = simd_sum((water && (s.from == MTL_RTW_LIT)) ? 1u : 0u);'
			h_from='simd_sum(live ? s.eyes : 0u)' h_to='simd_sum(s.eyes)' ;;
		watls) h_f=rm_rtwater_rs.metal h_fn=rm_rtw_rs_end h_line='const uint c_ls = simd_sum((live && listed) ? 1u : 0u);'
			h_from='(live && listed)' h_to='listed' ;;
		watlisted) h_f=rm_rtwater_rs.metal h_fn=rm_rtw_rs_end
			h_line='atomic_fetch_add_explicit(&counts[RM_RTW_C_LISTED], c_ls, memory_order_relaxed);'
			h_from='atomic_fetch_add_explicit(&counts[RM_RTW_C_LISTED], c_ls, memory_order_relaxed);' h_to='(void)c_ls;' ;;
		sunfmt0|sunfmt1) h_f=rmb_rtsun.m h_fn=stage
			h_line='.fmt = { { MTLPixelFormatR8Uint, MTLPixelFormatRGBA16Unorm }, { MTLPixelFormatR8Uint, MTLPixelFormatR32Float } }'
			h_from='.fmt = { { MTLPixelFormatR8Uint' h_to='.fmt = { { MTLPixelFormatR16Uint'
			[ "$hk" = sunfmt0 ] || { h_from='MTLPixelFormatR32Float'; h_to='MTLPixelFormatR16Float'; } ;;
		suncls) h_f=rmb_rtsun.m h_fn=rmb_rtsun_prepare
			h_line='MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint'
			h_from=':MTLPixelFormatR8Uint' h_to=':MTLPixelFormatR16Uint' ;;
		sunlight) h_f=rmb_rtsun.m h_fn=rmb_rtsun_prepare
			h_line='d.pixelFormat = lf;'
			h_from='lf;' h_to='MTLPixelFormatRGBA16Float;' ;;
		sunclslo) h_f=rmb_rtsun.m h_fn=rmb_rtsun_prepare_lo
			h_line='MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Uint'
			h_from=':MTLPixelFormatR8Uint' h_to=':MTLPixelFormatR16Uint' ;;
		sunvislo) h_f=rmb_rtsun.m h_fn=rmb_rtsun_prepare_lo
			h_line='d.pixelFormat = MTLPixelFormatR32Float;'
			h_from='MTLPixelFormatR32Float;' h_to='MTLPixelFormatR16Float;' ;;
		sunpx) h_f=rm_rtsun_rs.metal h_fn=rm_fragment_rtsun_rs
			h_line='const uint2 px = uint2(in.position.xy);'
			h_from='uint2(in.position.xy)' h_to='uint2(in.position.xy) + 1u' ;;
		sunsrc) h_f=rm_rtsun_rs.metal h_fn=rm_fragment_rtsun_lo_rs
			h_line='const uint2 sp = rm_rtsun_lo_src(uint2(in.position.xy), v.div, depth.get_width(), depth.get_height());'
			h_from='rm_rtsun_lo_src(uint2(in.position.xy), v.div, depth.get_width(), depth.get_height())' h_to='uint2(in.position.xy)' ;;
		sunlive) h_f=rm_rtsun_rs.metal h_fn=rm_rtsun_rs_count
			h_line='const bool live = !simd_is_helper_thread();'
			h_from='!simd_is_helper_thread()' h_to='true' ;;
		sunfirst) h_f=rm_rtsun_rs.metal h_fn=rm_rtsun_rs_count
			h_line='const bool first = (simd_prefix_exclusive_sum(live ? 1u : 0u) == 0u) && live;'
			h_from='(simd_prefix_exclusive_sum(live ? 1u : 0u) == 0u) && live' h_to='simd_is_first()' ;;
		sunmask) h_f=rm_rtsun_rs.metal h_fn=rm_rtsun_rs_count
			h_line='rm_rtsun_px_count(live ? cls : MTL_RTSUN_C_NONE, first, counts);'
			h_from='live ? cls : MTL_RTSUN_C_NONE' h_to='cls' ;;
		sunadd) h_f=rm_rtsun.metal h_fn=rm_rtsun_px_count
			h_line='if (first)'
			h_from='if (first)' h_to='if (true)' ;;
	esac
	h_n=$(hp_count "$rm_dir/$h_f" "$h_fn" "$h_line")
	if [ "$h_n" != 1 ]; then
		bad "$h_f: $h_fn's line ($hk) is there $h_n times, not once: $h_line"
		continue
	fi
	hp_pins=$((hp_pins + 1))
	h_t=$(fn_sub "$rm_dir/$h_f" "$h_fn" "$h_from" "$h_to" "${tmp:?}/hp/$h_f")
	if [ "$h_t" != 1 ]; then
		bad "the host/shader mutant ($hk)'s target is in $h_fn $h_t times, not once: $h_from"
	elif cmp -s "$rm_dir/$h_f" "${tmp:?}/hp/$h_f"; then
		bad "the host/shader mutant ($hk) changed nothing"
	elif [ "$(hp_count "${tmp:?}/hp/$h_f" "$h_fn" "$h_line")" = 1 ]; then
		bad "the host/shader pin passes the mutant ($hk)"
	else
		hp_mut=$((hp_mut + 1))
		[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  host/shader pin %s: %s in %s once; mutant refused (%s -> %s)\n' \
			"$hk" "$h_f" "$h_fn" "$h_from" "$h_to"
	fi
	rm -f "${tmp:?}/hp/$h_f"
done
[ "$hp_pins" -eq 37 ] && [ "$hp_mut" -eq 37 ] || bad "the host/shader pins: $hp_pins of 37 lines pinned, $hp_mut of 37 mutants refused"
# Slice 4: the shadows' counts from the fragment stage (rm_rts_rs_count, rm_rtshadow_rs_count.h) are the
# kernels' line for line: its four sums and four adds are rm_rts_finish's and rm_rts_lo_finish's
# (rm_rtshadow.metal) with the kernels' "s." dropped (the fragment's copies are masked for helper lanes),
# whitespace squeezed, each set once in its function (ct pins: 2, the two kernels). Four more lines are
# pinned once in the helper (the helper-lane test, the lane's rank among the live lanes, the counts masked
# for helper lanes, and the lane that adds; round 2, review N2, added the rank and the mask) and the
# helper's call once in each of the three fragments that trace the shadows (7 presence pins). Mutants it
# must refuse, each on its own line, each target once in its file: two adds' slots swapped (ctswap), the
# primary rays dropped from the rays (ctprim), the in-range count made the shadowed one (ctrange), the test
# and the adding lane made the kernel's (ctlive, ctfirst), the rank taken over every lane (ctbefore), the
# flags left unmasked (ctmask), and the call dropped from each fragment (ctcallrs, ctcalllo, ctcallao).
ct_lines() { # <file> <function> <out>: the function's sums and adds, "s." dropped; 0 when there are 8
	ao_fn_lines "$1" "$2" "$3.fn"
	grep -E '^(const uint c_(in|tr|sh|ry) = simd_sum\(|atomic_fetch_add_explicit\(&counts\[[0-3]\], c_)' "$3.fn" |
		sed 's/s\.//g' > "$3"
	[ "$(wc -l < "$3" | tr -d ' ')" = 8 ]
}
ct_ok() { # <rm_rtshadow_rs_count.h> <rm_rtshadow_rs.metal> <rm_rtao_rs.metal>: 0 when every count pin holds
	ct_lines "$1" rm_rts_rs_count "${tmp:?}/ct-frag" || return 1
	ct_lines "$rm_dir/rm_rtshadow.metal" rm_rts_finish "${tmp:?}/ct-fin" || return 1
	ct_lines "$rm_dir/rm_rtshadow.metal" rm_rts_lo_finish "${tmp:?}/ct-lofin" || return 1
	cmp -s "${tmp:?}/ct-frag" "${tmp:?}/ct-fin" && cmp -s "${tmp:?}/ct-frag" "${tmp:?}/ct-lofin" || return 1
	ao_fn_lines "$1" rm_rts_rs_count "${tmp:?}/ct-h"
	[ "$(grep -cxF 'const bool live = !simd_is_helper_thread();' "${tmp:?}/ct-h")" = 1 ] || return 1
	[ "$(grep -cxF 'if (live && (before == 0u))' "${tmp:?}/ct-h")" = 1 ] || return 1
	# round 2 (review N2): the lane's rank among the live lanes, and the helper lanes' counts masked to 0
	[ "$(grep -cxF 'const uint before = simd_prefix_exclusive_sum(live ? 1u : 0u);' "${tmp:?}/ct-h")" = 1 ] || return 1
	[ "$(grep -cxF 'const uint flags = live ? s.flags : 0u, rays = live ? s.rays : 0u, primary = live ? s.primary : 0u;' "${tmp:?}/ct-h")" = 1 ] || return 1
	for ct_fe in "$2:rm_fragment_resolve_rts_rs" "$2:rm_fragment_rts_lo_rs" "$3:rm_fragment_resolve_rts_ao_rs"; do
		ao_fn_lines "${ct_fe%%:*}" "${ct_fe#*:}" "${tmp:?}/ct-call"
		[ "$(grep -cxF 'rm_rts_rs_count(s, counts);' "${tmp:?}/ct-call")" = 1 ] || return 1
	done
}
ct_pins=0 ct_mut=0
ct_h=$rm_dir/rm_rtshadow_rs_count.h ct_rs=$rm_dir/rm_rtshadow_rs.metal ct_ao=$rm_dir/rm_rtao_rs.metal
if ! ct_ok "$ct_h" "$ct_rs" "$ct_ao"; then
	[ -f "${tmp:?}/ct-frag" ] && [ -f "${tmp:?}/ct-fin" ] && diff "${tmp:?}/ct-fin" "${tmp:?}/ct-frag" || :
	bad "the shadows' fragment counts are not the kernels' line for line, or a pinned line is not there once"
else
	ct_pins=9
	mkdir "${tmp:?}/ct"
	if [ "$mskip" != 1 ]; then
	for ctk in ctswap ctprim ctrange ctlive ctfirst ctbefore ctmask ctcallrs ctcalllo ctcallao; do
		ct_fn=
		case $ctk in
			ctswap) ct_f=h; ct_from='atomic_fetch_add_explicit(&counts[1], c_tr'; ct_to='atomic_fetch_add_explicit(&counts[2], c_tr' ;;
			ctprim) ct_f=h; ct_from='simd_sum(rays + primary)'; ct_to='simd_sum(rays)' ;;
			ctrange) ct_f=h; ct_from='simd_sum((flags & MTL_RTS_IN_RANGE) ? 1u : 0u)'; ct_to='simd_sum((flags & MTL_RTS_SHADOWED) ? 1u : 0u)' ;;
			ctlive) ct_f=h; ct_from='const bool live = !simd_is_helper_thread();'; ct_to='const bool live = true;' ;;
			ctfirst) ct_f=h; ct_from='if (live && (before == 0u))'; ct_to='if (simd_is_first())' ;;
			# round 2 (review N2): every lane's rank counted, helper lanes too; a helper lane's flags left unmasked
			ctbefore) ct_f=h; ct_from='simd_prefix_exclusive_sum(live ? 1u : 0u)'; ct_to='simd_prefix_exclusive_sum(1u)' ;;
			ctmask) ct_f=h; ct_from='const uint flags = live ? s.flags : 0u'; ct_to='const uint flags = s.flags' ;;
			ctcallrs) ct_f=rs; ct_fn=rm_fragment_resolve_rts_rs; ct_from='rm_rts_rs_count(s, counts);'; ct_to='(void)counts;' ;;
			ctcalllo) ct_f=rs; ct_fn=rm_fragment_rts_lo_rs; ct_from='rm_rts_rs_count(s, counts);'; ct_to='(void)counts;' ;;
			ctcallao) ct_f=ao; ct_fn=rm_fragment_resolve_rts_ao_rs; ct_from='rm_rts_rs_count(s, counts);'; ct_to='(void)counts;' ;;
		esac
		case $ct_f in h) ct_src=$ct_h ;; rs) ct_src=$ct_rs ;; ao) ct_src=$ct_ao ;; esac
		cp "$ct_h" "${tmp:?}/ct/h"
		cp "$ct_rs" "${tmp:?}/ct/rs"
		cp "$ct_ao" "${tmp:?}/ct/ao"
		if [ -n "$ct_fn" ]; then
			# the call is in two functions of rm_rtshadow_rs.metal: the mutant is made in its own alone
			ct_n=$(fn_sub "$ct_src" "$ct_fn" "$ct_from" "$ct_to" "${tmp:?}/ct/$ct_f")
		else
			ct_n=$(grep -cF "$ct_from" "$ct_src")
			awk -v f="$ct_from" -v t="$ct_to" '{ i = index($0, f); if (i) $0 = substr($0, 1, i - 1) t substr($0, i + length(f)); print }' \
				"$ct_src" > "${tmp:?}/ct/$ct_f"
		fi
		if [ "$ct_n" != 1 ]; then
			bad "the fragment count mutant ($ctk)'s target is there $ct_n times, not once"
		elif cmp -s "$ct_src" "${tmp:?}/ct/$ct_f"; then
			bad "the fragment count mutant ($ctk) changed nothing"
		elif ct_ok "${tmp:?}/ct/h" "${tmp:?}/ct/rs" "${tmp:?}/ct/ao"; then
			bad "the fragment count pins pass the mutant ($ctk)"
		else
			ct_mut=$((ct_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  count mutant %s: refused\n' "$ctk"
		fi
	done
	fi
	[ "$mskip" = 1 ] || [ "$ct_mut" -eq 10 ] || bad "the fragment count pins refused $ct_mut of their 10 mutants"
fi
# Slice 2 (review note 2a): the wiring of each effect's stage, each line once in its file (leading
# whitespace dropped): the scene asks the back end (set) and makes the line from its answer (taken), the
# AO's rule reads the sun and the shadows' stage (aorule), and the shadows' resolve takes the AO into it
# (join). One mutant of each, which the pin must refuse, each on its own line. These are presence pins only:
# each mutant replaces the very line its pin greps for, so it is refused by construction; it shows the grep
# finds the line, not that the line is reached. Round 2 (review N2): a pin of two lines in a row in one
# function (w_fn, w_next), or one whose mutant keeps its line's start (aocall, the denoiser's input made 0), is
# a wrong edit that keeps a line with the pin's target.
wire_n() { # <file> <line>: how many lines of file are line, leading whitespace dropped
	sed -E 's/^[[:space:]]+//' "$1" | grep -cxF "$2"
}
wire_pair_n() { # <file> <function> <line> <next>: how many times line is followed by next in the function, "{" and blank lines skipped
	ao_fn_lines "$1" "$2" "${tmp:?}/wire-fn"
	awk -v a="$3" -v b="$4" '$0 == "{" || $0 == "" { next } p && ($0 == b) { n++ } { p = ($0 == a) } END { print n + 0 }' "${tmp:?}/wire-fn"
}
wire_body_n() { # <file> <function> <line>: 1 when the function's body is that line and no other (FIX362)
	ao_fn_lines "$1" "$2" "${tmp:?}/wire-fn"
	awk -v a="$3" '$0 == "{" || $0 == "" { next } { k++ } $0 == a { n++ } END { print ((k == 1) && (n == 1)) ? 1 : 0 }' "${tmp:?}/wire-fn"
}
wire_count() { # <file>: the current pin's count in file (wire_pair_n with w_fn and w_next, wire_body_n with w_fn alone, or wire_n)
	if [ -n "$w_next" ]; then wire_pair_n "$1" "$w_fn" "$w_line" "$w_next"
	elif [ -n "$w_fn" ]; then wire_body_n "$1" "$w_fn" "$w_line"
	else wire_n "$1" "$w_line"; fi
}
wire_pins=0 wire_mut=0
mkdir "${tmp:?}/wire"
# Slice 3: the AO's view of the shadows' stage (aoinres, through rm_rtg_stage_in_resolve), the shadows'
# divisor kept for it (rtsdivset) and each back end's pass taken in its trace (rtslotrace, aolotrace).
# TASK25, the water's: the scene asks the back end (watset) with the rule's answer for this view's divisor
# (watrule) and says what it took (wattaken); the trace draws the pass where asked and runs the dispatch only
# where the pass did not draw (wattrace), and tells the slot's reader which it was (watslot).
# TASK25 slice 2, the sun's: the scene's three (sunset, sunrule, suntaken) and the accumulation the rule reads
# (sunacc, from rmb_rtsun_temporal); the trace draws the pass and returns, so the dispatch after it runs only where
# the pass did not draw (suntrace); the pass's pipeline for the divisor (sunpipe), its two outputs (sunout0,
# sunout1), counts (suncnt), upsample (sunup), slot (sunslot) and the light it hands the resolve (sunret).
# FIX364, each effect's table and calls of the one helper: its fragments in the order its pipelines are asked for
# by (*frag), the ones a view needs (*mask: every effect's set_stage is that call and nothing else), and the
# request taken once by the trace (*asked); the rule's own pins are at their arms below.
# FIX362, the lines a pin scenario names, true when they are printed: each back end says the render stage ran
# only beside the draw (rtsdrewlo, rtsdrewres, aodrewlo, aodrewres, sundrew, watdrew; rtsjoinset and rtsjoined, the
# AO in the shadows' resolve); each scene's line asks it (rtsdue, aodue, sundue, watdue) and is printed once (rtssaid,
# aosaid, sunsaid, watsaid), after the resolve (drawnorder). Each one's reader is what ran and nothing else (rtsget,
# aoget, sunget, watget), and the joined resolve sets the AO's (aojoinset). The back end's open ring is an open frame
# that is not skipped (ringopen), and nothing is held in any other (ringhold). An MD5's line is asked where the back
# end took its draw (md5drawn); a map's load lets the ring's be printed again (md5map).
for wk in rtstaken rtsset aotaken aoset aorule join aocall \
	aoinres rtsdivset rtslotrace aolotrace rtshist rtsrt7key \
	rtsrscnt rtslocnt rtsrstake rtslotake rtsrsdone rtsrcmd \
	wattaken watset watrule wattrace watslot \
	suntaken sunset sunrule sunacc suntrace sunpipe sunout0 sunout1 suncnt sunup sunslot sunret \
	rtsfrag aofrag watfrag sunfrag rtsasked aoasked sunasked watasked rtsdisp aodisp sundisp watdisp \
	rtsclose aoclose sunclose watclose rtsscene aoscene aofollow \
	watundo watneither rtsundo sunundo undofill passscene rtspass rtspassend aopass watpass rtsup watup \
	bindok setclosed setlatch setwant setran beginwant beginran disprefuse dispran latch unlatch out0 out1 stagetime \
	rtsdrewlo rtsdrewres rtsjoinset rtsjoined aodrewlo aodrewres sundrew watdrew \
	rtsdue aodue sundue watdue rtssaid aosaid sunsaid watsaid drawnorder \
	rtsget aoget sunget watget rtsmask aomask sunmask watmask aojoinset ringopen ringhold \
	md5drawn md5map fxmapload fxsizes fxbelow fxrts fxao fxsun fxwater fxdir fxscene fxkeep fxfree fxheld fxdrawing fxendframe \
	holdview holdend holdkeep holdmap holdreset \
	fxrtsact fxaoact fxsunact fxwateract fxdiract; do
	w_fn= w_next= w_from=
	case $wk in
		rtstaken) w_f=rm_rtshadowscene.c; w_line='const int stage = rm_rtg_stage_taken(asked, ready, &why);'
			w_to='const int stage = asked;' ;;
		rtsset) w_f=rm_rtshadowscene.c; w_line='const int ready = rmb_rts_set_stage(asked == RM_RTG_STAGE_RENDER);'
			w_to='const int ready = RM_RTG_STAGE_READY_YES;' ;;
		aotaken) w_f=rm_rtaoscene.c; w_line='const int stage = rm_rtg_stage_taken(asked, ready, &why);'
			w_to='const int stage = asked;' ;;
		aoset) w_f=rm_rtaoscene.c
			w_line='const int ready = rmb_rtao_set_stage(asked == RM_RTG_STAGE_RENDER, rts_rs);'
			w_to='const int ready = RM_RTG_STAGE_READY_YES;' ;;
		aorule) w_f=rm_rtaoscene.c; w_line='(int)v.show, RM_RTSun_Active(), (rts != RM_RTG_STAGE_NONE) && !rts_rs, &why);'
			w_to='(int)v.show, 0, 0, &why);' ;;
		join) w_f=rmb_rtshadow.m; w_line='id<MTLRenderPipelineState> ao_pipe = rmb_rtao_rs_join(enc, 12, rs_fno);'
			w_to='id<MTLRenderPipelineState> ao_pipe = nil;' ;;
		aocall) w_f=rm_rtaoscene.c
			w_line='const int asked = rm_rtg_stage_ao(RM_RT_StageAsked(), ao_path, (unsigned)div, rmb_rtao_denoises(), acc,'
			w_to='const int asked = rm_rtg_stage_ao(RM_RT_StageAsked(), ao_path, (unsigned)div, 0, acc,' ;;
		aoinres) w_f=rm_rtaoscene.c; w_line='const int rts_rs = rm_rtg_stage_in_resolve(rts, RM_RTS_StageDiv());'
			w_to='const int rts_rs = rts == RM_RTG_STAGE_RENDER;' ;;
		rtsdivset) w_f=rm_rtshadowscene.c; w_line='rts_stage_div = div;'; w_to='rts_stage_div = 1;' ;;
		rtslotrace) w_f=rmb_rtshadow.m; w_line='if (asked && (lo ? rmb_rts_trace_rs_lo(cmd, fno, slot, depth, normal, material, surface) :'
			w_to='if (0 && (lo ? rmb_rts_trace_rs_lo(cmd, fno, slot, depth, normal, material, surface) :' ;;
		aolotrace) w_f=rmb_rtao.m; w_line='if (asked && (view.div > 1) && rmb_rtao_trace_rs_lo(cmd, fno, slot, depth, normal, material, light))'
			w_to='if (0)' ;;
		# slice 4: the shadows' RT7 view given to the back end only where rm_rtg_stage_hist says so (rtshist:
		# the view given on the render stage too), and the line's key with RT7 in it (rtsrt7key)
		rtshist) w_f=rm_rtshadowscene.c
			w_line='rmb_rts_temporal(rm_rtg_stage_hist(stage, rt7) ? tv : NULL, (unsigned long)mtl_rtup_size((unsigned)w, div),'
			w_to='rmb_rts_temporal(tv, (unsigned long)mtl_rtup_size((unsigned)w, div),' ;;
		rtsrt7key) w_f=rm_rtshadowscene.c; w_line='const int key = rm_rtg_stage_rt7_key(rts_stage_view, rts_stage_why, rts_stage_div, rts_stage_rt7);'
			w_to='const int key = rm_rtg_stage_key(rts_stage_view, rts_stage_why, rts_stage_div);' ;;
		# slice 4: the shadows' render-stage counts bound for the resolve (rtsrscnt, buffer 16) and the pass
		# (rtslocnt, buffer 6), and each view's slot taken to be read (rtsrstake, rtslotake)
		rtsrscnt) w_f=rmb_rtshadow.m
			w_line='[enc setFragmentBuffer:counts offset:(NSUInteger)rs_slot * RMB_RTS_COUNTS * sizeof(uint32_t) atIndex:16];'
			w_to='(void)0;' ;;
		rtslocnt) w_f=rmb_rtshadow.m
			w_line='[re setFragmentBuffer:counts offset:(NSUInteger)slot * RMB_RTS_COUNTS * sizeof(uint32_t) atIndex:6];'
			w_to='(void)0;' ;;
		rtsrstake) w_f=rmb_rtshadow.m
			w_line='rmb_rts_slot_take(rs_slot, rs_fno, 0, (unsigned long)depth.width, (unsigned long)depth.height, 1u,'
			w_to='(void)(0,' ;;
		rtslotake) w_f=rmb_rtshadow.m
			w_line='rmb_rts_slot_take(slot, fno, timed, (unsigned long)w, (unsigned long)h, prep_div, (unsigned long)t_out_lo.width,'
			w_to='(void)(0,' ;;
		# FIX364: the one pass of the four effects (rmb_rt_stage_pass): from the vertex stage's start the time holds
		# the wait for the work ahead of the pass (TASK25)
		stagetime) w_f=rmb_rt.m; w_line='rp.sampleBufferAttachments[0].startOfFragmentSampleIndex = start;'
			w_to='rp.sampleBufferAttachments[0].startOfVertexSampleIndex = start;' ;;
		# slice 4 round 2 (review N1): the resolve's slot marked done by the handler of the command buffer that holds
		# its draw (rmb_frame_cmd), right after the slot is taken in rmb_rts_resolve_rs; the mutant, a wrong edit that
		# keeps a call there, puts it on the buffer the raster's end hands out instead
		rtsrsdone) w_f=rmb_rtshadow.m; w_fn=rmb_rts_resolve_rs; w_line='(unsigned long)depth.width, (unsigned long)depth.height);'
			w_next='rmb_rts_slot_done(rcmd, rs_slot, rs_fno);'
			w_from='rmb_rts_slot_done(rcmd, rs_slot, rs_fno);'; w_to='rmb_rts_slot_done(rmb_frame_compute(&rs_fno), rs_slot, rs_fno);' ;;
		# round 3 (review N3): the line that picks that buffer, the one holding the draw; the mutant takes the
		# compute path's buffer, a wrong source that keeps the pinned done call
		rtsrcmd) w_f=rmb_rtshadow.m; w_line='id<MTLCommandBuffer> rcmd = rmb_frame_cmd();'
			w_to='id<MTLCommandBuffer> rcmd = rmb_frame_compute(&rs_fno);' ;;
		wattaken) w_f=rm_rtwaterscene.c; w_line='const int stage = rm_rtg_stage_taken(asked, ready, &why);'
			w_to='const int stage = asked;' ;;
		watset) w_f=rm_rtwaterscene.c; w_line='const int ready = rmb_rtw_set_stage(asked == RM_RTG_STAGE_RENDER);'
			w_to='const int ready = RM_RTG_STAGE_READY_YES;' ;;
		watrule) w_f=rm_rtwaterscene.c; w_line='const int asked = rm_rtg_stage_water(RM_RT_StageAsked(), rtw_path, div, &why);'
			w_to='const int asked = rm_rtg_stage_water(RM_RT_StageAsked(), RM_RTG_RENDER, 1, &why);' ;;
		rtsasked|aoasked|sunasked|watasked) w_line='rmb_rt_stage_begin(&stage);'; w_to='0;'
			case $wk in
				rtsasked) w_f=rmb_rtshadow.m; w_line="const int asked = $w_line   /* TASK61: the view's queries on the render stage (rm_rtg_stage) */" ;;
				aoasked) w_f=rmb_rtao.m; w_line="int asked = $w_line   /* TASK61: the view's queries on the render stage (rm_rtg_stage_ao) */" ;;
				sunasked) w_f=rmb_rtsun.m; w_line="const int asked = $w_line   /* TASK25: this view's trace on the render stage (rm_rtg_stage_sun) */" ;;
				watasked) w_f=rmb_rtwater.m; w_line="const int asked = $w_line   /* TASK25: this view's trace on the render stage (rm_rtg_stage_water) */" ;;
			esac
			w_from='rmb_rt_stage_begin(&stage);' ;;
		wattrace) w_f=rmb_rtwater.m
			w_line='rs = asked ? rmb_rtw_trace_rs(cmd, fno, slot, ws, target, depth, normal, material) : 0;'; w_to='rs = 0;' ;;
		watslot) w_f=rmb_rtwater.m; w_line='slot_rs[slot] = (stage.ran == RM_RTG_STAGE_RENDER);'; w_to='slot_rs[slot] = 0;' ;;
		rtsfrag) w_f=rmb_rtshadow.m; w_line='.fs = { @"rm_fragment_resolve_rts_rs", @"rm_fragment_rts_lo_rs" },'
			w_to='.fs = { @"rm_fragment_rts_lo_rs", @"rm_fragment_resolve_rts_rs" },' ;;
		aofrag) w_f=rmb_rtao.m; w_line='.fs = { @"rm_fragment_resolve_ao_rs", @"rm_fragment_resolve_rts_ao_rs", @"rm_fragment_rtao_lo_rs" },'
			w_to='.fs = { @"rm_fragment_resolve_rts_ao_rs", @"rm_fragment_resolve_ao_rs", @"rm_fragment_rtao_lo_rs" },' ;;
		watfrag) w_f=rmb_rtwater.m; w_line='.fs = { @"rm_fragment_rtw_trace_rs", @"rm_fragment_rtw_trace_ws_rs" },'
			w_to='.fs = { @"rm_fragment_rtw_trace_ws_rs", @"rm_fragment_rtw_trace_rs" },' ;;
		suntaken) w_f=rm_rtsunscene.c
			w_line='const int stage = rm_rtg_stage_taken(asked, ready, &why);'
			w_to='const int stage = asked;' ;;
		sunset) w_f=rm_rtsunscene.c
			w_line='const int ready = rmb_rtsun_set_stage(asked == RM_RTG_STAGE_RENDER);'
			w_to='const int ready = RM_RTG_STAGE_READY_YES;' ;;
		sunrule) w_f=rm_rtsunscene.c
			w_line='const int asked = rm_rtg_stage_sun(RM_RT_StageAsked(), sun_path, v.div, acc, &why);'
			w_to='const int asked = rm_rtg_stage_sun(RM_RT_StageAsked(), sun_path, v.div, 0, &why);' ;;
		sunacc) w_f=rm_rtsunscene.c
			w_line='acc = rmb_rtsun_temporal(RM_RTT_ViewFor(view), (unsigned long)mtl_rtup_size((unsigned)w, v.div),'
			w_to='acc = 0; rmb_rtsun_temporal(RM_RTT_ViewFor(view), (unsigned long)mtl_rtup_size((unsigned)w, v.div),' ;;
		suntrace) w_f=rmb_rtsun.m; w_fn=rmb_rtsun_trace
			w_line='if (asked && rmb_rtsun_trace_rs(cmd, fno, slot, timed, lo, depth, normal, material, lm, base))'
			w_next='return t_light;'; w_from=$w_line; w_to='if (0)' ;;
		sunpipe) w_f=rmb_rtsun.m
			w_line='id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, lo, cmd, fno, lo ? t_cls_lo : t_class,'
			w_to='id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, 0, cmd, fno, lo ? t_cls_lo : t_class,' ;;
		sunout0) w_f=rmb_rtsun.m
			w_line='id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, lo, cmd, fno, lo ? t_cls_lo : t_class,'
			w_to='id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, lo, cmd, fno, t_class,' ;;
		sunout1) w_f=rmb_rtsun.m
			w_line='lo ? t_vis_lo : t_light, samples, first, lo ? MTLCounterDontSample : first + 1, 7);'
			w_to='t_light, samples, first, lo ? MTLCounterDontSample : first + 1, 7);' ;;
		suncnt) w_f=rmb_rtsun.m
			w_line='[re setFragmentBuffer:counts offset:(NSUInteger)slot * RMB_RTSUN_COUNTS * sizeof(uint32_t) atIndex:6];'
			w_to='[re setFragmentBuffer:counts offset:0 atIndex:6];' ;;
		sunup) w_f=rmb_rtsun.m
			w_line='rmb_rtsun_encode_lo(ce, depth.width, depth.height, 0);'
			w_to='(void)0;' ;;
		sunslot) w_f=rmb_rtsun.m
			w_line='rmb_rtsun_slot_take(cmd, fno, slot, timed, lo, depth.width, depth.height);'
			w_to='(void)0;' ;;
		sunret) w_f=rmb_rtsun.m; w_fn=rmb_rtsun_trace_rs; w_line='rmb_rtsun_slot_take(cmd, fno, slot, timed, lo, depth.width, depth.height);'
			w_next='stage.ran = RM_RTG_STAGE_RENDER;'; w_from=$w_line; w_to='(void)0;' ;;
		sunfrag) w_f=rmb_rtsun.m; w_line='.fs = { @"rm_fragment_rtsun_rs", @"rm_fragment_rtsun_lo_rs" },'
			w_to='.fs = { @"rm_fragment_rtsun_lo_rs", @"rm_fragment_rtsun_rs" },' ;;
		rtsdrewlo) w_f=rmb_rtshadow.m; w_fn=rmb_rts_trace_rs_lo; w_line='stage.ran = RM_RTG_STAGE_RENDER;'
			w_next='traced = 1;'; w_from=$w_line; w_to='' ;;
		rtsdrewres) w_f=rmb_rtshadow.m; w_fn=rmb_rts_resolve_rs; w_line='rmb_counts.draws++;'
			w_next='stage.ran = RM_RTG_STAGE_RENDER;'; w_from=$w_next; w_to='' ;;
		rtsjoinset) w_f=rmb_rtshadow.m; w_line='ao = (ao_pipe != nil);'; w_to='ao = 1;' ;;
		rtsjoined) w_f=rmb_rtshadow.m; w_fn=rmb_rts_resolve_rs; w_line='if (ao)'
			w_next='rmb_rtao_rs_joined();'; w_from='rmb_rtao_rs_joined();'; w_to='(void)0;' ;;
		aodrewlo) w_f=rmb_rtao.m; w_fn=rmb_rtao_trace_rs_lo; w_line='stage.ran = RM_RTG_STAGE_RENDER;'
			w_next='traced = 1;'; w_from=$w_line; w_to='' ;;
		aodrewres) w_f=rmb_rtao.m; w_fn=rmb_rtao_fx_resolve; w_line='rmb_counts.draws++;'
			w_next='rmb_rtao_rs_joined();'; w_from='rmb_rtao_rs_joined();'; w_to='(void)0;' ;;
		sundrew) w_f=rmb_rtsun.m; w_fn=rmb_rtsun_trace_rs; w_line='stage.ran = RM_RTG_STAGE_RENDER;'
			w_next='traced = 1;'; w_from=$w_line; w_to='' ;;
		watdrew) w_f=rmb_rtwater.m; w_fn=rmb_rtw_trace_rs; w_line='stage.ran = RM_RTG_STAGE_RENDER;'
			w_next='return 1;'; w_from=$w_line; w_to='' ;;
		rtsdue) w_f=rm_rtshadowscene.c; w_line='if ((rts_stage_view == RM_RTG_STAGE_NONE) || !rm_rtg_stage_due(rts_stage_view, rmb_rts_ran(), key, rts_stage_said))'; w_from='rmb_rts_ran()'; w_to='rts_stage_view' ;;
		aodue) w_f=rm_rtaoscene.c; w_line='if (!ao_viewed || !rm_rtg_stage_due(ao_stage, rmb_rtao_ran(), key, ao_stage_said))'; w_from='rmb_rtao_ran()'; w_to='ao_stage' ;;
		sundue) w_f=rm_rtsunscene.c; w_line='if (!sun_viewed || !rm_rtg_stage_due(sun_stage, rmb_rtsun_ran(), key, sun_stage_said))'; w_from='rmb_rtsun_ran()'; w_to='sun_stage' ;;
		watdue) w_f=rm_rtwaterscene.c; w_line='if (!rtw_viewed || !rm_rtg_stage_due(rtw_stage, rmb_rtw_ran(), key, rtw_stage_said))'; w_from='rmb_rtw_ran()'; w_to='rtw_stage' ;;
		rtssaid) w_f=rm_rtshadowscene.c; w_line='rts_stage_said = key;'; w_to='(void)key;' ;;
		aosaid) w_f=rm_rtaoscene.c; w_line='ao_stage_said = key;'; w_to='(void)key;' ;;
		sunsaid) w_f=rm_rtsunscene.c; w_line='sun_stage_said = key;'; w_to='(void)key;' ;;
		watsaid) w_f=rm_rtwaterscene.c; w_line='rtw_stage_said = key;'; w_to='(void)key;' ;;
		drawnorder) w_f=rm_main.c; w_fn=R_RenderViewGB; w_line='RM_GB_Resolve();'
			w_next='rm_rtfx_drawn(); /* the effects'\'' passes are encoded: what drew is known (FIX362) */'; w_from='rm_rtfx_drawn();'; w_to='' ;;
		aojoinset) w_f=rmb_rtao.m; w_fn=rmb_rtao_rs_joined; w_line='stage.ran = RM_RTG_STAGE_RENDER;'; w_to='' ;;
		rtsget) w_f=rmb_rtshadow.m; w_fn=rmb_rts_ran; w_line='return stage.ran;'; w_to='return RM_RTG_STAGE_RENDER;' ;;
		aoget) w_f=rmb_rtao.m; w_fn=rmb_rtao_ran; w_line='return stage.ran;'; w_to='return RM_RTG_STAGE_RENDER;' ;;
		sunget) w_f=rmb_rtsun.m; w_fn=rmb_rtsun_ran; w_line='return stage.ran;'; w_to='return RM_RTG_STAGE_RENDER;' ;;
		watget) w_f=rmb_rtwater.m; w_fn=rmb_rtw_ran; w_line='return stage.ran;'; w_to='return RM_RTG_STAGE_RENDER;' ;;
		rtsmask) w_f=rmb_rtshadow.m; w_fn=rmb_rts_set_stage
			w_line='return rmb_rt_stage_set(&stage, render, rts_open, (prep_div > 1) ? 2u : 1u);'
			w_to='return rmb_rt_stage_set(&stage, render, rts_open, 1u);' ;;
		aomask) w_f=rmb_rtao.m; w_fn=rmb_rtao_set_stage
			w_line='return rmb_rt_stage_set(&stage, render, ao_open, (view.div > 1) ? 4u : with_rts ? 3u : 1u);'
			w_to='return rmb_rt_stage_set(&stage, render, ao_open, (view.div > 1) ? 4u : 1u);' ;;
		# after the light's format, which follows r_hdr (TASK196 HD6)
		sunmask) w_f=rmb_rtsun.m; w_fn=rmb_rtsun_set_stage
			w_line='rmb_rt_stage_format(&stage, 0, 1, (MTLPixelFormat)rm_hdr_light_format(rmb_hdr_on()));'
			w_next='return rmb_rt_stage_set(&stage, render, sun_open, 3u);'; w_from=$w_next
			w_to='return rmb_rt_stage_set(&stage, render, sun_open, 1u);' ;;
		watmask) w_f=rmb_rtwater.m; w_fn=rmb_rtw_set_stage; w_line='return rmb_rt_stage_set(&stage, render, rtw_open, 3u);'
			w_to='return rmb_rt_stage_set(&stage, render, rtw_open, 1u);' ;;
		# FIX364: the rule. Each effect's: the dispatch encoded, then what ran said and an asked pass refused
		# (*disp: the mutant refuses none, so the line would never come), the stage closed with the effect's
		# pass (*close), and at scale 1 the resolve given the queries only where it can bind a scene (rtsscene,
		# aoscene), the AO following the shadows' dispatch (aofollow)
		rtsdisp) w_f=rmb_rtshadow.m; w_fn=rmb_rts_trace; w_line='rmb_rts_slot_done(cmd, slot, fno);'
			w_next='rmb_rt_stage_dispatched(&stage, asked);'; w_from=$w_next; w_to='rmb_rt_stage_dispatched(&stage, 0);' ;;
		aodisp) w_f=rmb_rtao.m; w_fn=rmb_rtao_trace; w_line='}];'
			w_next='rmb_rt_stage_dispatched(&stage, asked);'; w_from=$w_next; w_to='rmb_rt_stage_dispatched(&stage, 0);' ;;
		sundisp) w_f=rmb_rtsun.m; w_fn=rmb_rtsun_trace; w_line='rmb_rtsun_slot_take(cmd, fno, slot, timed, lo, w, h);'
			w_next='rmb_rt_stage_dispatched(&stage, asked);'; w_from=$w_next; w_to='rmb_rt_stage_dispatched(&stage, 0);' ;;
		watdisp) w_f=rmb_rtwater.m; w_fn=rmb_rtw_trace; w_line='if (!rs)'
			w_next='rmb_rt_stage_dispatched(&stage, asked);'; w_from=$w_next; w_to='rmb_rt_stage_dispatched(&stage, 0);' ;;
		# a pass drawn and its upsample not: the counts it raised zeroed before the dispatch (*undo, undofill), which
		# in the water appends to its list by one of them: there a zeroing that could not be leaves the frame to neither
		# (watundo, watneither)
		watundo) w_f=rmb_rtwater.m; w_line='return rmb_rt_stage_undo(cmd, counts, cofs, RMB_RTW_SLOT * sizeof(uint32_t)) ? 0 : -1;'
			w_to='return 0;' ;;
		watneither) w_f=rmb_rtwater.m
			w_line='if ((rs < 0) || (!rs && !(ws ? rmb_rtw_trace_ws : rmb_rtw_trace_ss)(cmd, fno, slot, timed, target, depth, normal,'
			w_to='if ((!rs && !(ws ? rmb_rtw_trace_ws : rmb_rtw_trace_ss)(cmd, fno, slot, timed, target, depth, normal,' ;;
		rtsundo) w_f=rmb_rtshadow.m
			w_line='rmb_rt_stage_undo(cmd, counts, (NSUInteger)slot * RMB_RTS_COUNTS * sizeof(uint32_t), RMB_RTS_COUNTS * sizeof(uint32_t));'
			w_to='' ;;
		sunundo) w_f=rmb_rtsun.m; w_line='rmb_rt_stage_undo(cmd, counts, (NSUInteger)slot * RMB_RTSUN_COUNTS * sizeof(uint32_t),'
			w_to='(void)(' ;;
		undofill) w_f=rmb_rt.m; w_line='[be fillBuffer:buf range:NSMakeRange(ofs, len) value:0];'; w_to='' ;;
		# the pass's own arguments: the scene at 2, 3 and the effect's two (passscene), and each effect's pipeline,
		# samples and that slot (the sun's: sunpipe, sunout1), and the upsample's end sample (rtsup, watup)
		passscene) w_f=rmb_rt.m
			w_line='if (!rmb_fmt_bind(re, s->pipe[i]) || !rmb_rt_bind_scene_fragment(re, fno, 2, 3, trans_at, trans_at + 1) ||'
			w_from='2, 3, trans_at, trans_at + 1'; w_to='3, 2, trans_at, trans_at + 1' ;;
		rtspass) w_f=rmb_rtshadow.m
			w_line='id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, 1, cmd, fno, t_out_lo, nil, samples, first,'
			w_from='t_out_lo, nil, samples, first,'; w_to='t_out_lo, nil, samples, first + 1,' ;;
		rtspassend) w_f=rmb_rtshadow.m; w_line='MTLCounterDontSample, 4);'; w_to='first + 1, 4);' ;;
		aopass) w_f=rmb_rtao.m
			w_line='id<MTLRenderCommandEncoder> re = rmb_rt_stage_pass(&stage, 2, cmd, fno, t_ao_lo, nil, nil, 0, 0, 7);'
			w_from='nil, nil, 0, 0, 7'; w_to='nil, nil, 0, 0, 4' ;;
		watpass) w_f=rmb_rtwater.m; w_line='lo ? t_wdist_lo : t_wdist, samples, sofs, lo ? MTLCounterDontSample : sofs + 1, 10);'
			w_from='lo ? MTLCounterDontSample : sofs + 1, 10'; w_to='sofs + 1, 10' ;;
		rtsup) w_f=rmb_rtshadow.m; w_line='ce = rmb_rt_stage_up(cmd, samples, first + 1);'; w_to='ce = rmb_rt_stage_up(cmd, samples, first);' ;;
		watup) w_f=rmb_rtwater.m; w_line='id<MTLComputeCommandEncoder> ce = rmb_rt_stage_up(cmd, samples, sofs + 1);'
			w_to='id<MTLComputeCommandEncoder> ce = rmb_rt_stage_up(cmd, samples, sofs);' ;;
		rtsclose|aoclose|sunclose|watclose) w_line='rmb_rt_stage_close(&stage);'; w_to=''
			case $wk in rts*) w_f=rmb_rtshadow.m ;; ao*) w_f=rmb_rtao.m ;; sun*) w_f=rmb_rtsun.m ;; *) w_f=rmb_rtwater.m ;; esac ;;
		rtsscene) w_f=rmb_rtshadow.m; w_fn=rmb_rts_trace_rs; w_line='if (!rmb_rt_stage_scene(&stage, fno))'; w_next='return 0;'
			w_from=$w_line; w_to='if (0)' ;;
		aoscene) w_f=rmb_rtao.m; w_line='if (asked && (view.div <= 1) && rmb_rt_stage_scene(&stage, fno))'; w_to='if (asked && (view.div <= 1))' ;;
		aofollow) w_f=rmb_rtao.m; w_fn=rmb_rtao_trace; w_line='if ((view.div <= 1) && (rmb_rts_ran() == RM_RTG_STAGE_COMPUTE))'
			w_next='asked = 0;'; w_from=$w_line; w_to='if (0)' ;;
		# the helper's (rmb_rt.m): what a binding asks is what rmb_rt_scene_ok says (bindok); a closed pass is its
		# own answer (setclosed) and a refused one is not made again (setlatch); YES leaves the request (setwant);
		# the last view's request and path are forgotten by set_stage (setran) and by the trace (beginwant,
		# beginran), so a frame that draws neither names none; only an asked pass is refused, after the dispatch
		# (disprefuse), and the dispatch is what ran (dispran); the latch holds (latch) until the pass closes
		# (unlatch); the two outputs in the fragments' order (out0, out1)
		bindok) w_f=rmb_rt.m; w_line='if (!enc || !rmb_rt_scene_ok(fno))'; w_to='if (!enc)' ;;
		setclosed) w_f=rmb_rt.m; w_fn=rmb_rt_stage_set; w_line='if (!open)'; w_next='return RM_RTG_STAGE_READY_CLOSED;'
			w_from=$w_next; w_to='return RM_RTG_STAGE_READY_NO;' ;;
		setlatch) w_f=rmb_rt.m; w_fn=rmb_rt_stage_set; w_line='if (s->refused || !rmb_rt_stage_make(s, mask))'
			w_next='return RM_RTG_STAGE_READY_NO;'; w_from=$w_line; w_to='if (!rmb_rt_stage_make(s, mask))' ;;
		setwant) w_f=rmb_rt.m; w_fn=rmb_rt_stage_set; w_line='s->want = 1;'; w_next='return RM_RTG_STAGE_READY_YES;'
			w_from=$w_line; w_to='s->want = 0;' ;;
		setran) w_f=rmb_rt.m; w_fn=rmb_rt_stage_set; w_line='s->want = 0;'; w_next='s->ran = RM_RTG_STAGE_NONE;'
			w_from=$w_next; w_to='' ;;
		beginwant) w_f=rmb_rt.m; w_fn=rmb_rt_stage_begin; w_line='s->want = 0;'; w_next='s->ran = RM_RTG_STAGE_NONE;'
			w_from=$w_line; w_to='' ;;
		beginran) w_f=rmb_rt.m; w_fn=rmb_rt_stage_begin; w_line='s->ran = RM_RTG_STAGE_NONE;'; w_next='return want;'
			w_from=$w_line; w_to='' ;;
		disprefuse) w_f=rmb_rt.m; w_fn=rmb_rt_stage_dispatched; w_line='if (asked)'
			w_next='rmb_rt_stage_refuse(s, "the pass could not be encoded", NULL);'; w_from=$w_line; w_to='if (1)' ;;
		dispran) w_f=rmb_rt.m; w_line='s->ran = RM_RTG_STAGE_COMPUTE;'; w_to='' ;;
		latch) w_f=rmb_rt.m; w_fn=rmb_rt_stage_refuse; w_line='rmb_rt_stage_close(s);'; w_next='s->refused = 1;'
			w_from=$w_next; w_to='' ;;
		unlatch) w_f=rmb_rt.m; w_line='s->refused = s->want = 0;'; w_to='s->want = 0;' ;;
		out0) w_f=rmb_rt.m; w_line='rp.colorAttachments[0].texture = out0;'; w_to='rp.colorAttachments[0].texture = out1;' ;;
		out1) w_f=rmb_rt.m; w_line='rp.colorAttachments[1].texture = out1;'; w_to='rp.colorAttachments[1].texture = out0;' ;;
		ringopen) w_f=rmb_encode.m; w_fn=rmb_ring_open; w_line='return frame_open && !frame_skipped && (frame_ring != nil);'
			w_to='return frame_open && (frame_ring != nil);' ;;
		ringhold) w_f=rmb_encode.m; w_fn=rmb_ring_hold
			w_line='return rmb_ring_open() && rm_ring_hold(&ring, &ring_held, n, RMB_RING_KEEP);'
			w_to='return rm_ring_hold(&ring, &ring_held, n, RMB_RING_KEEP);' ;;
		md5drawn) w_f=rm_mesh.c; w_fn=R_DrawAliasModel; w_line='if (ok && md5)'
			w_next='RM_MD5_Drawn(currentmodel);'; w_from='if (ok && md5)'; w_to='if (md5)' ;;
		md5map) w_f=rm_model.c; w_fn=RI_BeginRegistration; w_line='r_oldviewcluster = -1; /* force markleafs */'
			w_next='RM_MD5_Map(); /* the map'\''s own line on a frame ring without room (FIX362) */'; w_from='RM_MD5_Map();'; w_to='' ;;
		# FIX234, FIX245: a map's registration makes the scaler (fxmapload), and the lines
		# tests/metal/rm_fxmap_test.c's model of the first view stands for: RM_FX_Begin's sizes
		# (fxsizes; its mode run is a needle of dn_wiring_ok) and RI_RenderFrame's "below" state (fxbelow)
		fxmapload) w_f=rm_model.c; w_fn=RI_EndRegistration
			w_line='RM_FX_Reset(); /* nor for the MetalFX scaler'\''s history (TASK111) */'
			w_next='RM_FX_MapLoaded(); /* the scaler made now, behind the loading plaque, not in the first view (FIX234) */'
			w_from='RM_FX_MapLoaded();'; w_to='' ;;
		fxsizes) w_f=rm_fxscene.c; w_fn=RM_FX_Begin; w_line='if (!RM_FX_Sizes(out, run, &s))'; w_next='return 0;'
			w_from=$w_line; w_to='if (!RM_FX_Sizes(out, RM_FX_SPATIAL, &s))' ;;
		fxbelow) w_f=rm_main.c; w_fn=RI_RenderFrame; w_line='RM_PresBelow(fd);'
			w_next='RM_MD5_View(fd); /* before the scene and the raster ask what each entity is drawn from (TASK270) */'
			w_from=$w_line; w_to='' ;;
		# FIX519: each effect's frame traces by its _Will, which the load asks (fxrts, fxao, fxsun, fxwater, fxdir), over the
		# scene that RM_RT_MapLoaded says stands (fxscene); the back end keeps a scaler of the mode, sizes and format
		# asked for (fxkeep) and frees any other before it makes one (fxfree), so it never holds two, and says the mode
		# of the one it holds, by which the load decides (fxheld)
		fxrts) w_f=rm_rtshadowscene.c; w_fn=RM_RTS_Frame; w_line='if (RM_RTS_Will(fd) && scene_ready)'
			w_next='if (!rts_opened)'; w_from='RM_RTS_Will(fd)'; w_to='RM_RTS_Wanted()' ;;
		fxao) w_f=rm_rtaoscene.c; w_fn=RM_RTAO_Frame; w_line='if (RM_RTAO_Will(fd) && scene_ready)'
			w_next='if (!ao_opened)'; w_from='RM_RTAO_Will(fd)'; w_to='RM_RTAO_Wanted()' ;;
		fxsun) w_f=rm_rtsunscene.c; w_fn=RM_RTSun_Frame; w_line='if (RM_RTSun_Will(fd) && scene_ready)'
			w_next='if (!sun_opened)'; w_from='RM_RTSun_Will(fd)'; w_to='RM_RTSun_Wanted()' ;;
		fxwater) w_f=rm_rtwaterscene.c; w_fn=RM_RTW_Frame; w_line='if (RM_RTW_Will(fd) && scene_ready)'
			w_next='if (!rtw_opened)'; w_from='RM_RTW_Will(fd)'; w_to='RM_RTW_Wanted()' ;;
		fxdir) w_f=rm_rtdirscene.c; w_fn=RM_RTDir_Frame; w_line='if (RM_RTDir_Will(fd) && scene_ready)'
			w_next='if (!dir_opened && !dir_refused)'; w_from='RM_RTDir_Will(fd)'; w_to='RM_RTDir_Wanted()' ;;
		fxscene) w_f=rm_rtscene.c; w_fn=RM_RT_Frame
			w_line='if (!fd || (fd->rdflags & RDF_NOWORLDMODEL) || !RM_RT_MapLoaded())'; w_next='return;'
			w_from=' || !RM_RT_MapLoaded()'; w_to='' ;;
		fxkeep) w_f=rmb_metalfx.m
			w_line='if ((mode != fx_mode) || !rm_fx_same_size(s, &fx_size) || (f != fx_fmt))'; w_to='if (1)' ;;
		fxfree) w_f=rmb_metalfx.m; w_fn=rmb_fx_prepare
			w_line='const int was_refused = rm_fx_refused(&fx_refusal, mode, s);'; w_next='rmb_fx_free();'
			w_from=$w_line; w_to="$w_line if (was_refused)" ;;
		fxheld) w_f=rmb_metalfx.m; w_fn=rmb_fx_held; w_line='return fx_mode;'; w_to='return fx_mode != RM_FX_OFF;' ;;
		# FIX521: a frame is drawn while it has a command buffer (fxdrawing), which the scaler's end of a frame asks while
		# the frame is still open (fxendframe: after rmb_frame_end every frame would read as skipped)
		fxdrawing) w_f=rmb_encode.m; w_fn=rmb_frame_drawing
			w_line='return frame_open && !frame_skipped && (frame_cmd != nil);'; w_to='return frame_open;' ;;
		fxendframe) w_f=rm_main.c; w_fn=RI_EndFrame; w_line='RM_FX_EndFrame();'; w_next='rmb_frame_end();'
			w_from=$w_line; w_to='' ;;
		# FIX533: a view that shows the kept picture draws no scene (holdview); the kept one is dropped after a frame with
		# no view (holdend) and for another map (holdmap); each scene under a menu is kept (holdkeep); and the histories
		# start again when the decision says so (holdreset)
		holdview) w_f=rm_main.c; w_fn=RI_RenderFrame
			w_line='if (!(fd->rdflags & RDF_NOWORLDMODEL) && ((hold = R_HoldBegin(fd, fd->rdflags)) == RM_HOLD_SHOW))'; w_next='return;'; w_from=$w_line; w_to='if (0)' ;;
		holdend) w_f=rm_main.c; w_fn=RI_EndFrame; w_line='if (rm_hold_frame_end(&rm_hold))'
			w_next='rmb_keep_drop();'; w_from=$w_line; w_to='if (0)' ;;
		holdkeep) w_f=rm_main.c; w_fn=R_HoldEnd; w_line='rm_hold_place = rm_place;'
			w_next='rm_hold_drew(&rm_hold, rmb_keep_take(), RM_FX_Settles());'; w_from=$w_next
			w_to='rm_hold_drew(&rm_hold, 1, 0);' ;;
		holdmap) w_f=rm_model.c; w_fn=RI_BeginRegistration
			w_line='RM_MD5_Map(); /* the map'\''s own line on a frame ring without room (FIX362) */'
			w_next='rmb_keep_drop(); /* no view of the last level behind a menu (FIX533) */'; w_from='rmb_keep_drop();'; w_to='' ;;
		holdreset) w_f=rm_main.c; w_fn=R_HoldBegin; w_line='if (reset)'; w_next='RM_GB_Reset();'
			w_from=$w_line; w_to='if (0)' ;;
		# FIX519: and each says it is active wherever its pass is open, right after the block that ends with "}": the
		# mutant keeps the line and puts a test of the view before it
		fxrtsact) w_f=rm_rtshadowscene.c; w_fn=RM_RTS_Frame; w_next='rts_active = rts_opened;' ;;
		fxaoact) w_f=rm_rtaoscene.c; w_fn=RM_RTAO_Frame; w_next='ao_active = ao_opened;' ;;
		fxsunact) w_f=rm_rtsunscene.c; w_fn=RM_RTSun_Frame; w_next='sun_active = sun_opened;' ;;
		fxwateract) w_f=rm_rtwaterscene.c; w_fn=RM_RTW_Frame; w_next='rtw_active = rtw_opened;' ;;
		fxdiract) w_f=rm_rtdirscene.c; w_fn=RM_RTDir_Frame; w_next='dir_active = dir_opened;' ;;
	esac
	case $wk in fx*act) w_line='}'; w_from=$w_next; w_to="if (fd->num_dlights)\n$w_next" ;; esac
	[ -n "$w_from" ] || w_from=$w_line
	# a pin of a function has its mutant made in that function alone (FIX364)
	if [ -n "$w_fn" ]; then
		w_fc=$(fn_sub "$rm_dir/$w_f" "$w_fn" "$w_from" "$w_to" "${tmp:?}/wire/$w_f")
	else
		w_fc=1
		awk -v f="$w_from" -v t="$w_to" '{ i = index($0, f); if (i) $0 = substr($0, 1, i - 1) t substr($0, i + length(f)); print }' \
			"$rm_dir/$w_f" > "${tmp:?}/wire/$w_f"
	fi
	if [ "$w_fc" != 1 ]; then
		bad "$w_f: the wiring mutant ($wk)'s target is there $w_fc times, not once: $w_from"
		continue
	fi
	w_n=$(wire_count "$rm_dir/$w_f")
	if [ "$w_n" != 1 ]; then
		bad "$w_f: the stage's wiring line ($wk) is there $w_n times, not once: $w_line"
		continue
	fi
	wire_pins=$((wire_pins + 1))
	if cmp -s "$rm_dir/$w_f" "${tmp:?}/wire/$w_f"; then
		bad "the wiring mutant ($wk) changed nothing"
	elif [ "$(wire_count "${tmp:?}/wire/$w_f")" = 1 ]; then
		bad "the wiring pin passes the mutant ($wk)"
	else
		wire_mut=$((wire_mut + 1))
		# round 2: the refusal, for the record
		[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  wiring mutant %s: refused (%s)\n' "$wk" "$w_f"
	fi
	rm -f "${tmp:?}/wire/$w_f"
done
# Round 3 (review N1), a negative pin: the trace at the raster's end marks no slot done (the resolve's own
# command buffer does, rtsrsdone), so the body of rmb_rts_trace_rs holds rmb_rts_slot_done( 0 times. Its mutant
# puts the round-1 call back after the queries are given to the resolve, in that function alone.
wire_none() { # <file>: how many lines of rmb_rts_trace_rs call rmb_rts_slot_done(
	ao_fn_lines "$1" rmb_rts_trace_rs "${tmp:?}/wire-fn"
	grep -cF 'rmb_rts_slot_done(' "${tmp:?}/wire-fn" || true
}
wire_pins=$((wire_pins + 1))
w_n=$(wire_none "$rm_dir/rmb_rtshadow.m")
if [ "$w_n" != 0 ]; then
	bad "rmb_rtshadow.m: rmb_rts_trace_rs calls rmb_rts_slot_done( $w_n times, not 0 (rtstracenone): the resolve's buffer marks the slot done"
else
	awk '/^rmb_rts_trace_rs\(/ { b = 1 } { print } b && /^[[:space:]]+rs_traced = 1;$/ { print "\trmb_rts_slot_done(cmd, rs_slot, fno);"; b = 0 }' \
		"$rm_dir/rmb_rtshadow.m" > "${tmp:?}/wire/rmb_rtshadow.m"
	if cmp -s "$rm_dir/rmb_rtshadow.m" "${tmp:?}/wire/rmb_rtshadow.m"; then
		bad "the wiring mutant (rtstracenone) changed nothing"
	elif [ "$(wire_none "${tmp:?}/wire/rmb_rtshadow.m")" = 0 ]; then
		bad "the wiring pin passes the mutant (rtstracenone)"
	else
		wire_mut=$((wire_mut + 1))
		[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  wiring mutant rtstracenone: refused (rmb_rtshadow.m)\n'
	fi
	rm -f "${tmp:?}/wire/rmb_rtshadow.m"
fi
# FIX364 (the architecture audit): the pins above hold that each write of what ran is beside its draw; this one that
# there is no other: every write in each back end counted (the shadows' and the AO's two, the pass and the resolve; the
# sun's and the water's one). The mutant writes the render stage where the pass could not be bound.
ran_writes() { # <file>: the writes of the effect's stage.ran
	grep -cE 'stage\.ran[[:space:]]*=([^=]|$)' "$1" || true
}
for wk in rmb_rtshadow.m:2 rmb_rtao.m:2 rmb_rtsun.m:1 rmb_rtwater.m:1; do
	w_f=${wk%:*}
	w_n=$(ran_writes "$rm_dir/$w_f")
	if [ "$w_n" != "${wk#*:}" ]; then
		bad "$w_f: what ran is written $w_n times, not ${wk#*:}: only beside a draw of the render stage"
		continue
	fi
	wire_pins=$((wire_pins + 1))
	awk '{ print } a && $0 == "\t{" { print "\t\tstage.ran = RM_RTG_STAGE_RENDER;" } { a = ($0 == "\tif (!re)") }' \
		"$rm_dir/$w_f" > "${tmp:?}/wire/$w_f"
	if cmp -s "$rm_dir/$w_f" "${tmp:?}/wire/$w_f"; then
		bad "the wiring mutant (ranwrites, $w_f) changed nothing"
	elif [ "$(ran_writes "${tmp:?}/wire/$w_f")" = "${wk#*:}" ]; then
		bad "the wiring pin passes the mutant (ranwrites, $w_f)"
	else
		wire_mut=$((wire_mut + 1))
		[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  wiring mutant ranwrites: refused (%s)\n' "$w_f"
	fi
	rm -f "${tmp:?}/wire/$w_f"
done
# FIX364: r_rt_stage is registered, kept and read once in the whole renderer (rm_rtscene.c's RM_RT_StageAsked); the
# mutant is a second file with a registration of its own.
stage_reads() { # [file...]: the registrations, pointers and reads of r_rt_stage in the renderer's C and Objective-C and in the files
	cat "$rm_dir"/*.c "$rm_dir"/*.m "$@" | grep -cE 'Cvar_Get\("r_rt_stage"|cvar_t \*r_rt_stage;|\(r_rt_stage\)|r_rt_stage->'
}
wire_pins=$((wire_pins + 1))
printf '\tr_rt_stage = ri.Cvar_Get("r_rt_stage", "0", 0);\n' > "${tmp:?}/wire/second.c"
w_n=$(stage_reads)
if [ "$w_n" != 3 ]; then
	bad "r_rt_stage is registered, declared and read $w_n times in the renderer, not 3 (once each, rm_rtscene.c)"
elif [ "$(stage_reads "${tmp:?}/wire/second.c")" = 3 ]; then
	bad "the wiring pin passes the mutant (stageread)"
else
	wire_mut=$((wire_mut + 1))
	[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  wiring mutant stageread: refused\n'
fi
rm -f "${tmp:?}/wire/second.c"
# TASK25 slice 2 (review I2): the stage is the last word of the view. set_stage picks the pipelines by the divisor of the
# view set before it (FIX364: the shadows', of the size prepared), so it is called once, after the last set_view. Its mutant
# puts a set_view after it.
wire_last() { # <file> <function> <prefix>: 1 when the function calls <prefix>_set_stage( once and <prefix>_set_view( only before it
	ao_fn_lines "$1" "$2" "${tmp:?}/wire-fn"
	awk -v v="$3_set_view(" -v s="$3_set_stage(" 'index($0, v) { nv++; if (ns) late = 1 } index($0, s) { ns++ }
		END { print (nv && (ns == 1) && !late) ? 1 : 0 }' "${tmp:?}/wire-fn"
}
for wk in rm_rtshadowscene.c:RM_RTS_View:rmb_rts rm_rtaoscene.c:RM_RTAO_View:rmb_rtao \
	rm_rtwaterscene.c:RM_RTW_View:rmb_rtw rm_rtsunscene.c:RM_RTSun_View:rmb_rtsun; do
	w_f=${wk%%:*}; w_pre=${wk##*:}; w_fn=${wk#*:}; w_fn=${w_fn%:*}
	if [ "$(wire_last "$rm_dir/$w_f" "$w_fn" "$w_pre")" != 1 ]; then
		bad "$w_f: $w_fn does not call ${w_pre}_set_stage( once, after its last ${w_pre}_set_view("
		continue
	fi
	wire_pins=$((wire_pins + 1))
	awk -v fn="$w_fn" -v p="$w_pre" '$0 ~ "^" fn "\\(" { b = 1 } { print } b && index($0, p "_set_stage(") { print "\t" p "_set_view(&v);"; b = 0 }' \
		"$rm_dir/$w_f" > "${tmp:?}/wire/$w_f"
	if cmp -s "$rm_dir/$w_f" "${tmp:?}/wire/$w_f"; then
		bad "the wiring mutant (viewlast, $w_f) changed nothing"
	elif [ "$(wire_last "${tmp:?}/wire/$w_f" "$w_fn" "$w_pre")" = 1 ]; then
		bad "the wiring pin passes the mutant (viewlast, $w_f)"
	else
		wire_mut=$((wire_mut + 1))
		[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  wiring mutant viewlast: refused (%s)\n' "$w_f"
	fi
	rm -f "${tmp:?}/wire/$w_f"
done
[ "$wire_pins" -eq 145 ] && [ "$wire_mut" -eq 145 ] || bad "the stage's wiring: $wire_pins of 145 lines pinned, $wire_mut of 145 mutants refused"
seg 10.15 "; shadows', AO's, water's and sun's stage ${rst:-host test}, $rst_mutants mutants refused, $cm_files shader files and $cm_hdrs headers with no copy marker outside the $cm_known_n known and $cm_mut mutants refused, $hp_pins host/shader pins with $hp_mut mutants refused, $ct_pins count pins with $ct_mut mutants refused, $wire_pins wiring pins with $wire_mut mutants refused"
# FIX362: the Retro pass (TASK201). Its two routes draw the same bytes, so neither a frame nor a build shows an
# edit of one: the shaders' shared helpers with their calls, and the host's lines that choose the route, make and
# bind the scratch target, load the view and say what drew; and (TASK186) those that give the pass vid_gamma, the 2D
# layer the table that has it, and the two cvars their defaults. A row is key~file~function~lines~from~to: the lines,
# joined by " ^ " where they follow each other ("{" and blank lines skipped), are there once in the function, and the
# rows of one function do not go back there, so the quantizing pass is encoded before the one that reads it. The
# mutant, one a row (two rows may pin the same lines), puts to for from, which is once in the function, and the same test must refuse it; the
# last, swap, exchanges the two texture binds, which keeps every line.
cat > "${tmp:?}/rp-rows" << 'EOF'
route~rmb_encode.m~rmb_retro_pass_on~if (board == MTL_RETRO_NO_FILTER) ^ one = rmb_retro_pipe(RMB_RETRO_FETCH);~one = rmb_retro_pipe(RMB_RETRO_FETCH);~one = rmb_retro_pipe(RMB_RETRO_BOX);
filter~rmb_encode.m~rmb_retro_pass_on~if (board == MTL_RETRO_NO_FILTER) ^ one = rmb_retro_pipe(RMB_RETRO_FETCH);~if (board == MTL_RETRO_NO_FILTER)~if (board != MTL_RETRO_NO_FILTER)
two~rmb_encode.m~rmb_retro_pass_on~if (!one && (!(quant = rmb_retro_pipe(RMB_RETRO_QUANT)) || !(box = rmb_retro_pipe(RMB_RETRO_BOX))))~if (!one && (!(quant = rmb_retro_pipe(RMB_RETRO_QUANT)) || !(box = rmb_retro_pipe(RMB_RETRO_BOX))))~if ((!(quant = rmb_retro_pipe(RMB_RETRO_QUANT)) || !(box = rmb_retro_pipe(RMB_RETRO_BOX))))
made~rmb_encode.m~rmb_retro_pass_on~if (!one && (!*scratch || ((*scratch).width != tgt.width) || ((*scratch).height != tgt.height)~if (!one && (!*scratch || ((*scratch).width != tgt.width) || ((*scratch).height != tgt.height)~if (!one && (!*scratch
into~rmb_encode.m~rmb_retro_pass_on~if (!one) ^ rp = [MTLRenderPassDescriptor renderPassDescriptor]; ^ rp.colorAttachments[0].texture = *scratch; ^ rp.colorAttachments[0].loadAction = MTLLoadActionDontCare; ^ rp.colorAttachments[0].storeAction = MTLStoreActionStore;~rp.colorAttachments[0].texture = *scratch;~rp.colorAttachments[0].texture = tgt;
quant~rmb_encode.m~rmb_retro_pass_on~if (!rmb_fmt_bind(enc, quant))~if (!rmb_fmt_bind(enc, quant))~if (!rmb_fmt_bind(enc, box))
from~rmb_encode.m~rmb_retro_pass_on~[enc setFragmentTexture:tgt atIndex:0]; ^ [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3]; ^ [enc endEncoding];~[enc setFragmentTexture:tgt atIndex:0];~[enc setFragmentTexture:*scratch atIndex:0];
load~rmb_encode.m~rmb_retro_pass_on~rp = [MTLRenderPassDescriptor renderPassDescriptor]; ^ rp.colorAttachments[0].texture = tgt; ^ rp.colorAttachments[0].loadAction = MTLLoadActionLoad; ^ rp.colorAttachments[0].storeAction = MTLStoreActionStore;~rp.colorAttachments[0].loadAction = MTLLoadActionLoad;~rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
onto~rmb_encode.m~rmb_retro_pass_on~rp = [MTLRenderPassDescriptor renderPassDescriptor]; ^ rp.colorAttachments[0].texture = tgt; ^ rp.colorAttachments[0].loadAction = MTLLoadActionLoad; ^ rp.colorAttachments[0].storeAction = MTLStoreActionStore;~rp.colorAttachments[0].texture = tgt;~rp.colorAttachments[0].texture = *scratch;
pipe~rmb_encode.m~rmb_retro_pass_on~if (!rmb_fmt_bind(enc, one ? one : box))~if (!rmb_fmt_bind(enc, one ? one : box))~if (!rmb_fmt_bind(enc, one ? one : quant))
bind~rmb_encode.m~rmb_retro_pass_on~if (!one) ^ [enc setFragmentTexture:*scratch atIndex:0]; ^ } ^ [enc setFragmentBytes:&p length:sizeof(p) atIndex:0];~[enc setFragmentTexture:*scratch atIndex:0];~[enc setFragmentTexture:tgt atIndex:0];
args~rmb_encode.m~rmb_retro_pass_on~if (!one) ^ [enc setFragmentTexture:*scratch atIndex:0]; ^ } ^ [enc setFragmentBytes:&p length:sizeof(p) atIndex:0];~[enc setFragmentBytes:&p length:sizeof(p) atIndex:0];~(void)p;
once~rmb_encode.m~rmb_retro_pass_on~if (retro_said != (one ? 1 : 2))~if (retro_said != (one ? 1 : 2))~if (1)
said~rmb_encode.m~rmb_retro_pass_on~retro_said = one ? 1 : 2;~retro_said = one ? 1 : 2;~retro_said = 0;
line~rmb_encode.m~rmb_retro_pass_on~fprintf(stderr, "ref_metal: retro: drawn in %s\n", one ? "one pass, through framebuffer fetch" :~fprintf(stderr, "ref_metal: retro: drawn in %s\n", one ? "one pass, through framebuffer fetch" :~fprintf(stderr, "ref_metal: retro: drawn in %s\n", !one ? "one pass, through framebuffer fetch" :
tried~rmb_resource.m~rmb_retro_pipe~retro_tried[which] = 1;~retro_tried[which] = 1;~(void)0;
fail~rmb_resource.m~rmb_retro_pipe~(which == RMB_RETRO_FETCH) ? "takes two passes for one" : "is off", fs[which].UTF8String,~(which == RMB_RETRO_FETCH) ? "takes two passes for one" : "is off", fs[which].UTF8String,~"is off", fs[which].UTF8String,
bayer~rm_shaders.metal~rm_retro_quant~unsigned r = mtl_retro_bayer(at.x, at.y);~unsigned r = mtl_retro_bayer(at.x, at.y);~unsigned r = mtl_retro_bayer(at.y, at.x);
levels~rm_shaders.metal~rm_retro_quant~return uint3(mtl_retro_quant(c.r, 5u, r), mtl_retro_quant(c.g, 6u, r), mtl_retro_quant(c.b, 5u, r));~return uint3(mtl_retro_quant(c.r, 5u, r), mtl_retro_quant(c.g, 6u, r), mtl_retro_quant(c.b, 5u, r));~return uint3(mtl_retro_quant(c.r, 5u, r), mtl_retro_quant(c.g, 5u, r), mtl_retro_quant(c.b, 5u, r));
curve~rm_shaders.metal~rm_retro_out~v = pow(v, float3(expo));~v = pow(v, float3(expo));~v = v;
alpha~rm_shaders.metal~rm_retro_out~return float4(v, a);~return float4(v, a);~return float4(v, 1.0f);
fetch~rm_shaders.metal~rm_fragment_retro_fetch~return rm_retro_out(rm_retro_quant(dst, uint2(pos.xy)), dst.a, p.expo);~return rm_retro_out(rm_retro_quant(dst, uint2(pos.xy)), dst.a, p.expo);~return float4(float3(rm_retro_quant(dst, uint2(pos.xy))) / 255.0f, dst.a);
first~rm_shaders.metal~rm_fragment_retro_quant~return float4(float3(rm_retro_quant(s, at)) / 255.0f, s.a);~return float4(float3(rm_retro_quant(s, at)) / 255.0f, s.a);~return s;
taps~rm_shaders.metal~rm_fragment_retro_box~n[k] = rm_retro_bytes(qt.read(min(at + uint2(mtl_retro_tap_x(p.board, k), mtl_retro_tap_y(p.board, k)), hi)));~mtl_retro_tap_y(p.board, k)~0u
boards~rm_shaders.metal~rm_fragment_retro_box~q = uint3(mtl_retro_filter(p.board, 0, q.r, n[0].r, n[1].r, n[2].r), ^ mtl_retro_filter(p.board, 1, q.g, n[0].g, n[1].g, n[2].g), ^ mtl_retro_filter(p.board, 2, q.b, n[0].b, n[1].b, n[2].b));~mtl_retro_filter(p.board, 1, q.g~mtl_retro_filter(p.board, 0, q.g
second~rm_shaders.metal~rm_fragment_retro_box~return rm_retro_out(q, s.a, p.expo);~return rm_retro_out(q, s.a, p.expo);~return float4(float3(q) / 255.0f, s.a);
dfilter~rm_main.c~R_Register~r_retro_filter = ri.Cvar_Get("r_retro_filter", "1", CVAR_ARCHIVE);~"r_retro_filter", "1"~"r_retro_filter", "0"
dgamma~rm_main.c~R_Register~r_retro_gamma = ri.Cvar_Get("r_retro_gamma", "2", CVAR_ARCHIVE);~"r_retro_gamma", "2"~"r_retro_gamma", "0"
bright~rm_main.c~RI_BeginFrame~rmb_2d_bright_set(rm_2d_bright(r_2d_brightness->value, rm_2d_gamma));~rm_2d_gamma~rm_sw_gamma
slider~rm_main.c~R_RetroExpo~return mtl_retro_expo(((curve >= 0.0f) && (curve < (float)MTL_RETRO_CURVES)) ? (int)curve : 0, rm_2d_gamma);~rm_2d_gamma~rm_sw_gamma
scrap~rm_scrap.c~Scrap_Update~R_LightScaleTexture(tmp, RM_SCRAP_WIDTH, RM_SCRAP_HEIGHT, true, gammatable2d);~gammatable2d~gammatable
rawr~rm_draw.c~RI_SetPalette~rp[i * 4 + 0] = gammatable2d[palette[i * 3 + 0]];~rp[i * 4 + 0] = gammatable2d~rp[i * 4 + 0] = gammatable
rawg~rm_draw.c~RI_SetPalette~rp[i * 4 + 1] = gammatable2d[palette[i * 3 + 1]];~rp[i * 4 + 1] = gammatable2d~rp[i * 4 + 1] = gammatable
rawb~rm_draw.c~RI_SetPalette~rp[i * 4 + 2] = gammatable2d[palette[i * 3 + 2]];~rp[i * 4 + 2] = gammatable2d~rp[i * 4 + 2] = gammatable
EOF
rp_copy() { cp "$rm_dir/rmb_encode.m" "$rm_dir/rmb_resource.m" "$rm_dir/rm_shaders.metal" "$rm_dir/rm_main.c" "$rm_dir/rm_scrap.c" "$rm_dir/rm_draw.c" "${tmp:?}/rp/"; }
rp_ok() { # <dir>: 0 when every row holds over the files of <dir>; names the first that does not in rp_why
	rp_last= rp_at=0
	while IFS='~' read -r rp_k rp_f rp_fn rp_line _ _; do
		[ "$rp_fn" = "$rp_last" ] || rp_at=0
		rp_last=$rp_fn
		ao_fn_lines "$1/$rp_f" "$rp_fn" "${tmp:?}/rp-fn"
		rp_n=$(awk -v l="$rp_line" 'BEGIN { gsub(/\001/, "\\", l); m = split(l, w, / \^ /) }
			$0 != "{" && $0 != "" { a[++k] = $0 }
			END { for (i = 1; i + m - 1 <= k; i++) { for (j = 1; (j <= m) && (a[i + j - 1] == w[j]); j++); if (j > m) { n++; at = i } }
				print n + 0, at + 0 }' "${tmp:?}/rp-fn")
		rp_why="$rp_k: $rp_f, $rp_fn: there ${rp_n% *} times, not once, or before the line of the row above: $rp_line"
		[ "${rp_n% *}" = 1 ] && [ "${rp_n#* }" -ge "$rp_at" ] || return 1
		rp_at=${rp_n#* }
	done << EOF
$rp_esc
EOF
}
# awk -v reads a backslash as an escape: the rows carry \001 for it
rp_esc=$(tr '\\' '\001' < "${tmp:?}/rp-rows")
rp_groups=$(cut -d '~' -f 2-4 "${tmp:?}/rp-rows" | sort -u | wc -l | tr -d ' ')
rp_pins=$(wc -l < "${tmp:?}/rp-rows" | tr -d ' ') rp_mut=0
if ! rp_ok "$rm_dir"; then
	bad "the Retro pass's pin $rp_why"
elif [ "$mskip" != 1 ]; then
	mkdir "${tmp:?}/rp"
	while IFS='~' read -r rp_mk rp_mf rp_mfn _ rp_from rp_mto; do
		rp_copy
		rp_c=$(awk -v fn="$rp_mfn" -v f="$rp_from" -v t="$rp_mto" -v o="${tmp:?}/rp/$rp_mf" '
			BEGIN { gsub(/\001/, "\\", f); gsub(/\001/, "\\", t) }
			$0 ~ "^" fn "\\(" { b = 1 }
			b { i = index($0, f); if (i) { n++; $0 = substr($0, 1, i - 1) t substr($0, i + length(f)) } }
			{ print > o }
			b && /^}/ { b = 0 }
			END { print n + 0 }' "$rm_dir/$rp_mf")
		if [ "$rp_c" != 1 ]; then
			bad "the Retro mutant ($rp_mk)'s target is in $rp_mfn $rp_c times, not once"
		elif cmp -s "$rm_dir/$rp_mf" "${tmp:?}/rp/$rp_mf"; then
			bad "the Retro mutant ($rp_mk) changed nothing"
		elif rp_ok "${tmp:?}/rp"; then
			bad "the Retro pins pass the mutant ($rp_mk)"
		else
			rp_mut=$((rp_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  Retro mutant %s: refused (%s)\n' "$rp_mk" "${rp_why%%:*}"
		fi
	done << EOF
$rp_esc
EOF
	rp_copy
	awk '/^rmb_retro_pass_on\(/ { b = 1 } b && /^}/ { b = 0 }
		b && index($0, "[enc setFragmentTexture:") { n++; if (sub(/:tgt at/, ":*scratch at") || sub(/:\*scratch at/, ":tgt at")) m++ }
		{ print }' "$rm_dir/rmb_encode.m" > "${tmp:?}/rp/rmb_encode.m"
	if cmp -s "$rm_dir/rmb_encode.m" "${tmp:?}/rp/rmb_encode.m"; then
		bad "the Retro mutant (swap) changed nothing"
	elif rp_ok "${tmp:?}/rp"; then
		bad "the Retro pins pass the mutant (swap)"
	else
		rp_mut=$((rp_mut + 1))
		[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  Retro mutant swap: refused (%s)\n' "${rp_why%%:*}"
	fi
	[ "$rp_mut" -eq $((rp_pins + 1)) ] || bad "the Retro pins refused $rp_mut of their $((rp_pins + 1)) mutants"
fi
seg 10.16 "; $rp_groups Retro line groups in $rp_pins rows with $rp_mut mutants refused"

# TASK190 slice 3: the menu's copy of RT-primary's scaler rule (vidrules.c) against the renderer's (rm_rtgate.c,
# with rm_metalfx.c's view size and the row of common/rm_pres_table.h), one binary over both. pmbuild <rtgate dir> <vidrules.c> <out>. Mutants it must
# refuse: the renderer's row dropped; the renderer's, then the menu's, capability rule dropped; the renderer's,
# then the menu's, size rule dropped; the menu's debug-view rule dropped (round 2, N2)
pmbuild() {
	# shellcheck disable=SC2086 # flags and fxhost are word lists
	# (vidrules.c's control tables leave their trailing fields to zero, which -Wextra names)
	cco $flags $fxhost -Wno-missing-field-initializers -I"$rm_dir" -Isrc/client/menu -o "$3" tests/metal/rm_pres_menu_test.c "$1/rm_rtgate.c" \
		"$rm_dir/rm_rtfx.c" "$rm_dir/rm_metalfx.c" "$2" -lm
}
pm=""
pm_mutants=0
if ! pmbuild "$rm_dir" src/client/menu/vidrules.c "${tmp:?}/rm_pres_menu_test" > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_pres_menu_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_pres_menu_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_pres_menu_test.c failed: the menu and the renderer disagree on RT-primary's scaler"
else
	pm=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_pres_menu_test: //')
	case $pm in *", 0 failed") ;; *) bad "tests/metal/rm_pres_menu_test.c printed no result line"; pm="";; esac
fi
if [ -n "$pm" ]; then
	mkdir "${tmp:?}/pmm"
	if [ "$mskip" != 1 ]; then
	for pmm in row rcaps mcaps rsize msize mshow; do
		cp "$rm_dir/rm_rtgate.c" src/client/menu/vidrules.c "${tmp:?}/pmm/"
		case $pmm in
			# the row is in common/rm_pres_table.h (TASK237): a copy without it, included first in the renderer's file alone
			row) sed 's/{ "r_metalfx", 2\.0f },//' "$rm_dir/common/rm_pres_table.h" > "${tmp:?}/pmm/rows.h"
				if cmp -s "$rm_dir/common/rm_pres_table.h" "${tmp:?}/pmm/rows.h"; then
					cp "$rm_dir/rm_rtgate.c" "${tmp:?}/pmm/rm_rtgate.c"
				else
					{ printf '#include "%s"\n' "${tmp:?}/pmm/rows.h"; cat "$rm_dir/rm_rtgate.c"; } > "${tmp:?}/pmm/rm_rtgate.c"
				fi ;;
			# each keeps its parameter read, so -Werror's unused-parameter does not refuse it before the test runs
			rcaps) sed 's/(!temporal || show))/((void)temporal, show))/' "$rm_dir/rm_rtgate.c" > "${tmp:?}/pmm/rm_rtgate.c" ;;
			mcaps) sed 's/if (!(modemask \& VIDMFX_TEMPORAL))/if (!(modemask | VIDMFX_TEMPORAL))/' src/client/menu/vidrules.c \
				> "${tmp:?}/pmm/vidrules.c" ;;
			rsize) sed 's/\&\& !below)/\&\& ((void)below, 0))/' "$rm_dir/rm_rtgate.c" > "${tmp:?}/pmm/rm_rtgate.c" ;;
			msize) sed 's/else if (!rm_fx_full(scale))/else if (!rm_fx_full(scale) || 1)/' \
				src/client/menu/vidrules.c > "${tmp:?}/pmm/vidrules.c" ;;
			# TASK266: the view's test moved into VidRules_MetalFXDecided's call of MetalFXDecidedAsked
			mshow) sed 's/(e >= 0) \&\& VidRules_RTEffective(e, renderer, available, presentation, 1.0f), why);/(e >= 0) \&\& 0 \&\& VidRules_RTEffective(e, renderer, available, presentation, 1.0f), why);/' \
				src/client/menu/vidrules.c > "${tmp:?}/pmm/vidrules.c" ;;
		esac
		if cmp -s "$rm_dir/rm_rtgate.c" "${tmp:?}/pmm/rm_rtgate.c" && cmp -s src/client/menu/vidrules.c "${tmp:?}/pmm/vidrules.c"; then
			bad "the menu-parity mutant ($pmm) changed nothing"
		elif ! pmbuild "${tmp:?}/pmm" "${tmp:?}/pmm/vidrules.c" "${tmp:?}/pmm/t" > "${tmp:?}/pmm.out" 2>&1; then
			cat "${tmp:?}/pmm.out"
			bad "the menu-parity mutant ($pmm) does not compile"
		elif "${tmp:?}/pmm/t" > "${tmp:?}/pmm.out" 2>&1; then
			bad "tests/metal/rm_pres_menu_test.c passes the menu-parity mutant ($pmm)"
		else
			pm_mutants=$((pm_mutants + 1))
		fi
	done
	fi
	[ "$mskip" = 1 ] || [ "$pm_mutants" = 6 ] || bad "tests/metal/rm_pres_menu_test.c refuses $pm_mutants of its 6 mutants"
fi
seg 10.2 "; menu and renderer scaler rule ${pm:-host test}, $pm_mutants parity mutants refused"

# TASK237: the presentation overlay as the menu shows it (vidrules.c) against the one the renderer runs
# (rm_rtgate.c), one binary over both. The two read one table, common/rm_pres_table.h, each compiled into its
# own module, so the test holds the rest of each side's rule in step: the cvar each menu row names, which modes
# run where, the enums. ppbuild <rtgate dir> <vidrules.c> <test.c> <out>; the test finds its headers as
# "header/..." through -I, so a scratch copy of it builds too. Mutants it must refuse, each on one side only: a
# changed copy of a header included first in one file (its guard keeps the tree's copy out of that file alone),
# for a row added to RT-primary's table in the renderer's file, the same row in the menu's file, RM_PRES_RETRO
# changed in the renderer's, VIDPRES_RETRO changed in the menu header the test reads; and the ray-tracing rule
# of a mode dropped from the renderer's rm_pres_decide, then from the menu's PresInForce.
# TASK241: the rules that grey the tuning rows, the scaler and the sliders, and the status text, read the table too.
# Three tuning rows added to RT-primary's table (pptune) in the renderer's file alone (trow), then in the menu's alone
# (mtrow), are refused. With those rows, and the sun and the scaler off under Enhanced (ppedit), in both files the test
# must pass (follow): the menu follows the table with no change of its own. Over the same edited table the menu's rules
# by hand, each of which passes with the tree's, are refused: a tuning rule that does not look for the row's own cvar
# (mown), a scaler rule that does not look for its row (mscaler), Retro's and Ray traced's sliders (mslider) and
# Enhanced's switches in the status text (mstatus) as they were before. With the tree's table: the tuning rule without
# the effect's switch (meffect), without the accumulation's four (maccum), without the scale's scaler (mscale)
# TASK385: a preset that turns off what the presentation Enhanced had on (mpreset) is refused; over the edited table,
# where Enhanced decides the scaler too, which a preset writes itself, the test gets an argument and leaves presets out
ppbuild() {
	# shellcheck disable=SC2086 # flags and fxhost are word lists
	cco $flags $fxhost -Wno-missing-field-initializers -I"$rm_dir" -Isrc/client/menu -o "$4" "$3" "$1/rm_rtgate.c" \
		"$rm_dir/rm_rtfx.c" "$2" -lm
}
pp=""
pp_mutants=0
pp_follow=0
pptab=$rm_dir/common/rm_pres_table.h
pptune='s/{ "r_rt_direct", 1\.0f },/{ "r_rt_direct", 1.0f }, { "r_rt_flatlight", 0.5f }, { "r_rt_temporal", 0.5f }, { "r_metalfx_scale", 0.5f },/'
ppedit='s/{ "r_rt_sun", 1\.0f },/{ "r_rt_sun", 0.0f }, { "r_metalfx", 0.0f },/'
if ! ppbuild "$rm_dir" src/client/menu/vidrules.c tests/metal/rm_pres_parity_test.c "${tmp:?}/rm_pres_parity_test" \
	> "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_pres_parity_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_pres_parity_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_pres_parity_test.c failed: the menu and the renderer disagree on a presentation's overlay"
else
	pp=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_pres_parity_test: //')
	case $pp in *", 0 failed") ;; *) bad "tests/metal/rm_pres_parity_test.c printed no result line"; pp="";; esac
fi
if [ -n "$pp" ]; then
	mkdir "${tmp:?}/ppm"
	if [ "$mskip" != 1 ]; then
	for ppm in rrow mrow renum menum rneed mneed trow mtrow follow mown mscaler meffect maccum mscale mslider mlight mpreset; do
		cp "$rm_dir/rm_rtgate.c" src/client/menu/vidrules.c tests/metal/rm_pres_parity_test.c "${tmp:?}/ppm/"
		# hdr: the header whose changed copy (ppm/hdr.h) is included first in each file of into; both empty for a source
		# mutant. rule: the change of a menu rule, which must change the file
		hdr=""
		into=""
		rule=""
		ppa=""
		case $ppm in
			follow | mown | mscaler | mslider | mlight) hdr=$pptab
				ppa=edited
				into="rm_rtgate.c vidrules.c"
				sed "$pptune;$ppedit" "$hdr" > "${tmp:?}/ppm/hdr.h" ;;
		esac
		case $ppm in
			trow | mtrow) hdr=$pptab
				into=rm_rtgate.c
				[ "$ppm" = mtrow ] && into=vidrules.c
				sed "$pptune" "$hdr" > "${tmp:?}/ppm/hdr.h" ;;
			mown) rule='s/if (PresRow(c->cvar, renderer, available, presentation, NULL))/if (0)/' ;;
			mscaler) rule='s/else if (PresRow("r_metalfx", renderer, available, presentation, &row))/else if ((row = 0.0f, 0))/' ;;
			mslider) rule='s/(c && PresReadsOff(c->effect, renderer, available, presentation))/(c \&\& (c->effect >= 0) \&\& !on \&\& (RTRetroInForce(renderer, presentation) || RTPrimaryInForce(renderer, available, presentation)))/' ;;
			mlight) rule='/^VidRules_Light(/,/^}/s/VidRules_RTEffective(i, renderer, available, presentation, sw\[i\])/(sw[i] != 0.0f)/' ;;
			meffect) rule='s/^	return PresReadsOff(c->effect, renderer, available, presentation);/	return 0;/' ;;
			maccum) rule='s/off = off && PresReadsOff(k, renderer, available, presentation);/off = 0;/' ;;
			mscale) rule='s/return ScalerAlways(renderer, available, presentation) == 0;/return 0;/' ;;
			mpreset) rule='s/(pres == VIDPRES_ENHANCED) ? modes\[v != 0\.0f\] : NULL/(pres == VIDPRES_ENHANCED) ? modes[v == 0.0f] : NULL/' ;;
			rrow | mrow) hdr=$pptab
				sed 's/{ "r_rt_direct", 1\.0f },/{ "r_rt_direct", 1.0f }, { "r_rt_gunshadow", 0.0f },/' "$hdr" > "${tmp:?}/ppm/hdr.h"
				into=rm_rtgate.c
				[ "$ppm" = mrow ] && into=vidrules.c ;;
			renum) hdr=$pptab
				into=rm_rtgate.c
				sed 's/^#define RM_PRES_RETRO 2$/#define RM_PRES_RETRO 5/' "$hdr" > "${tmp:?}/ppm/hdr.h" ;;
			menum) hdr=src/client/menu/header/vidrules.h
				into=rm_pres_parity_test.c
				sed 's/^#define VIDPRES_RETRO 2$/#define VIDPRES_RETRO 5/' "$hdr" > "${tmp:?}/ppm/hdr.h" ;;
			rneed) sed 's/else if (rm_pres_needs_rt((int)requested) \&\& (path == RM_RTG_NONE))/else if (0 \&\& (path == RM_RTG_NONE))/' \
				"$rm_dir/rm_rtgate.c" > "${tmp:?}/ppm/rm_rtgate.c" ;;
			mneed) sed 's/(available || !rm_pres_needs_rt(pres))/(available || ((void)pres, 1))/' src/client/menu/vidrules.c \
				> "${tmp:?}/ppm/vidrules.c" ;;
		esac
		if [ -n "$rule" ]; then
			sed "$rule" src/client/menu/vidrules.c > "${tmp:?}/ppm/vidrules.c"
			! cmp -s src/client/menu/vidrules.c "${tmp:?}/ppm/vidrules.c" || bad "the overlay-parity mutant ($ppm) changed no rule"
		fi
		for ppf in $into; do
			{ printf '#include "%s"\n' "${tmp:?}/ppm/hdr.h"; cat "${tmp:?}/ppm/$ppf"; } > "${tmp:?}/ppm/into.c"
			mv "${tmp:?}/ppm/into.c" "${tmp:?}/ppm/$ppf"
		done
		if [ -n "$hdr" ] && cmp -s "$hdr" "${tmp:?}/ppm/hdr.h"; then
			bad "the overlay-parity mutant ($ppm) changed nothing"
		elif [ -z "$hdr" ] && cmp -s "$rm_dir/rm_rtgate.c" "${tmp:?}/ppm/rm_rtgate.c" &&
			cmp -s src/client/menu/vidrules.c "${tmp:?}/ppm/vidrules.c"; then
			bad "the overlay-parity mutant ($ppm) changed nothing"
		elif ! ppbuild "${tmp:?}/ppm" "${tmp:?}/ppm/vidrules.c" "${tmp:?}/ppm/rm_pres_parity_test.c" "${tmp:?}/ppm/t" \
			> "${tmp:?}/ppm.out" 2>&1; then
			cat "${tmp:?}/ppm.out"
			bad "the overlay-parity mutant ($ppm) does not compile"
		elif [ "$ppm" = follow ]; then
			if "${tmp:?}/ppm/t" ${ppa:+"$ppa"} > "${tmp:?}/ppm.out" 2>&1; then
				pp_follow=1
			else
				cat "${tmp:?}/ppm.out"
				bad "the menu's rules do not follow a changed row of $pptab"
			fi
		elif "${tmp:?}/ppm/t" ${ppa:+"$ppa"} > "${tmp:?}/ppm.out" 2>&1; then
			bad "tests/metal/rm_pres_parity_test.c passes the overlay-parity mutant ($ppm)"
		else
			pp_mutants=$((pp_mutants + 1))
		fi
		rm -f "${tmp:?}/ppm/hdr.h"
	done
	fi
	[ "$mskip" = 1 ] || [ "$pp_mutants" = 16 ] || bad "tests/metal/rm_pres_parity_test.c refuses $pp_mutants of its 16 mutants"
	[ "$mskip" = 1 ] || [ "$pp_follow" = 1 ] || bad "tests/metal/rm_pres_parity_test.c did not pass with an edited table in both files"
fi
seg 10.25 "; menu and renderer presentation overlay ${pp:-host test}, $pp_mutants one-sided mutants refused, $pp_follow edited table followed"

# TASK260: the value readers the menu mirrors (vidrules.c) against the renderer's (rm_metalfx.c, rm_rtwater.c,
# rm_rtao.c, rm_pure.c, rm_rt.c), one binary, a sweep that includes values that are not finite. rrpbuild
# <vidrules.c> <rm_rtwater.c> <rm_rt.c> <out> [<rm_metalfx.c>]: the test over those copies; then one-sided mutants, each a reader
# changed on one side only, which the test must fail: the menu's water hits and the renderer's without their
# finite test, the menu's accumulation rule without the denoised scaler, the menu's and the renderer's wanted
# test without its finite test, and (FIX247) the renderer's scaler reader, common/rm_fx_reader.h, without its finite test.
# FIX270: the menu's AO switch (VidRules_AOOn) reading the user's value (maoraw) or skipping the A/B step (maoab), and
# the text pins that hold the test's effect_ao to RM_Effect and the menu's AO lists to VidRules_AOOn (aopin below)
# TASK266: rm_rtsun.c, rm_rtdir.c (and rm_rttemporal.c, which rm_rtsun.c's stats line takes) for the views' readers;
# the menu's development views without the effect wanted (mviewwant), the direct light's view under every mode
# (mviewdirect), the switches without the A/B step (mviewab), and the text pins of the views (viewpin below)
rrpbuild() {
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -Wno-missing-field-initializers '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -Isrc/client/menu -Isrc/client \
		-o "$4" tests/metal/rm_reader_parity_test.c src/client/perfdisplay.c "$1" "${5:-$rm_dir/rm_metalfx.c}" "$2" "$rm_dir/rm_rtao.c" \
		"$rm_dir/rm_rtshadow.c" "$3" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
		"$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rttemporal.c" src/common/shared/shared.c -lm
}
rrp=""
rrp_mutants=0
if ! rrpbuild src/client/menu/vidrules.c "$rm_dir/rm_rtwater.c" "$rm_dir/rm_rt.c" "${tmp:?}/rm_reader_parity_test" \
	> "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_reader_parity_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_reader_parity_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_reader_parity_test.c failed: the menu and the renderer read a cvar value differently"
else
	rrp=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_reader_parity_test: //')
	case $rrp in *", 0 failed") ;; *) bad "tests/metal/rm_reader_parity_test.c printed no result line"; rrp="";; esac
fi
if [ -n "$rrp" ]; then
	mkdir "${tmp:?}/rrm"
	if [ "$mskip" != 1 ]; then
	for rrm in mhits rhits maccum mwanted rwanted rscaler meffective mgun maoraw maoab mviewwant mviewdirect mviewab; do
		rm -rf "${tmp:?}/rrm/common"
		cp src/client/menu/vidrules.c "$rm_dir/rm_rtwater.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_metalfx.c" "${tmp:?}/rrm/"
		case $rrm in
			mhits) sed '/^VidRules_WaterHitsIndex(/,/^}/s/return isfinite(value) \&\& (value >= 1.0f);/return (value >= 1.0f);/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			rhits) sed '/^rm_rtw_hits(/,/^}/s/return isfinite(v) \&\& (v >= 1);/return (v >= 1);/' "$rm_dir/rm_rtwater.c" \
				> "${tmp:?}/rrm/rm_rtwater.c" ;;
			maccum) sed 's/((dn == 0) || ((dn == 2) \&\& (modemask \& VIDMFX_DENOISED)));/((dn != 1) || (modemask \& 0));/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			meffective) sed '/^VidRules_RTEffective(/,/^}/s#return (i < VIDTUNE_ACCUM_ROWS) ? VidRules_RTEffectWanted(user, 1) : (user != 0.0f);#return user != 0.0f;#' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			# the menu's gun shadow row given the finite test (round 1's rule), which the renderer's raw read does not have
			mgun) sed '/^VidRules_RTEffective(/,/^}/s#return (i < VIDTUNE_ACCUM_ROWS) ? VidRules_RTEffectWanted(user, 1) : (user != 0.0f);#return VidRules_RTEffectWanted(user, 1);#' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			# FIX270: the menu's AO reads the user's value again, the menu before FIX270 (the sweep's B side and
			# presentation rows over a user's 1 fail it, rm_reader_parity_test.c's FIX270 block)
			maoraw) sed '/^VidRules_AOOn(/,/^}/s/on = rm_ao_read(v);/on = rm_ao_read(user);/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			# FIX270: the menu's AO without RM_Effect's A/B step ("x|r_rt_ao=0;" over a user's 1 fails it, same block)
			maoab) sed '/^VidRules_AOOn(/,/^}/s/if (ab_spec \&\& ab_spec\[0\] \&\& rm_ab_lookup(/if (0 \&\& ab_spec \&\& ab_spec[0] \&\& rm_ab_lookup(/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			# TASK266: the menu counts a view by its cvar alone, whether or not its effect is wanted (the menu before
			# TASK266: "r_rt_ao 0, r_rt_ao_show 1, Stock" fails it, rm_reader_parity_test.c's TASK266 block)
			mviewwant) sed '/^VidRules_ViewAsked(/,/^}/s/return VidRules_RTEffectWanted(EffectValue(/return 1 || VidRules_RTEffectWanted(EffectValue(/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			# TASK266: the direct light's view counted under every mode ("r_rt_direct_show 1 under Stock" fails it)
			mviewdirect) sed '/^VidRules_ViewAsked(/,/^}/s/if (((view == VIDRT_VIEW_DIRECT) \&\& !RTPrimaryInForce(/if ((0 \&\& (view == VIDRT_VIEW_DIRECT) \&\& !RTPrimaryInForce(/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			# TASK266: the switches without RM_Effect's A/B step ("A/B 0 over the user's shadows 1" fails it)
			mviewab) sed '/^EffectValue(/,/^}/s/if (ab_spec \&\& ab_spec\[0\] \&\& rm_ab_lookup(/if (0 \&\& ab_spec \&\& ab_spec[0] \&\& rm_ab_lookup(/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			mwanted) sed '/^VidRules_RTEffectWanted(/,/^}/s/if (!available || !isfinite(v))/if (!available)/' \
				src/client/menu/vidrules.c > "${tmp:?}/rrm/vidrules.c" ;;
			rwanted) sed '/^rm_rt_wanted(/,/^}/s/if (!device_raytracing || !isfinite(stats))/if (!device_raytracing)/' \
				"$rm_dir/rm_rt.c" > "${tmp:?}/rrm/rm_rt.c" ;;
			# the renderer's scaler reader changed in a copy beside a copy of rm_metalfx.c (which includes it first);
			# the menu keeps the real one
			rscaler)
				mkdir "${tmp:?}/rrm/common"
				sed 's/if (!isfinite(v) || (v < 1.0f))/if (v < 1.0f)/' "$rm_dir/common/rm_fx_reader.h" \
					> "${tmp:?}/rrm/common/rm_fx_reader.h" ;;
		esac
		if cmp -s src/client/menu/vidrules.c "${tmp:?}/rrm/vidrules.c" && cmp -s "$rm_dir/rm_rtwater.c" "${tmp:?}/rrm/rm_rtwater.c" &&
			cmp -s "$rm_dir/rm_rt.c" "${tmp:?}/rrm/rm_rt.c" &&
			{ [ ! -f "${tmp:?}/rrm/common/rm_fx_reader.h" ] || cmp -s "$rm_dir/common/rm_fx_reader.h" "${tmp:?}/rrm/common/rm_fx_reader.h"; }; then
			bad "the reader-parity mutant ($rrm) changed nothing"
		elif ! rrpbuild "${tmp:?}/rrm/vidrules.c" "${tmp:?}/rrm/rm_rtwater.c" "${tmp:?}/rrm/rm_rt.c" "${tmp:?}/rrm/t" \
			"${tmp:?}/rrm/rm_metalfx.c" \
			> "${tmp:?}/rrm.out" 2>&1; then
			cat "${tmp:?}/rrm.out"
			bad "the reader-parity mutant ($rrm) does not compile"
		elif "${tmp:?}/rrm/t" > "${tmp:?}/rrm.out" 2>&1; then
			bad "tests/metal/rm_reader_parity_test.c passes the reader-parity mutant ($rrm)"
		else
			rrp_mutants=$((rrp_mutants + 1))
		fi
	done
	fi
	# the renderer's side of the gun shadow row is the line of rm_rtscene.c the test holds by this grep: a mutant that
	# sends it through rm_rt_wanted (a finite test) moves the reader the sweep compares row 4 with, and is refused
	gunread='rm_rtm_gunshadow(RM_Effect(r_rt_gunshadow) != 0,'
	grep -qF "$gunread" "$rm_dir/rm_rtscene.c" || bad "$rm_dir/rm_rtscene.c no longer reads the gun shadow raw: update the row 4 check of rm_reader_parity_test.c"
	sed 's/rm_rtm_gunshadow(RM_Effect(r_rt_gunshadow) != 0,/rm_rtm_gunshadow(rm_rt_wanted(RM_Effect(r_rt_gunshadow), 1),/' \
		"$rm_dir/rm_rtscene.c" > "${tmp:?}/rrm/rm_rtscene.c"
	if cmp -s "$rm_dir/rm_rtscene.c" "${tmp:?}/rrm/rm_rtscene.c"; then
		bad "the reader-parity mutant (rgun) changed nothing"
	elif grep -qF "$gunread" "${tmp:?}/rrm/rm_rtscene.c"; then
		bad "the gun shadow's reader pin passes the mutant (rgun)"
	else
		rrp_mutants=$((rrp_mutants + 1))
	fi
	# FIX270: the test's effect_ao is RM_Effect's path for r_rt_ao (this binary links neither rm_main.c nor
	# rm_rtgate.c), and the menu greys the AO lists by VidRules_AOOn; these lines hold both. aopin <videomenu.c>
	# <rm_main.c> <rm_rtgate.c> <rm_rtaoscene.c> prints one line per pin that fails. Mutants, each refused: the menu
	# reads the raw cvar again (mmenuraw), RM_Effect without its A/B step (reffectab).
	aopin() {
		grep -qF 'const int ao_on = VidRules_AOOn(s_built_renderer,' "$1" || echo "videomenu.c no longer greys the AO lists by VidRules_AOOn"
		! grep -qF 'rm_ao_read(' "$1" || echo "videomenu.c reads r_rt_ao through rm_ao_read alone, past RM_Effect's overlays"
		awk '/^RM_Effect\(/ { b = 1 } b { print } b && /^}/ { exit }' "$2" > "${tmp:?}/rrm/effect.body"
		grep -qF 'if (r_rt_ab && r_rt_ab->string[0] && rm_ab_value(r_rt_ab->string, cv->name, b, sizeof(b)))' "${tmp:?}/rrm/effect.body" &&
			grep -qF 'user = (float)strtod(b, NULL);' "${tmp:?}/rrm/effect.body" ||
			echo "RM_Effect (rm_main.c) no longer takes the B side of r_rt_ab as effect_ao of rm_reader_parity_test.c does"
		grep -qF 'return rm_pres_value(rm_presentation, cv->name, user);' "${tmp:?}/rrm/effect.body" ||
			echo "RM_Effect (rm_main.c) no longer ends in rm_pres_value as effect_ao of rm_reader_parity_test.c does"
		! grep -qF '"r_rt_ao"' "${tmp:?}/rrm/effect.body" || echo "RM_Effect (rm_main.c) has a case of its own for r_rt_ao, which effect_ao lacks"
		awk '/^rm_pres_value\(/ { b = 1 } b { print } b && /^}/ { exit }' "$3" | grep -qF 'return rm_pres_row(mode, name, &v) ? v : user;' ||
			echo "rm_pres_value (rm_rtgate.c) is no longer the mode's row, else the value, as effect_ao has it"
		awk '/^rm_ab_value\(/ { b = 1 } b { print } b && /^}/ { exit }' "$3" | grep -qF 'return rm_ab_lookup(spec, name, out, len);' ||
			echo "rm_ab_value (rm_rtgate.c) is no longer common/rm_ab_value.h's rm_ab_lookup, which effect_ao and the menu read"
		grep -qF 'rm_rtao_on(RM_Effect(r_rt_ao), ao_device, r_fullbright->value)' "$4" ||
			echo "rm_rtaoscene.c no longer decides the AO by rm_rtao_on(RM_Effect(r_rt_ao), ...), the renderer side of the FIX270 sweep"
	}
	aop=$(aopin src/client/menu/videomenu.c "$rm_dir/rm_main.c" "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtaoscene.c")
	if [ -n "$aop" ]; then
		printf '%s\n' "$aop"
		bad "the FIX270 AO pins fail: rm_reader_parity_test.c's AO sweep no longer holds the menu to the renderer"
	else
		sed 's/const int ao_on = VidRules_AOOn(s_built_renderer,/const int ao_on = rm_ao_read(Cvar_VariableValue("r_rt_ao")); (void)(s_built_renderer,/' \
			src/client/menu/videomenu.c > "${tmp:?}/rrm/videomenu.c"
		sed '/^RM_Effect(/,/^}/s/if (r_rt_ab \&\& r_rt_ab->string\[0\] \&\& rm_ab_value(r_rt_ab->string, cv->name, b, sizeof(b)))/if (0)/' \
			"$rm_dir/rm_main.c" > "${tmp:?}/rrm/rm_main.c"
		for aom in mmenuraw reffectab; do
			case $aom in
				mmenuraw) aom_v=${tmp:?}/rrm/videomenu.c aom_m=$rm_dir/rm_main.c ;;
				*) aom_v=src/client/menu/videomenu.c aom_m=${tmp:?}/rrm/rm_main.c ;;
			esac
			if cmp -s src/client/menu/videomenu.c "$aom_v" && cmp -s "$rm_dir/rm_main.c" "$aom_m"; then
				bad "the FIX270 AO pin mutant ($aom) changed nothing"
			elif [ -z "$(aopin "$aom_v" "$aom_m" "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtaoscene.c")" ]; then
				bad "the FIX270 AO pins pass the mutant ($aom)"
			else
				rrp_mutants=$((rrp_mutants + 1))
			fi
		done
	fi
	# TASK266: the test's renderer_view_asked and renderer_wanted copy each effect's _ShowAsked and _Wanted, the
	# effect table's rows and RM_Effect's denoised scaler (none of which this binary links); these lines hold them.
	# viewpin <dir> reads the scene files from <dir> and prints one line per pin that fails. Mutants, each refused:
	# the AO's view asked without its effect wanted (rshowasked), the direct light's wanted under every mode (rdirmode), the sky's publication (FIX416) left out of SkyOk (skypub) or not asked at the world frame (skyframe).
	viewpin() {
		for p in \
			'rm_rtshadowscene.c|return RM_RTS_Wanted() && r_rt_shadows_show && rm_rts_show(r_rt_shadows_show->value);' \
			'rm_rtshadowscene.c|return r_rt_shadows && rm_rt_wanted(RM_Effect(r_rt_shadows), rts_device);' \
			'rm_rtsunscene.c|return RM_RTSun_Wanted() && r_rt_sun_show && rm_rtsun_show(r_rt_sun_show->value);' \
			'rm_rtsunscene.c|return r_rt_sun && rm_rt_wanted(RM_Effect(r_rt_sun), sun_device) &&' \
			'rm_rtsunscene.c|rm_rtsun_wanted(RM_Effect(r_rt_sun), sun_device, RM_RTSun_SkyOk());' \
			'rm_rtsunscene.c|	RM_RTSun_PublishSky(sun_sky_ok);' \
			'rm_rtsunscene.c|		RM_RTSun_PublishSky(1);' \
			'rm_rtsunscene.c|		(void)RM_RTSun_SkyOk();' \
			'rm_rtaoscene.c|return RM_RTAO_Wanted() && r_rt_ao_show && rm_rtao_show(r_rt_ao_show->value);' \
			'rm_rtaoscene.c|return r_rt_ao && rm_rt_wanted(RM_Effect(r_rt_ao), ao_device);' \
			'rm_rtwaterscene.c|return RM_RTW_Wanted() && r_rt_water_show && rm_rtw_show(r_rt_water_show->value);' \
			'rm_rtwaterscene.c|return r_rt_water && rm_rt_wanted(RM_Effect(r_rt_water), rtw_device);' \
			'rm_rtdirscene.c|return RM_RTDir_Wanted() && r_rt_direct_show && rm_rtdir_show(r_rt_direct_show->value);' \
			'rm_rtdirscene.c|return r_rt_direct && (RM_PresentationMode() == RM_PRES_RTPRIMARY) &&' \
			'rm_rtdirscene.c|rm_rt_wanted(RM_Effect(r_rt_direct), dir_device);' \
			'rm_main.c|return rm_dn_metalfx(RM_FX_Denoiser(), rm_rtfx_wanted() && !rm_rtfx_show_asked(),'; do
			grep -qF "${p#*|}" "$1/${p%%|*}" || echo "${p%%|*} no longer has: ${p#*|}"
		done
		# the effect table's views: exactly the five the menu lists, and the models' and the air's rows, which ask for none
		vp_rows=$(grep -o 'FX(RM_[A-Za-z]*_ShowAsked)' "$1/rm_rtfx.c" | LC_ALL=C sort | tr '\n' ' ')
		[ "$vp_rows" = "FX(RM_RTAO_ShowAsked) FX(RM_RTAir_ShowAsked) FX(RM_RTDir_ShowAsked) FX(RM_RTModel_ShowAsked) FX(RM_RTS_ShowAsked) FX(RM_RTSun_ShowAsked) FX(RM_RTW_ShowAsked) " ] ||
			echo "rm_rtfx.c's effect table has the views $vp_rows, not the five rm_reader_parity_test.c copies, the models' and the air's"
		for f in RM_RTModel_ShowAsked RM_RTModel_Wanted; do
			[ "$(awk -v f="$f" '$0 == f "(void)" { b = 1; next } b && /return/ { print; exit }' "$1/rm_rtmodelscene.c")" = '	return 0;' ] ||
				echo "rm_rtmodelscene.c's $f no longer returns 0: the menu counts no view or effect of the models"
		done
	}
	vpp=$(viewpin "$rm_dir")
	if [ -n "$vpp" ]; then
		printf '%s\n' "$vpp"
		bad "the TASK266 view pins fail: rm_reader_parity_test.c's views no longer copy the renderer's"
	else
		for vpm in rshowasked rdirmode skypub skyframe; do
			rm -rf "${tmp:?}/vpm"
			mkdir "${tmp:?}/vpm"
			cp "$rm_dir/rm_rtshadowscene.c" "$rm_dir/rm_rtsunscene.c" "$rm_dir/rm_rtaoscene.c" "$rm_dir/rm_rtwaterscene.c" \
				"$rm_dir/rm_rtdirscene.c" "$rm_dir/rm_main.c" "$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtmodelscene.c" "${tmp:?}/vpm/"
			case $vpm in
				rshowasked) sed 's/return RM_RTAO_Wanted() \&\& r_rt_ao_show \&\& rm_rtao_show(/return r_rt_ao_show \&\& rm_rtao_show(/' \
					"$rm_dir/rm_rtaoscene.c" > "${tmp:?}/vpm/rm_rtaoscene.c" ;;
				rdirmode) sed 's/return r_rt_direct \&\& (RM_PresentationMode() == RM_PRES_RTPRIMARY) \&\&/return r_rt_direct \&\&/' \
					"$rm_dir/rm_rtdirscene.c" > "${tmp:?}/vpm/rm_rtdirscene.c" ;;
				skypub) sed '/^	RM_RTSun_PublishSky(sun_sky_ok);$/d' \
					"$rm_dir/rm_rtsunscene.c" > "${tmp:?}/vpm/rm_rtsunscene.c" ;;
				skyframe) sed '/^		(void)RM_RTSun_SkyOk();$/d' \
					"$rm_dir/rm_rtsunscene.c" > "${tmp:?}/vpm/rm_rtsunscene.c" ;;
			esac
			if cmp -s "$rm_dir/rm_rtaoscene.c" "${tmp:?}/vpm/rm_rtaoscene.c" && cmp -s "$rm_dir/rm_rtdirscene.c" "${tmp:?}/vpm/rm_rtdirscene.c" &&
				cmp -s "$rm_dir/rm_rtsunscene.c" "${tmp:?}/vpm/rm_rtsunscene.c"; then
				bad "the TASK266 view pin mutant ($vpm) changed nothing"
			elif [ -z "$(viewpin "${tmp:?}/vpm")" ]; then
				bad "the TASK266 view pins pass the mutant ($vpm)"
			else
				rrp_mutants=$((rrp_mutants + 1))
			fi
		done
	fi
	[ "$mskip" = 1 ] || [ "$rrp_mutants" = 20 ] || bad "tests/metal/rm_reader_parity_test.c refuses $rrp_mutants of its 20 mutants"
fi
seg 10.26 "; menu and renderer value readers ${rrp:-host test}, $rrp_mutants one-sided mutants refused"

# FIX293: the touch overlay (src/client/input/touch.c) and ref_metal (rm_pure.c) share one safe-area rule
# (common/rm_safe_area.h): one binary links both real files, and every zone corner the overlay draws must land at
# the frame position of the window pixel the renderer shows there, over windows, densities, safe rectangles and
# frame sizes that include a frame that is not the safe rectangle
rsap=""
# rsap_build <touch.c> <extra cc flags> <out>: the parity binary over the given touch.c (TASK309: the mutants swap it)
rsap_build() {
	# shellcheck disable=SC2086 # flags and $2 are word lists
	cco $flags -Wno-missing-field-initializers $2 '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" \
		-o "$3" tests/metal/rm_safe_area_parity_test.c "$1" \
		"$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm \
		> "${tmp:?}/cc.out" 2>&1
}
if ! rsap_build src/client/input/touch.c "" "${tmp:?}/rm_safe_area_parity_test"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_safe_area_parity_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_safe_area_parity_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_safe_area_parity_test.c failed: the touch overlay and the renderer place the frame differently"
else
	rsap=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_safe_area_parity_test: //')
	case $rsap in *", 0 failed") ;; *) bad "tests/metal/rm_safe_area_parity_test.c printed no result line"; rsap="";; esac
fi
# TASK309 (AR-11): the parity test must fail two scratch touch.c, never the file in the tree: the rule before FIX293
# (Touch_ToViddef scales a frame that is not the safe rectangle) pasted in, and the header's rounding off by one in
# the overlay's copy of rm_safe_area.h alone
mkdir "${tmp:?}/rsapm"
if [ "$mskip" != 1 ] && [ -n "$rsap" ]; then
	rsap_mut=0
	for rsapk in prefix93 offbyone; do
		case $rsapk in
			prefix93)
				# the current definition renamed away, the one of the commit before FIX293 (fdbe30c66) appended
				sed 's/^Touch_ToViddef(/Touch_ToViddef_current(/' src/client/input/touch.c > "${tmp:?}/rsapm/touch.c"
				cat >> "${tmp:?}/rsapm/touch.c" <<'RSAPOLD'

static int
EdgePx(float v, float density, int side)
{
	const float px = v * density;

	if (!(px > 0.0f))
	{
		return 0;
	}

	if (!(px < (float)side))
	{
		return side;
	}

	return (int)(px + 0.5f);
}

touch_rect_t
Touch_ToViddef(touch_rect_t r, touch_rect_t safe, float density, int pw, int ph, int vw, int vh)
{
	float sx, sy, ox = 0.0f, oy = 0.0f;
	int left, top, right, bottom;

	if (!(density > 0.0f) || pw <= 0 || ph <= 0 || vw <= 0 || vh <= 0)
	{
		return Rect(0, 0, 0, 0);
	}

	left = EdgePx(safe.x, density, pw);
	top = EdgePx(safe.y, density, ph);
	right = pw - EdgePx(safe.x + safe.w, density, pw);
	bottom = ph - EdgePx(safe.y + safe.h, density, ph);

	if (vw == pw - left - right && vh == ph - top - bottom)
	{
		sx = sy = density;
		ox = (float)left;
		oy = (float)top;
	}
	else
	{
		sx = density * (float)vw / (float)pw;
		sy = density * (float)vh / (float)ph;
	}

	return Rect(r.x * sx - ox, r.y * sy - oy, r.w * sx, r.h * sy);
}
RSAPOLD
				;;
			offbyone)
				# the overlay's copy of the header rounds a pixel too far; the renderer's is untouched
				sed 's|"../refresh/metal/common/rm_safe_area.h"|"rm_safe_area_mut.h"|' src/client/input/touch.c > "${tmp:?}/rsapm/touch.c"
				sed 's/return (int)(px + 0.5f);/return (int)(px + 1.5f);/' "$rm_dir/common/rm_safe_area.h" > "${tmp:?}/rsapm/rm_safe_area_mut.h"
				if cmp -s "$rm_dir/common/rm_safe_area.h" "${tmp:?}/rsapm/rm_safe_area_mut.h"; then
					bad "the safe-area parity mutant ($rsapk) changed nothing"
				fi
				;;
		esac
		if cmp -s src/client/input/touch.c "${tmp:?}/rsapm/touch.c"; then
			bad "the safe-area parity mutant ($rsapk) changed nothing"
		elif ! rsap_build "${tmp:?}/rsapm/touch.c" "-I${tmp:?}/rsapm -Isrc/client/input" "${tmp:?}/rsapm/bin"; then
			cat "${tmp:?}/cc.out"
			bad "the safe-area parity mutant ($rsapk) does not compile"
		elif UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rsapm/bin" > "${tmp:?}/rsapm/out" 2>&1; then
			bad "the safe-area parity test passes the mutant ($rsapk)"
		else
			rsap_mut=$((rsap_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  safe-area parity mutant %s: refused\n' "$rsapk"
		fi
	done
	[ "$rsap_mut" -eq 2 ] || bad "the safe-area parity test refused $rsap_mut of its 2 mutants"
fi
seg 10.265 "; touch overlay and renderer safe area ${rsap:-host test}${rsap:+, ${rsap_mut:-0} mutants refused}"

# TASK352: on iPhone and iPad the world goes on into the insets and the 2D layer stays in the safe rectangle:
# tests/metal/rm_full_view_test.c holds the frame, the rectangles, the projections and the culling planes, and
# fails against a mutant of rm_pure.c for the sign of each inset in the projection and of two in the rectangles
fview="" fv_mutants=0
fvbuild() { # <rm_pure.c> <exe>
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -o "$2" tests/metal/rm_full_view_test.c "$1" \
		"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1
}
if ! fvbuild "$rm_dir/rm_pure.c" "${tmp:?}/rm_full_view_test"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_full_view_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_full_view_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_full_view_test.c failed: the view is not gone on into the insets in place"
else
	fview=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_full_view_test: //')
	case $fview in *", 0 failed") ;; *) bad "tests/metal/rm_full_view_test.c printed no result line"; fview="";; esac
	if [ "$mskip" != 1 ]; then
	for fvm in left right top bottom place-x place-y; do
		case $fvm in
			left) fve='s/(double)(ext->left - ext->right)/(double)(-ext->left - ext->right)/' ;;
			right) fve='s/(double)(ext->left - ext->right)/(double)(ext->left + ext->right)/' ;;
			top) fve='s/(double)(ext->bottom - ext->top)/(double)(ext->bottom + ext->top)/' ;;
			bottom) fve='s/(double)(ext->bottom - ext->top)/(double)(-ext->bottom - ext->top)/' ;;
			place-x) fve='s/x + place->left - ext\.left/x - place->left + ext.left/' ;;
			place-y) fve='s/- h - place->bottom - ext\.top/- h + place->bottom - ext.top/' ;;
		esac
		mkdir -p "${tmp:?}/fvm"
		sed "$fve" "$rm_dir/rm_pure.c" > "${tmp:?}/fvm/rm_pure.c"
		if cmp -s "$rm_dir/rm_pure.c" "${tmp:?}/fvm/rm_pure.c"; then
			bad "the full-view mutant ($fvm) changed nothing"
		elif ! fvbuild "${tmp:?}/fvm/rm_pure.c" "${tmp:?}/fvm/t"; then
			cat "${tmp:?}/cc.out"
			bad "the full-view mutant ($fvm) does not compile, so it tests nothing"
		elif "${tmp:?}/fvm/t" > "${tmp:?}/out" 2>&1 || ! grep -q '^rm_full_view_test: .* failed$' "${tmp:?}/out"; then
			bad "tests/metal/rm_full_view_test.c does not refuse the full-view mutant ($fvm)"
		else
			fv_mutants=$((fv_mutants + 1))
		fi
	done
	fi
	[ "$mskip" = 1 ] || [ "$fv_mutants" = 6 ] || bad "tests/metal/rm_full_view_test.c refuses $fv_mutants of its 6 mutants"
fi
seg 10.266 "; the view gone on into the insets ${fview:-host test}, $fv_mutants mutants refused"

# FIX247: no mirrored reader is left out of the parity test. Every VidRules_* function of vidrules.c that mirrors a
# renderer reader carries a "/* mirror: <rm_fn> */" line above its return type, and the test must name both; every
# VidRules_* function that takes a float and has no tag must be on the exempt list below, with its reason.
# The static helpers (PresDecides, RTRetroInForce, DebugViewEffect) are outside the check by design: it reads only
# VidRules_* definitions. The test must call the pair on one line (one CHECK), not just name both.
# mirrorcheck <vidrules.c> <test.c> prints one line per violation
mirror_exempt() {
	case $1 in
		VidRules_ScaleIndex) echo "the scale presets are the menu's own list; the renderer reads r_metalfx_scale as the raw float" ;;
		VidRules_ModeMask) echo "r_metalfx_modes is written by the renderer (rm_fxscene.c); the menu only reads it back" ;;
		VidRules_PresentationIndex) echo "the presentation modes are held by rm_pres_parity_test.c (segment 10.25)" ;;
		VidRules_RTOverridden | VidRules_RTRow | VidRules_TuneOverridden | VidRules_MetalFXOverridden | VidRules_Light | VidRules_DecidedText)
			echo "the presentation float only picks a mode, whose overlay rm_pres_parity_test.c (segment 10.25) holds; the switch values they read go through the tagged RTEffective" ;;
		VidRules_MetalFXDecided)
			echo "a copy of rm_pres_fx (rm_rtgate.c) over the presentation and r_metalfx_scale, held by rm_pres_menu_test.c (segment 10.2)" ;;
		VidRules_EffectsWanted | VidRules_ViewAsked)
			echo "TASK266: copies of rm_rtfx_wanted and an effect's _ShowAsked, which read cvars and link the scenes; built of the tagged RTWantedAB, RTEffectWanted and ShowRead, and held against the renderer's readers by rm_reader_parity_test.c's TASK266 block (segment 10.26)" ;;
		VidRules_EffectsOffByAB) echo "TASK266: a reason line only, VidRules_EffectsWanted with and without the B side; no renderer reader of its own" ;;
		VidRules_GfxTime | VidRules_GfxFit) echo "TASK374: the float is the speed of a GPU, from the menu's own table by r_gpu; no cvar of the renderer's" ;;
		PerfDisplay_Values) echo "writes cl_showfps and metal_hud; what the renderer reads back is the tagged PerfIndex's rm_hud_mode" ;;
		VidRules_Hdr) echo "a display rule over the HDR items; its PEAK branch tests hdr != 1.0f itself, the same rule as the tagged HdrInForce" ;;
		*) return 1 ;;
	esac
}
mirrorlist() { # <vidrules.c>: "T <function> <reader>" a tagged one, "U <function>" one with a float and no tag, "O <reader>" a tag on none
	awk '
		/^\/\* mirror: [a-z0-9_]+ \*\/$/ { tag = $3; next }
		/^}/ { if (tag != "") { print "O " tag }; tag = "" }
		/^(VidRules|PerfDisplay)_[A-Za-z0-9_]*\(/ {
			name = $0; sub(/\(.*/, "", name); sig = $0
			while (sig !~ /\)/) { if ((getline l) <= 0) { break }; sig = sig l }
			if (tag != "") { print "T " name " " tag } else if (sig ~ /float/) { print "U " name }
			tag = ""
		}' "$1"
}
mirrorcheck() {
	mirrorlist "$1" | while read -r kind a b; do
		case $kind in
			T) grep -q "$a(" "$2" || echo "$a has a mirror tag and no parity check in $2"
				grep -q "$b(" "$2" || echo "$a: the renderer reader $b is not called in $2"
				grep -q "CHECK(.*\($b(.*$a(\|$a(.*$b(\)" "$2" || echo "$a: $a and $b are not compared in one CHECK( on one line of $2" ;;
			U) mirror_exempt "$a" > /dev/null || echo "$a takes a float and has neither a mirror tag nor an exemption" ;;
			O) echo "the tag mirror: $a precedes no VidRules_ or PerfDisplay_ definition" ;;
		esac
	done
}
# FIX419: the tagged functions and the exempt ones are exactly mir_cap, but for those whose whole body is one call of a
# common/ reader (return rm_...(...);, the only rm_* functions the menu can call): they copy nothing. So a copy that
# becomes a call lowers the number. It is raised for a function that mirrors no reader alone, by one, with the reason in
# the runbook of the card that adds it. mirrorcap <vidrules.c>: one line when the count is another. Mutants: a tagged copy
# more (grown), a tag gone (gone). Control: a tagged function more that only calls a reader (call)
mir_cap=29 # 12 tagged and 17 exempt
mirrorcap() {
	mc_calls=$(awk -F'(' '/^[A-Z][A-Za-z]*_/ { f = $1 } /^{/ { n = 0 } /^\t[^\/ ]/ { n += (/^\treturn rm_[a-z_]+\([^()]*\);$/ ? 1 : 2) } /^}/ { if (n == 1) print f; f = "" }' "$1")
	mc_n=$(mirrorlist "$1" | while read -r kind a b; do
		if [ "$kind" = T ] || { [ "$kind" = U ] && mirror_exempt "$a" > /dev/null; }; then echo "$a"; fi
	done | grep -cvxF -e "$mc_calls") || :
	[ "$mc_n" = "$mir_cap" ] || echo "mirror: $mc_n tagged and exempt functions that are more than a call of a common/ reader, not mir_cap's $mir_cap: call the renderer's rule in a common/ header instead of a copy and lower mir_cap with each copy that goes; a function that mirrors no reader raises it by one, with the reason in its card's runbook"
}
cat src/client/menu/vidrules.c src/client/perfdisplay.c > "${tmp:?}/mirsrc.c"
mc=$(mirrorcap "${tmp:?}/mirsrc.c")
[ -z "$mc" ] || { printf '%s\n' "$mc"; bad "the menu's copies of renderer rules are not mir_cap (the line above)"; }
for mm in "grown $((mir_cap + 1))" "gone $((mir_cap - 1))" "call $mir_cap"; do
	case $mm in
		call*) { cat "${tmp:?}/mirsrc.c"; printf '\n/* mirror: rm_dn_of */\nint\nVidRules_Fresh(float value)\n{\n\t/* no copy */\n\treturn rm_dn_read(value);\n}\n'; } ;;
		grown*) { cat "${tmp:?}/mirsrc.c"; printf '\n/* mirror: rm_dn_of */\nint\nVidRules_Fresh(float value)\n{\n\treturn value > 0.0f;\n}\n'; } ;;
		*) sed '/^\/\* mirror: rm_rtw_hits \*\/$/d' "${tmp:?}/mirsrc.c" ;;
	esac > "${tmp:?}/mircap.c"
	case "${mm% *}: $(mirrorcap "${tmp:?}/mircap.c")" in
		"call: " | "g"*": mirror: ${mm#* } tagged and exempt functions that "*) ;;
		*) bad "the mirror count passes a mutant or refuses its control (${mm% *})" ;;
	esac
done
mir=$(mirrorcheck "${tmp:?}/mirsrc.c" tests/metal/rm_reader_parity_test.c)
mir_mutants=0
if [ -n "$mir" ]; then
	printf '%s\n' "$mir"
	bad "vidrules.c mirrors a renderer reader that tests/metal/rm_reader_parity_test.c does not hold in step"
else
	mkdir "${tmp:?}/mir"
	if [ "$mskip" != 1 ]; then
	for mm in notag newfn noparity noreader retag selfcmp; do
		cp src/client/menu/vidrules.c tests/metal/rm_reader_parity_test.c "${tmp:?}/mir/"
		case $mm in
			notag) sed '/^\/\* mirror: rm_fx_mode_of \*\/$/d' src/client/menu/vidrules.c > "${tmp:?}/mir/vidrules.c" ;;
			newfn) { cat src/client/menu/vidrules.c; printf '\nint\nVidRules_Fresh(float value)\n{\n\treturn value > 0.0f;\n}\n'; } \
				> "${tmp:?}/mir/vidrules.c" ;;
			noparity) grep -v 'VidRules_ScalerIndex' tests/metal/rm_reader_parity_test.c > "${tmp:?}/mir/rm_reader_parity_test.c" ;;
			noreader) grep -v 'rm_fx_mode_of' tests/metal/rm_reader_parity_test.c > "${tmp:?}/mir/rm_reader_parity_test.c" ;;
			# the scaler's tag names another renderer reader that the test does call, but never beside it
			retag) sed 's/^\/\* mirror: rm_fx_mode_of \*\/$/\/* mirror: rm_dn_of *\//' src/client/menu/vidrules.c > "${tmp:?}/mir/vidrules.c" ;;
			# the scaler's comparison rewritten to compare the renderer reader with itself: the names still pair on the
			# format-argument line below it, which is not a CHECK(
			selfcmp) sed 's/CHECK(rm_fx_mode_of(v) == VidRules_ScalerIndex(v),/CHECK(rm_fx_mode_of(v) == rm_fx_mode_of(v),/' \
				tests/metal/rm_reader_parity_test.c > "${tmp:?}/mir/rm_reader_parity_test.c" ;;
		esac
		if cmp -s src/client/menu/vidrules.c "${tmp:?}/mir/vidrules.c" && cmp -s tests/metal/rm_reader_parity_test.c "${tmp:?}/mir/rm_reader_parity_test.c"; then
			bad "the mirror-tag mutant ($mm) changed nothing"
		elif [ -z "$(mirrorcheck "${tmp:?}/mir/vidrules.c" "${tmp:?}/mir/rm_reader_parity_test.c")" ]; then
			bad "the mirror-tag check passes the mutant ($mm)"
		else
			mir_mutants=$((mir_mutants + 1))
		fi
	done
	fi
	[ "$mskip" = 1 ] || [ "$mir_mutants" = 6 ] || bad "the mirror-tag check refuses $mir_mutants of its 6 mutants"
fi
seg 10.27 "; every mirrored reader has a parity check, $mir_mutants mutants refused, $mir_cap copies in the menu (mir_cap)"

# TASK273 (architecture review AR-43): a second copy of a renderer rule, found by its structure and not by its
# spelling. TASK262's marker check (cm_known) passes an unmarked copy, and FIX247's mirror check reads only the
# VidRules_* functions that take a float. Both checks below are one Python 3 program from the system, run with -I
# (rs.py, written to the scratch directory), with no package and no build.
#
# (1) Repeated shader code. The sources are every .metal file under src/client/refresh/metal/, each header one
# includes, its includes followed, and every common/*.h (so a header no shader reaches yet is read). Comments and
# preprocessor lines are dropped, and each function body is cut into statements (after a ";", "{" or "}" outside
# brackets; a lone "}" joins the statement after it). A body of 4 or more statements is hashed whole, and every run
# of 8 consecutive statements of any body is hashed, so a block copied into a larger function is found too. Before
# hashing, every local name (a parameter or a variable: not a call, a member after "." or "->", a type, a keyword,
# an upper-case constant or a name the sources declare at file scope) becomes $0, $1, ... in the order it first
# appears, so a copy with renamed locals hashes the same. A hash met in two places is a pair "<file>:<function> =
# <file>:<function>" when each parameter it uses also has the same place in both signatures, so f(a, b) is no copy
# of the same text with a and b swapped; two texts under parameter lists that differ but for the names (their
# types, or a parameter added) are compared by no place, since a block copied into another function finds its
# names elsewhere. Every pair must be on dup_known with its reason, and every listed pair must still be found;
# the list holds exactly dup_cap lines, lowered with each line struck off and never raised, as cm_cap, and a key
# is listed once (as menu_exempt's). What it misses: a copy with one statement changed in every run of 8 (a body
# below 4 statements is not hashed whole), a copy whose calls or constants differ, a function inside a struct,
# a copy that writes a struct's member where the other writes a local, and a second copy between a pair already on the list. The runbook (docs/runbook/TASK273.md) lists the rest.
# Mutants, each refused by its own line alone: rm_rts_px_term's body under a new name in rm_rtshadow_rs.metal
# (copy), the same with every local and parameter renamed (renamed), rm_rtao_px's body with a statement before it
# (run: only its runs match), a listed pair's body changed (gone), a copy with its pair added to the list (grown),
# the copy under a head with a parameter added in front (addparam), the copy in a header no shader includes
# (header), the run after lights[k.i[j]] in rm_rtdir_direct under a new name (rtdirrun) and a pair listed twice
# (dupkey), the copy under a struct return type (structret) and an enum one (enumret), a 3-statement helper of a
# struct return type before the copy (swallow: a head is a function's by its shape, a "(" before its "{", whatever
# its return type, so the helper takes no part of the next function), and an #include out of the metal directory of
# a header that holds the copy (include: such an include is refused and not followed). Controls, which must pass: a
# function and its copy with two parameters of one type swapped in the signature, 4 statements (swapped, the body's
# hash) and 10 (swaprun, the runs' too), and a struct's definition before the copy, which is still refused by the
# copy's own line (structdef).
#
# (2) Menu reads of renderer cvars. Under src/client/menu/, comments dropped: every Cvar_VariableValue and
# Cvar_VariableString and Cvar_AfterLoan, every Cvar_Get and Cvar_FindVar whose result's value or string is taken (->value,
# (*...).value, [0].value), each of an "r_..." name or of a name that is not a literal (counted as "(by-name)": the
# tables' rows), and the value or string, in the same forms, of a cvar_t * the same file sets from Cvar_Get or
# Cvar_FindVar("r_..."), a struct's member too. A call of a function of VALUEOF, which takes a cvar's name and
# returns its value (HeldValue, FIX510), counts as a read of that cvar.
# A read that is the whole argument of its cvar's own reader of common/rm_*_reader.h (rm_fx_read of r_metalfx,
# rm_dn_read of r_rt_denoiser) is the renderer's reader and passes;
# a rule over values in those headers (rm_fx_full, None in READERS) is no cvar's reader, so a read in it is counted.
# Every other read is counted per cvar and file and must match menu_exempt's count, which gives its reason: a new
# read is refused, and so is a count left above the reads. The runbook lists what it misses. Mutants, each refused
# by its own line alone: a new cvar read (newcvar), one more read of an exempt cvar (again), Cvar_Get(...)->value
# (getval), the same of a name that is not a literal (getname), Cvar_FindVar(...)->value (findval),
# (*Cvar_Get(...)).value (derefget), Cvar_Get(...)[0].value (indexget), a cached cvar_t's ->value (cached), its
# (*p).value (deref), a member's ->value (member), a by-name read (byname), another cvar through rm_fx_read
# (wrongreader), a cvar through a rule over values (rulereader), a read through a function of VALUEOF of a new cvar
# (valueof) and of a name that is not a literal (valueofname), a read removed (stale), refused as a count left
# above, and a cvar and file listed twice (dupkey).
# Controls, which must pass: a read through rm_fx_read (reader), and another file's own variable of a cached name
# (otherfile).
cat > "${tmp:?}/rs.py" <<'PYEOF'
import hashlib, os, re, sys

RUN = 8         # statements in a hashed run
BODY_MIN = 4    # statements a function body needs to be hashed whole

KEEP = set('''
auto bool break case char const constant constexpr continue default device do double else enum extern false float
for goto half if inline int long return short signed sizeof static struct switch thread threadgroup true typedef
uint uchar ushort unsigned void volatile while kernel fragment vertex using namespace template typename metal
raytracing access sampler texture2d texture3d texture2d_array texturecube depth2d nullptr this size_t
intersector triangle_data instancing ray intersection_result
'''.split())
BUILTIN = re.compile(r'^(u?(char|short|int|long)|half|float|double|bool|packed_[a-z0-9]+|simd_[a-z0-9]+)[0-9]?(x[0-9])?$')
CONST = re.compile(r'^[A-Z_][A-Z0-9_]*$')
TOK = re.compile(r'''
	(?P<id>[A-Za-z_][A-Za-z0-9_]*)
	| (?P<num>(?:[0-9]|\.[0-9])(?:[eEpP][+-]|[0-9A-Za-z_.])*)
	| (?P<str>"(?:[^"\\\n]|\\.)*"|'(?:[^'\\\n]|\\.)*')
	| (?P<op>::|->|<<=|>>=|\+\+|--|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|[^\sA-Za-z0-9_])
''', re.X)


def read(path):
	with open(path, encoding='utf-8', errors='replace') as fh:
		return fh.read()


def strip(text, cpp):
	"""comments blanked (newlines kept), literals kept; with cpp, preprocessor lines blanked too.
	Returns (code, the names #define gives)."""
	out, i, n = [], 0, len(text)
	while i < n:
		c = text[i]
		if text.startswith('//', i):
			j = text.find('\n', i)
			i = n if j < 0 else j
		elif text.startswith('/*', i):
			j = text.find('*/', i + 2)
			j = n if j < 0 else j + 2
			out.append(re.sub(r'[^\n]', ' ', text[i:j]))
			i = j
		elif c in '"\'':
			m = re.compile(c + r'(?:[^' + c + r'\\\n]|\\.)*' + c).match(text, i)
			j = m.end() if m else i + 1
			out.append(text[i:j])
			i = j
		else:
			out.append(c)
			i += 1
	code, macros = ''.join(out), set()
	if not cpp:
		return code, macros
	lines, cont = [], False
	for line in code.split('\n'):
		if cont or re.match(r'\s*#', line):
			m = re.match(r'\s*#\s*define\s+([A-Za-z_][A-Za-z0-9_]*)', line)
			if m and not cont:
				macros.add(m.group(1))
			cont = line.rstrip().endswith('\\')
			lines.append('')
		else:
			lines.append(line)
	return '\n'.join(lines), macros


def tokens(code):
	toks, line, pos = [], 1, 0
	for m in TOK.finditer(code):
		line += code.count('\n', pos, m.start())
		pos = m.start()
		toks.append((m.group(0), m.lastgroup, line))
	return toks


def match(t, i, o, c):
	"""the index of the token closing the o at i"""
	d = 0
	for j in range(i, len(t)):
		if t[j][0] == o:
			d += 1
		elif t[j][0] == c:
			d -= 1
			if d == 0:
				return j
	return len(t) - 1


def attr_end(hdr, i):
	"""the index after the attribute at i of a definition's head: __attribute__((...)), alignas(...) or [[...]];
	i when none starts there"""
	if i + 1 < len(hdr) and hdr[i][0] in ('__attribute__', 'alignas') and hdr[i + 1][0] == '(':
		return match(hdr, i + 1, '(', ')') + 1
	if i + 1 < len(hdr) and hdr[i][0] == '[' and hdr[i + 1][0] == '[':
		return match(hdr, i, '[', ']') + 1
	return i


def fn_name(hdr):
	"""the name before the parameter list of a definition's head, skipping __attribute__((...)), alignas(...) and [[...]]"""
	i = 0
	while i < len(hdr):
		if attr_end(hdr, i) != i:
			i = attr_end(hdr, i)
		elif hdr[i][0] == '(':
			return hdr[i - 1][0] if i and hdr[i - 1][1] == 'id' else None
		else:
			i += 1
	return None


def params(hdr):
	"""(the parameter names of a definition's head, by their place in it, and the list's text without the names): a
	name is the last of each piece of the list between commas outside brackets and <>, before its [...] or default"""
	i = 0
	while i < len(hdr) and hdr[i][0] != '(':
		i = attr_end(hdr, i) if attr_end(hdr, i) != i else i + 1
	out, d, name, done = [], 0, None, False
	for x in hdr[i + 1:match(hdr, i, '(', ')')]:
		if x[0] == ',' and d == 0:
			out.append(name)
			name, done = None, False
			continue
		if d == 0 and x[0] in ('[', '='):
			done = True
		if x[0] in ('(', '[', '<', '{'):
			d += 1
		elif x[0] in (')', ']', '>', '}'):
			d -= 1
		elif d == 0 and not done and x[1] == 'id':
			name = x[0]
	out.append(name)
	return out, ' '.join('#' if x[0] in out else x[0] for x in hdr[i:match(hdr, i, '(', ')')])


def decl_names(hdr):
	"""the names a file-scope declaration gives: a function's, a variable's or a typedef's, a tag"""
	out, d = set(), 0
	for k, x in enumerate(hdr):
		if x[0] in ('(', '['):
			if x[0] == '(' and d == 0 and k and hdr[k - 1][1] == 'id':
				out.add(hdr[k - 1][0])
			d += 1
		elif x[0] in (')', ']'):
			d -= 1
		elif d == 0 and x[1] == 'id' and (k + 1 == len(hdr) or hdr[k + 1][0] in ('=', ',', '[')):
			out.add(x[0])
		elif d == 0 and x[1] == 'id' and k and hdr[k - 1][0] in ('struct', 'enum', 'union'):
			out.add(x[0])
	return out


def scan(t):
	"""a file's function definitions [(name, params, body tokens)] and its file-scope names"""
	fns, names, h, i = [], set(), 0, 0
	while i < len(t):
		s = t[i][0]
		if s == ';':
			names.update(decl_names(t[h:i]))
			h = i + 1
		elif s == '{':
			hdr, j = t[h:i], match(t, i, '{', '}')
			body, kinds = t[i + 1:j], [x[0] for x in hdr]
			# a function by its shape: a ( outside __attribute__((...)) before its { (fn_name finds it), which a tag's
			# definition has not, so a head of a struct, enum or union return type is a function's
			name = fn_name(hdr)
			lead = kinds[:kinds.index('(')] if '(' in kinds else kinds
			if name and '=' not in kinds and 'namespace' not in lead:
				fns.append((name, params(hdr), body))
				names.add(name)
			else:
				names.update(decl_names(hdr))
				if 'enum' in kinds:
					names.update(x[0] for k, x in enumerate(body) if x[1] == 'id' and (k == 0 or body[k - 1][0] == ','))
				k = j + 1
				while k < len(t) and t[k][0] != ';':   # a typedef's name, after the brace
					if t[k][1] == 'id':
						names.add(t[k][0])
					k += 1
				j = k
			i = j
			h = j + 1
		i += 1
	return fns, names


def norm(toks, globs, pars):
	"""(the tokens as one string, each local name (not a call, a member, a type, a keyword, a constant or a file-scope
	name of the sources) renamed $0, $1, ... in the order it first appears; the place in the signature (pars) of
	each of those names, -1 when it is no parameter)"""
	ren, out = {}, []
	for k, (s, kind, _) in enumerate(toks):
		if kind == 'id':
			nxt = toks[k + 1][0] if k + 1 < len(toks) else ''
			prv = toks[k - 1][0] if k else ''
			if not (s in KEEP or s in globs or BUILTIN.match(s) or CONST.match(s) or s.startswith('__')
					or nxt in ('(', '::') or prv in ('.', '->', '::')):
				s = ren.setdefault(s, '$%d' % len(ren))
		out.append(s)
	return ' '.join(out), [pars[0].index(q) if q in pars[0] else -1 for q in ren]


def alike(x, y):
	"""do two equal texts use their functions' parameters alike? Each name has the same place in both signatures.
	Texts under another parameter list (its types, or a parameter added) may be a copy whatever the places are."""
	return x[3] == y[3] or x[4] != y[4]


def statements(body):
	"""the body cut after each ; { or } outside brackets; a lone } joins the statement after it"""
	units, cur, d = [], [], 0
	for x in body:
		cur.append(x)
		if x[0] in ('(', '['):
			d += 1
		elif x[0] in (')', ']'):
			d -= 1
		elif d == 0 and x[0] in (';', '{', '}'):
			units.append(cur)
			cur = []
	if cur:
		units.append(cur)
	stm, pend = [], []
	for u in units:
		if len(u) == 1 and u[0][0] == '}':
			pend += u
		else:
			stm.append(pend + u)
			pend = []
	if pend and stm:
		stm[-1] += pend
	return stm


def shader_sources(top):
	"""every .metal file under top, each header one includes (its includes followed) and every common/*.h"""
	out = set()
	for dp, _, fs in os.walk(top):
		out.update(os.path.relpath(os.path.join(dp, f), top) for f in fs if f.endswith('.metal'))
	out.update('common/' + f for f in os.listdir(top + '/common') if f.endswith('.h'))
	todo = sorted(out)
	while todo:
		p = todo.pop()
		for m in re.finditer(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', read(os.path.join(top, p)), re.M):
			q = os.path.normpath(os.path.join(os.path.dirname(p), m.group(1)))
			if os.path.isabs(q) or q.split(os.sep)[0] == '..':   # never followed out of the metal directory
				print('dup: an #include leaves the metal directory, not followed: %s: "%s"' % (p, m.group(1)))
				continue
			if q.endswith('.h') and q not in out and os.path.isfile(os.path.join(top, q)):
				out.add(q)
				todo.append(q)
	return sorted(out)


def listed(path, fields):
	"""the list's lines as (key, reason, line), the reason after " | ": those without one, and the lines of a key
	listed twice, are reported as well"""
	out, bad = [], []
	for line in read(path).splitlines():
		if not line.strip():
			continue
		key, sep, why = line.partition(' | ')
		if not sep or not why.strip() or len(key.split()) != fields:
			bad.append(line)
		out.append((' '.join(key.split()), why.strip(), line))
	seen, twice = set(), []
	for key, _, line in out:
		if key in seen:
			twice.append(line)
		seen.add(key)
	return out, bad, twice


def dup(top, known_path, cap, stats):
	files = shader_sources(top)
	parsed, globs = [], set()
	for p in files:
		code, macros = strip(read(os.path.join(top, p)), True)
		fns, names = scan(tokens(code))
		globs |= names | macros
		parsed.append((p, fns))
	seen, nfn, nrun = {}, 0, 0
	for p, fns in parsed:
		for name, pars, body in fns:
			where, stm = '%s:%s' % (p, name), statements(body)
			if len(stm) >= BODY_MIN:
				nfn += 1
				text, at = norm(body, globs, pars)
				h = hashlib.sha1(('body ' + text).encode()).hexdigest()
				seen.setdefault(h, []).append((where, 'body', body[0][2], at, pars[1]))
			for k in range(len(stm) - RUN + 1):
				nrun += 1
				run = [x for u in stm[k:k + RUN] for x in u]
				text, at = norm(run, globs, pars)
				h = hashlib.sha1(('run ' + text).encode()).hexdigest()
				seen.setdefault(h, []).append((where, 'run', run[0][2], at, pars[1]))
	pairs = {}
	for locs in seen.values():
		for a in range(len(locs)):
			for b in range(a + 1, len(locs)):
				x, y = sorted((locs[a], locs[b]))
				if not alike(x, y):
					continue
				key = '%s = %s' % (x[0], y[0])
				got = pairs.setdefault(key, [x[1], x[2], y[2], 0])
				if x[1] == 'body':
					got[0] = 'body'
				got[3] += 1
	known, bad, twice = listed(known_path, 3)
	for line in bad:
		print('dup: a dup_known line is not "<file>:<function> = <file>:<function> | <reason>": %s' % line)
	for line in twice:
		print('dup: a dup_known key is listed twice: %s' % line)
	keys = set(k for k, _, _ in known)
	for key in sorted(set(pairs) - keys):
		kind, la, lb, n = pairs[key]
		a, b = key.split(' = ')
		print('dup: a repeated %s: %s = %s (lines %d and %d, %d hash%s)' % (
			'function body' if kind == 'body' else 'run of %d statements' % RUN, a, b, la, lb, n, '' if n == 1 else 'es'))
	for key in sorted(keys - set(pairs)):
		print('dup: a listed pair is gone, strike it off dup_known: %s' % key)
	if len(known) != cap:
		print('dup: dup_known holds %d lines, not dup_cap\'s %d: the list never grows, and dup_cap is lowered with each '
			'line struck off' % (len(known), cap))
	with open(stats, 'w') as fh:
		fh.write('%d %d %d %d %d\n' % (sum(f.endswith('.metal') for f in files), sum(f.endswith('.h') for f in files),
			nfn, nrun, len(pairs)))


# each function of common/rm_*_reader.h and the cvar it is the reader of; None: a rule over values, the reader of
# no cvar, so a cvar read passed to it is counted as every other
READERS = {'rm_fx_read': 'r_metalfx', 'rm_dn_read': 'r_rt_denoiser', 'rm_ao_read': 'r_rt_ao',
	'rm_show_read': None, 'rm_fx_full': None, 'rm_rtdir_on': None, 'rm_rtm_wants': None, 'rm_rtm_gunshadow': None}
# the functions of src/client/menu that take a cvar's name and return its value, called with an "r_..." name (FIX510)
VALUEOF = ('Held', 'HeldValue')
# what makes a cvar_t * a read: ->value, or .value of the pointer dereferenced, (*p).value or p[0].value
FIELD = re.compile(r'[\s)]*(?:\[\s*0\s*\][\s)]*)?(?:->|\.)\s*(?:value|string)\b')
PAREN = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|[()]')


def close(t, i):
	"""the index after the ) that closes the ( at i, literals skipped"""
	d = 0
	for m in PAREN.finditer(t, i):
		d += {'(': 1, ')': -1}.get(m.group(0), 0)
		if d == 0:
			return m.end()
	return len(t)


def menu(top, readers, exempt_path, stats):
	rfns = set()
	for f in sorted(os.listdir(readers)):
		if re.match(r'^rm_.*_reader\.h$', f):
			rfns.update(re.findall(r'^(rm_[A-Za-z0-9_]+)\(', read(os.path.join(readers, f)), re.M))
	for f in sorted(rfns ^ set(READERS)):
		print('menu: READERS and the functions of common/rm_*_reader.h differ: %s' % f)
	files = []
	for dp, _, fs in os.walk(top):
		files += [os.path.relpath(os.path.join(dp, f), top) for f in fs if f.endswith(('.c', '.h'))]
	files.sort()
	code = {p: strip(read(os.path.join(top, p)), False)[0] for p in files}
	cached = {p: set() for p in files}   # the cvar_t *s a file sets from an r_* cvar: (the name, the cvar)
	for p in files:
		for m in re.finditer(r'\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*Cvar_(?:Get|FindVar)\s*\(\s*"(r_[A-Za-z0-9_]*)"', code[p]):
			cached[p].add((m.group(1), m.group(2)))
	reads = {}    # (cvar, file) -> [lines]
	nread = nvia = 0

	def add(cv, p, t, at, end):
		nonlocal nread, nvia
		v = re.search(r'\b([A-Za-z_][A-Za-z0-9_]*)\s*\(\s*$', t[:at])
		if v and v.group(1) in rfns and READERS.get(v.group(1)) == cv and re.match(r'\s*\)', t[end:]):
			nvia += 1   # the whole argument of the cvar's own reader
			return
		nread += 1
		reads.setdefault((cv, p), []).append(t.count('\n', 0, at) + 1)

	for p in files:
		t = code[p]
		for m in re.finditer(r'\bCvar_(VariableValue|VariableString|AfterLoan|Get|FindVar)\s*\(\s*(?:"(r_[A-Za-z0-9_]*)"|[^")\s])', t):
			end = close(t, t.index('(', m.start()))
			if m.group(1) in ('Get', 'FindVar'):   # a read when a field of the cvar_t * it returns is taken
				f = FIELD.match(t, end)
				if not f:
					continue
				end = f.end()
			add(m.group(2) or '(by-name)', p, t, m.start(), end)
		# not at the start of a line: that is the function itself
		for m in re.finditer(r'(?<!\n)\b(?:' + '|'.join(VALUEOF) + r')\s*\(\s*(?:"(r_[A-Za-z0-9_]*)"|[^")\s])', t):
			add(m.group(1) or '(by-name)', p, t, m.start(), close(t, t.index('(', m.start())))
		for name, cv in sorted(cached[p]):   # a member s.cv or s->cv too
			for m in re.finditer(r'\b' + re.escape(name) + FIELD.pattern, t):
				add(cv, p, t, m.start(), m.end())
	for at in reads.values():
		at.sort()
	exempt, bad, twice = listed(exempt_path, 3)
	for line in bad:
		print('menu: a menu_exempt line is not "<cvar> <file> <count> | <reason>": %s' % line)
	for line in twice:
		print('menu: a menu_exempt key is listed twice: %s' % line)
	want = {}
	for key, _, _ in exempt:
		f = key.split()
		if len(f) == 3 and f[2].isdigit():
			want[(f[0], f[1])] = int(f[2])
	for cv, p in sorted(set(reads) | set(want)):
		n, w = len(reads.get((cv, p), [])), want.get((cv, p), 0)
		lines = ', '.join(str(x) for x in reads.get((cv, p), []))
		if n > w:
			print('menu: %s reads %s %d time%s (line%s %s), %d exempt: a read of a renderer cvar not through a '
				'common/rm_*_reader.h reader' % (p, cv, n, '' if n == 1 else 's', '' if n == 1 else 's', lines, w))
		elif n < w:
			print('menu: %s reads %s %d time%s, menu_exempt says %d: lower its count or strike it off' % (
				p, cv, n, '' if n == 1 else 's', w))
	with open(stats, 'w') as fh:
		fh.write('%d %d %d %d\n' % (len(files), nread, nvia, len(exempt)))


LIT = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'')
SPLIT = re.compile(r'\b(?:(?:Q_)?(?:str|mem)\w*|sscanf)\s*\(')
BARS = {'rtpreset.c': 1}   # RTP_ValueOk refuses the '|' in a value; also the proof that the files are read


def under(top, ends):
	"""the files under top with one of these endings, by their path from it"""
	return sorted(os.path.relpath(os.path.join(d, f), top) for d, _, fs in os.walk(top) for f in fs if f.endswith(ends))


def seam(metal, menudir, stats):
	seen, nshow = {}, 0
	for p in under(metal, ('.c', '.h', '.m')):
		for name, pars, body in scan(tokens(strip(read(os.path.join(metal, p)), True)[0]))[0]:
			shared = p == 'common/rm_show_reader.h' and name == 'rm_show_read'
			if not shared and (p.startswith('common/') or not re.match(r'rm_\w+_show$', name)):
				continue
			nshow += 1
			ren = dict(zip(pars[0], ('$v', 'MAX')))
			own = ' '.join(ren.get(x[0], x[0]) for x in body)
			text = re.sub(r'\bRM_\w+_SHOW_MAX\b', 'MAX', own)
			if text == 'return rm_show_read ( $v , MAX ) ;':
				text = own   # a call of rm_show_read: two are one body when they name one maximum
			if text in seen:
				print('seam: %s:%s and %s have one body: call rm_show_read (common/rm_show_reader.h), each with its own '
					'maximum' % (p, name, seen[text]))
			seen.setdefault(text, '%s:%s' % (p, name))
	hits, nmenu, nvia = {}, 0, 0
	for p in under(menudir, ('.c', '.h')):
		t = strip(read(os.path.join(menudir, p)), False)[0]
		nmenu += 1
		nvia += len(re.findall(r'\brm_ab_\w+\s*\(', t))
		hit = hits[p] = {t.count('\n', 0, m.start()) + 1 for m in LIT.finditer(t) if m.group(0) == "'|'"}
		line = 1
		for fn in re.split(r'(?<=\n)(?=})', t):   # a function ends at a } in column 0: its variables are its own
			specs = re.compile(r'\b(?:%s)\b' % '|'.join(
				['ab_spec'] + re.findall(r'\b(\w+)\s*=\s*Cvar_VariableString\s*\(\s*"r_rt_ab"', fn)))
			for m in SPLIT.finditer(fn):
				args = fn[m.end():close(fn, m.end() - 1)]
				if (specs.search(LIT.sub('', args)) or re.search(r'Cvar_VariableString\s*\(\s*"r_rt_ab"', args)
						or any('|' in s for s in LIT.findall(args))):
					hit.add(line + fn.count('\n', 0, m.start()))
			line += fn.count('\n')
	for p in sorted(set(hits) | set(BARS)):
		hit = hits.get(p, ())
		if len(hit) != BARS.get(p, 0):
			print("seam: %s looks for a '|' or reads into an r_rt_ab spec on %d line%s (%s), %d known: common/rm_ab_value.h is "
				'its one parser' % (p, len(hit), '' if len(hit) == 1 else 's', ', '.join(map(str, sorted(hit))), BARS.get(p, 0)))
	with open(stats, 'w') as fh:
		fh.write('%d %d %d\n' % (nshow, nmenu, nvia))


if sys.argv[1] == 'dup':
	dup(sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5])
elif sys.argv[1] == 'seam':
	seam(sys.argv[2], sys.argv[3], sys.argv[4])
else:
	menu(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
PYEOF
dup_known() { # "<file>:<function> = <file>:<function> | <why it is allowed>", files under the metal dir
	cat <<'EOF'
common/mtl_rtm_math.h:mtl_rtm_bits = common/mtl_rtt_math.h:mtl_rtt_bits | a float's bit pattern through a union, in each header's branch for C only; a shader takes the as_type macro of the other branch, so no shader holds either copy
rm_gbuf.metal:rm_gb_lm_sample = rm_shaders.metal:rm_lm_sample_cubic | the G-buffer pass's lightmap texel, the stock fragment's by design (its comment names it); separate units, a common/ header would change what the compiler inlines (TASK262), so it moves with a pin run
rm_gbuf.metal:rm_gb_rgba = rm_rtshadow.metal:rm_rts_rgba | a float4 to mtl_rgba_t field copy, the adapter each unit defines for the shared C math headers; four assignments, no rule
rm_gbuf.metal:rm_gb_rgba = rm_rtwater.metal:rm_rtw_rgba | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba)
rm_gbuf.metal:rm_gb_rgba = rm_shaders.metal:rm_rgba | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba)
rm_gbuf.metal:rm_vertex_alias_gb = rm_shaders.metal:rm_vertex_alias | the G-buffer pass's alias vertex function starts with the stock one's position and varyings (its comment names rm_vertex_alias), then adds the motion vectors' positions; the two passes must place a vertex alike
rm_rtao.metal:rm_rtao_count = rm_rtao.metal:rm_rtao_trace | the AO's frame counts: the stock kernel rm_rtao_trace keeps its own text, while the kernels added later call rm_rtao_count; folding it changes the stock kernel's compiled code, so it moves with a pin run (TASK262)
rm_rtao.metal:rm_rtao_position = rm_rtdir.metal:rm_rtdir_position | a render stage's position helper, copied from rm_rts_unproject under its marker (cm_known): AR-16 and AR-21 own the six
rm_rtao.metal:rm_rtao_position = rm_rtptemporal.metal:rm_rtp_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtao.metal:rm_rtao_position = rm_rtshadow.metal:rm_rts_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtao.metal:rm_rtao_position = rm_rtsun.metal:rm_rtsun_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtao.metal:rm_rtao_store = rm_rtao.metal:rm_rtao_trace | the AO and light a pixel's AO gives: the stock kernel rm_rtao_trace keeps its own text, the later kernels call rm_rtao_store (as rm_rtao_count)
rm_rtdir.metal:rm_rtdir_position = rm_rtptemporal.metal:rm_rtp_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtdir.metal:rm_rtdir_position = rm_rtshadow.metal:rm_rts_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtdir.metal:rm_rtdir_position = rm_rtsun.metal:rm_rtsun_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtdir.metal:rm_rtdir_trace = rm_rtmodel.metal:rm_rtm_trace | RT-primary's world and model kernels open alike (the pixel's bounds, material and tally); the preamble of two kernels in two units
rm_rtdir.metal:rm_rtdir_tri_lm = rm_rtwater.metal:rm_rtw_tri_uv | a map triangle's vertex fetch at a hit; its comment names rm_rtw_tri_uv (TASK189 slice 2), in another unit
rm_rtmodel.metal:rm_rtm_trace = rm_rtmtemporal.metal:rm_rtm_temporal | the model pixels' trace and accumulation open alike (bounds, material, tally); the preamble of two kernels in two units
rm_rtptemporal.metal:rm_rtp_position = rm_rtshadow.metal:rm_rts_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtptemporal.metal:rm_rtp_position = rm_rtsun.metal:rm_rtsun_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtshadow.metal:rm_rts_finish = rm_rtshadow.metal:rm_rts_lo_finish | the shadows' frame counts; rm_rts_lo_finish is rm_rts_finish without the term (its comment), at the traced size
rm_rtshadow.metal:rm_rts_lit = rm_rtshadow.metal:rm_rts_shade | rm_rts_lit is the trace's light set without its shadow rays, copied line for line (its comment) so a drawn pixel's lights are the stock trace's
rm_rtshadow.metal:rm_rts_lit = rm_rtshadow.metal:rm_rts_trace | rm_rts_lit is the stock trace's light set without its shadow rays (as rm_rts_lit = rm_rts_shade)
rm_rtshadow.metal:rm_rts_position = rm_rtsun.metal:rm_rtsun_position | a render stage's position helper (cm_known): AR-16 and AR-21 own the six
rm_rtshadow.metal:rm_rts_rgba = rm_rtwater.metal:rm_rtw_rgba | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba)
rm_rtshadow.metal:rm_rts_rgba = rm_shaders.metal:rm_rgba | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba)
rm_rtshadow.metal:rm_rts_shade = rm_rtshadow.metal:rm_rts_trace | the stock trace keeps its own text and unit: shared, the helpers changed the stock frames (TASK59 slice 1b); the stock-trace pin holds the two alike
rm_rtshadow.metal:rm_rts_temporal = rm_rtshadow.metal:rm_rts_temporal_lo | RT7's history read and reject at the drawn and the traced size, two kernels
rm_rtshadow.metal:rm_rts_up = rm_rtsun.metal:rm_rtsun_up | the joint bilateral upsample's four taps (mtl_rtup_*), set up in each effect's upsample kernel; the rule is common/mtl_rtup_math.h's
rm_rtshadow.metal:rm_rts_up = rm_rtwater.metal:rm_rtw_up | the upsample's four taps in two effects' kernels (as rm_rts_up = rm_rtsun_up)
rm_rtsun.metal:rm_rtsun_temporal = rm_rtsun.metal:rm_rtsun_temporal_lo | the sun's history read at the drawn and the traced size, two kernels
rm_rtsun.metal:rm_rtsun_up = rm_rtwater.metal:rm_rtw_up | the upsample's four taps in two effects' kernels (as rm_rts_up = rm_rtsun_up)
rm_rtwater.metal:rm_rtw_denoise_lo = rm_rtwdenoise.metal:rm_rtw_denoise | the water's 3 x 3 blur (mtl_rtd_rweight's) at the traced and the drawn size, two kernels in two units
rm_rtwater.metal:rm_rtw_rgba = rm_shaders.metal:rm_rgba | the float4 to mtl_rgba_t adapter of two units (as rm_gb_rgba = rm_rts_rgba)
rm_rtwater.metal:rm_rtw_ss_at = rm_rtwater.metal:rm_rtw_ss_px | the screen position of a hit and its viewport test; rm_rtw_ss_at is the first hit's, the pixel helpers keep their loops' own (segment (e) pins the loops' helpers); TASK25 moved it out of rm_rtw_trace
rm_rtwater.metal:rm_rtw_ss_at = rm_rtwater.metal:rm_rtw_ws_px | the screen position of a hit (as rm_rtw_ss_at = rm_rtw_ss_px); TASK25 moved it out of rm_rtw_trace_ws
rm_rtwater.metal:rm_rtw_ss_px = rm_rtwater.metal:rm_rtw_ws_px | r_rt_water_hits 0 and 1: rm_rtw_ws_px is rm_rtw_ss_px's loop with world-space shading of a hit the picture does not show; segment (e) pins each loop's helpers; TASK25 moved both loops out of rm_rtw_trace and rm_rtw_trace_ws
EOF
}
dup_cap=37 # dup_known's length: lowered with each line struck off, never raised
menu_exempt() { # "<cvar> <file under src/client/menu> <reads> | <why it is allowed>"; (by-name) is a name that is not a literal
	cat <<'EOF'
(by-name) menu.c 3 | the generic slider's value text, any cvar a slider names (2), and the text a field of the address book, the player setup or the start server menu shows and writes back (M_FieldFromCvar, FIX454), none a renderer cvar
(by-name) qmenu.c 2 | the generic slider's value and who wrote it, any cvar a slider names (the menu framework)
(by-name) rtpreset.c 3 | the RT presets compare, show (RTPreset_RowValue) and print each preset cvar as a string (VidRules_PresetCvar); a save asks Cvar_OwnString (TASK379); no rule is applied
(by-name) videomenu.c 43 | 2 are Held's and HeldBy's own (FIX548), whose callers are counted as Held and HeldValue; 1 is Shown's (TASK389), a cvar's text as a row of the video page shows it, where no preset waits: its callers hand it to VidRules_* functions as they did the cvar's; 1 is vid_gpu_speed (TASK374, through VIDGFX_SPEED_CVAR, not a renderer cvar), into VidRules_GfxSpeedKept; 6 are the rows of the ray tracing pages (c->cvar, e->cvar, the debug views, TASK266's VidRules_ViewSwitch and VidRules_ViewCvar into VidRules_ViewAsked, and TASK388's switches, twice: into VidRules_Light, and in LightChanged as the player's own, to be written back): each goes into a VidRules_* function, mirrored ones held by the parity tests (segments 10.25 to 10.27), or is the row's shown value; 12 are TASK335's, a value compared with the one an item wrote, the page opened with or the renderer started with, or kept to be put back (Was, LeaveMark, LeaveRestart, LeavePage, NowOwn and NowOther for NowLines and NowCheck (TASK379), VID_MenuRestarted, ScreenNow, which has two, and FIX443's PutBack, its text again, VID_MenuTick, whether an item's value still stands, and VID_MenuRestarted once more, what the renderer wrote in its place), no rule applied; 1 is MineLeave's, who wrote the value (FIX544); 19 are TASK354's graphics presets: 5 the preset table's rows (VidRules_GfxRow(i)->cvar, the values that GfxValues reads for GfxSeen, those that GfxInForce reads, and GfxWrite's compare, which TASK387's GfxRestarts and GfxActs make too, to say that a restart ends a run, into VidRules_Gfx* functions), 3 TASK368's and FIX443's, a row's string kept to be put back and compared with the one the preset wrote (GfxLeave and GfxRefused) and the value that GfxLeave wrote, noted for LeaveMark's row, no rule applied, 11 the saved-value text (vid_preset_saved through VIDGFX_SAVED_CVAR, not a renderer cvar: TASK374's in GfxInForce, the look that was chosen, TASK385's in GfxByHand and GfxMarks, the same, and in GfxNote, whether one was, GfxSave's once-only test, FIX444's GfxReclaims, the restore item's rule, GfxRestore's copy and TASK387's in GfxActs, and TASK368's, kept by GfxLeave and put back by GfxRefused); 1 is TexturesLine's (TASK387), whether r_retexturing or r_md5 differs from what the renderer started with
r_anisotropic videomenu.c 1 | the item's shown value; an on-change setting, no renderer rule
r_consolescale videomenu.c 1 | the UI scale item compares the scales with each other; no renderer rule
r_gpu optimize.c 1 | written by the renderer (rm_fxscene.c), kept beside the speed that was measured on it (VidRules_GfxSpeedText, TASK374)
r_gpu videomenu.c 3 | written by the renderer (rm_fxscene.c), read back into VidRules_GfxFit, VidRules_GfxGuessed and VidRules_GfxSpeedKept (TASK374)
r_hdr videomenu.c 1 | GfxHdrWaits (!= 1, whether the Quality preset would turn it on, FIX534)
r_hdr_headroom videomenu.c 1 | written by the renderer (rm_main.c), read back as the display's headroom (HdrHeadroom)
r_hudscale videomenu.c 9 | the UI scale item's shown value, compared with the other scales; no renderer rule
r_menuscale videomenu.c 1 | the UI scale item compares the scales with each other; no renderer rule
r_md5 videomenu.c 1 | the fine models item's shown value, on or off as the renderer takes it (rm_md5.c: a value other than 0)
r_metalfx_modes optimize.c 2 | written by the renderer (rm_fxscene.c), read back as the device's scalers
r_metalfx_modes videomenu.c 1 | written by the renderer (rm_fxscene.c), read back through VidRules_ModeMask (mirror_exempt)
r_mode videomenu.c 3 | the mode item's shown value (GetModePos); no renderer rule
r_presentation optimize.c 6 | 4 are TASK374's, whether the renderer runs Stock or Enhanced as it is, so that the measured look needs no restart, and the value it is then held at; one of them what the renderer runs then; 2 are FIX544's, what a restart meanwhile starts it with, and whether another one comes back at the end
r_presentation videomenu.c 4 | into VidRules_* functions over the presentation, held by rm_pres_parity_test.c (segment 10.25), one of them GfxReclaim's, into VidRules_GfxHeld (TASK385), and VidRules_AOOn (tagged mirror of rm_rtao_on, FIX270)
r_rt_ab videomenu.c 3 | the A/B harness's spec string, shown as which side the tuning page edits, and into VidRules_AOOn (tagged mirror of rm_rtao_on, FIX270), which parses it with the renderer's common/rm_ab_value.h; TASK266: into VidRules_EffectsWanted and VidRules_ViewAsked (the scaler and the accumulation row), which read it as VidRules_AOOn does
r_rt_ao videomenu.c 1 | into VidRules_AOOn (FIX270), tagged mirror of rm_rtao_on over RM_Effect's overlays (the A/B side, then the presentation), which reads the result through rm_ao_read
r_rt_available optimize.c 1 | written by the renderer's gate (rm_main.c, "1" or "0"), read back
r_rt_available videomenu.c 3 | written by the renderer's gate (rm_main.c, "1" or "0"), read back to grey the RT items, and by TASK354's GfxAvailable, the presets' stock-lighting fallback without ray tracing
r_rt_sun_sky videomenu.c 2 | written by the renderer (rm_rtsunscene.c, RM_RTSun_SkyOk for the map in view), read back through SunSky into VidRules_EffectsWanted and VidRules_ViewAsked (FIX416; mirror_exempt)
r_vsync videomenu.c 1 | the vsync item's shown value; no ref_metal rule
EOF
}
dup_known > "${tmp:?}/dup-known"
menu_exempt > "${tmp:?}/menu-exempt"
dup_known_n=$(wc -l < "${tmp:?}/dup-known" | tr -d ' ')
menu_exempt_n=$(wc -l < "${tmp:?}/menu-exempt" | tr -d ' ')
dup_mut=0 dup_ctl=0 menu_mut=0 menu_ctl=0 dup_stats="" menu_stats=""
rs_dup() { # <metal dir> <known list> <out>: one line per violation, none when the shaders and the list agree
	rm -f "${tmp:?}/rs-dup-stats" # a run that fails leaves none of an earlier one's
	python3 -I "${tmp:?}/rs.py" dup "$1" "$2" "$dup_cap" "${tmp:?}/rs-dup-stats" > "$3"
}
rs_menu() { # <menu dir> <exempt list> <out>
	rm -f "${tmp:?}/rs-menu-stats"
	python3 -I "${tmp:?}/rs.py" menu "$1" "$rm_dir/common" "$2" "${tmp:?}/rs-menu-stats" > "$3"
}
fn_body() { # <file> <function>: the function's lines, its first line "^<function>(" to its "}" in column 0
	awk -v fn="$2" '$0 ~ "^" fn "\\(" { b = 1 } b { print } b && /^}/ { exit }' "$1"
}
if ! command -v python3 > /dev/null 2>&1; then
	bad "no python3: the duplicate-body and menu-reader checks (TASK273) cannot run"
elif ! rs_dup "$rm_dir" "${tmp:?}/dup-known" "${tmp:?}/dup.out"; then
	bad "the duplicate-body check (rs.py dup) failed to run"
elif [ -s "${tmp:?}/dup.out" ]; then
	cat "${tmp:?}/dup.out"
	bad "a shader body or run repeats outside dup_known, a listed pair is gone, or the list is not dup_cap lines (lines above)"
else
	# shellcheck disable=SC2046 # the five counts; a missing or short file leaves zeros, refused below
	set -- $(cat "${tmp:?}/rs-dup-stats" 2> /dev/null || :)
	[ $# -eq 5 ] || { bad "the duplicate-body check wrote no statistics (5 counts)"; set -- 0 0 0 0 0; }
	dup_stats="$1 shader files and $2 headers, $3 bodies and $4 runs of 8 hashed, $5 repeated pairs"
	[ "$1" -ge 20 ] && [ "$2" -ge 20 ] || bad "the duplicate-body check read $1 .metal files and $2 headers, fewer than the 20 of each it should"
	fn_body "$rm_dir/common/rm_rts_stages.h" rm_rts_px_term | sed 's/^rm_rts_px_term(/rm_rts_fresh_term(/' > "${tmp:?}/dup-copy"
	fn_body "$rm_dir/common/rm_rtao_stages.h" rm_rtao_px |
		sed 's/^rm_rtao_px(/rm_rtao_fresh_run(/; s/^{$/{\
	uint fresh = 0u;/' > "${tmp:?}/dup-run"
	sed 's/pidx/a_idx/g; s/pvis/a_vis/g; s/lights/lamps/g; s/\([^A-Za-z0-9_.]\)t\([^A-Za-z0-9_]\)/\1acc\2/g
		s/\([^A-Za-z0-9_]\)i\([^A-Za-z0-9_]\)/\1k\2/g; s/\([^A-Za-z0-9_.]\)s\([^A-Za-z0-9_]\)/\1rec\2/g
		s/\([^A-Za-z0-9_.]\)w\([^A-Za-z0-9_]\)/\1word\2/g' "${tmp:?}/dup-copy" > "${tmp:?}/dup-renamed"
	# the new name's every local and parameter is gone from the renamed copy (a dead substitution would leave one)
	for dn in pidx pvis t i s w lights; do
		grep -q "\(^\|[^A-Za-z0-9_.]\)$dn\([^A-Za-z0-9_]\|\$\)" "${tmp:?}/dup-copy" ||
			bad "the duplicate-body mutant (renamed): rm_rts_px_term has no name $dn to rename"
		! grep -q "\(^\|[^A-Za-z0-9_.]\)$dn\([^A-Za-z0-9_]\|\$\)" "${tmp:?}/dup-renamed" ||
			bad "the duplicate-body mutant (renamed): the name $dn is not renamed everywhere"
	done
	# swapped, swaprun: dup_swap <statements> <function> <signature>: the same text under any signature of a and b
	dup_swap() {
		printf '\nstatic float\n%s(%s)\n{\n\tfloat x = a * 2.0f;\n\tfloat y = b;\n' "$2" "$3"
		awk -v n="$1" 'BEGIN { for (i = 0; i < n - 3; i++) printf "\tx += b * %d.0f;\n", i + 3 }'
		printf '\treturn x - y;\n}\n'
	}
	for dm in copy renamed run gone grown swapped swaprun addparam header rtdirrun dupkey structret swallow enumret structdef alignasdef include; do
		rm -rf "${tmp:?}/dup"
		cp -R "$rm_dir" "${tmp:?}/dup"
		cp "${tmp:?}/dup-known" "${tmp:?}/dup-known-mut"
		dup_pre="dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term (" dm_f=rm_rtshadow_rs.metal
		case $dm in
			copy) { printf '\nstatic inline float3\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f" ;;
			# every local renamed (the two words, the term, the loop's index) and every parameter (s, w, lights)
			renamed) { printf '\nstatic inline float3\n'; cat "${tmp:?}/dup-renamed"; } >> "${tmp:?}/dup/$dm_f" ;;
			# a statement before the body: the body's hash differs, its runs of 8 do not
			run) { printf '\nstatic float\n'; cat "${tmp:?}/dup-run"; } >> "${tmp:?}/dup/$dm_f"
				dup_pre="dup: a repeated run of 8 statements: common/rm_rtao_stages.h:rm_rtao_px = rm_rtshadow_rs.metal:rm_rtao_fresh_run (" ;;
			gone) dm_f=common/mtl_rtm_math.h
				sed 's/^	return b\.u;$/	return b.u + 0u;/' "$rm_dir/$dm_f" > "${tmp:?}/dup/$dm_f"
				dup_pre="dup: a listed pair is gone, strike it off dup_known: common/mtl_rtm_math.h:mtl_rtm_bits = common/mtl_rtt_math.h:mtl_rtt_bits" ;;
			grown) { printf '\nstatic inline float3\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f"
				printf '%s\n' 'common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term | grown' >> "${tmp:?}/dup-known-mut"
				dup_pre="dup: dup_known holds $((dup_cap + 1)) lines, not dup_cap's $dup_cap: the list never grows, and dup_cap is lowered with each line struck off" ;;
			# rm_rts_px_term's body under a head with one more parameter in front: the places differ, the list does not
			addparam) { printf '\nstatic inline float3\n'; sed 's/^rm_rts_fresh_term(/rm_rts_added_term(float extra, /' "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f"
				dup_pre="dup: a repeated function body: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_added_term (" ;;
			# the copy in a header no .metal file includes
			header) dm_f=common/rm_fresh_unused.h
				{ printf 'static inline float3\n'; cat "${tmp:?}/dup-copy"; } > "${tmp:?}/dup/$dm_f"
				dup_pre="dup: a repeated function body: common/rm_fresh_unused.h:rm_rts_fresh_term = common/rm_rts_stages.h:rm_rts_px_term (" ;;
			# a run after lights[k.i[j]]: the statements that follow it in rm_rtdir_direct, under another name
			rtdirrun) { printf '\nstatic float\nrm_rtdir_fresh_run(float f)\n{\n'
					awk '/lights\[k\.i\[j\]\];/ { b = 1; next } b && /^\t\traw \+= add / { exit } b { print }' "$rm_dir/rm_rtdir.metal"
					printf '\t\traw += add RM_RTDIR_BUMP(l.pos.xyz - p);\n}\n'; } >> "${tmp:?}/dup/$dm_f"
				dup_pre="dup: a repeated run of 8 statements: rm_rtdir.metal:rm_rtdir_direct = rm_rtshadow_rs.metal:rm_rtdir_fresh_run (" ;;
			# a pair on the list twice, with the cap raised to the lines it then holds
			dupkey) { printf '\nstatic inline float3\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f"
				for dn in 1 2; do printf '%s\n' 'common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term | twice' >> "${tmp:?}/dup-known-mut"; done
				dup_cap=$((dup_cap + 2))
				dup_pre="dup: a dup_known key is listed twice: common/rm_rts_stages.h:rm_rts_px_term = rm_rtshadow_rs.metal:rm_rts_fresh_term | twice" ;;
			# the copy under a struct or an enum return type (FIX260): a function by its shape, its body hashed
			structret) { printf '\nstatic inline struct rm_fresh_s\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f" ;;
			enumret) { printf '\nstatic inline enum rm_fresh_e\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f" ;;
			# a 3-statement helper of a struct return type, then the copy: the helper swallows no part of the copy
			swallow) { printf '\nstatic inline struct rm_fresh_s\nrm_fresh_mk(float v)\n{\n\tstruct rm_fresh_s r;\n\tr.v = v;\n\treturn r;\n}\n'
					printf '\nstatic inline float3\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f" ;;
			# a control, refused by the copy's line: a tag's definition, then the copy, which is still read
			structdef) { printf '\nstruct rm_fresh_s { float v; };\n\nstatic inline float3\n'; cat "${tmp:?}/dup-copy"; } >> "${tmp:?}/dup/$dm_f" ;;
			# a control (FIX392): two equal tag definitions with alignas(...) and [[...]] in the head are no function
			# bodies, and no line names them
			alignasdef) for dn in rm_fresh_x rm_fresh_y; do
					printf '\nstruct alignas(16) %s { float a; float b; float c; float d; };\n' "$dn"
					printf '\nstruct [[clang::aligned(16)]] %s_at { float a; float b; float c; float d; };\n' "$dn"
				done >> "${tmp:?}/dup/$dm_f"
				dup_pre="" ;;
			# an include out of the metal directory, of a header that holds the copy: refused, and not followed
			include) printf '\n#include "../rm_fresh_outside.h"\n' >> "${tmp:?}/dup/$dm_f"
				{ printf 'static inline float3\n'; cat "${tmp:?}/dup-copy"; } > "${tmp:?}/rm_fresh_outside.h"
				dup_pre='dup: an #include leaves the metal directory, not followed: rm_rtshadow_rs.metal: "../rm_fresh_outside.h"' ;;
			# a function and the same text with two parameters of one type swapped in the signature: not a copy. The
			# control is proved live first: the same text with the parameters unswapped is one
			swapped | swaprun) dup_n=4 dup_hash="1 hash)"
				[ "$dm" = swapped ] || { dup_n=10 dup_hash="4 hashes)"; }
				{ dup_swap "$dup_n" rm_fresh_a 'float a, float b'; dup_swap "$dup_n" rm_fresh_b 'float a, float b'; } >> "${tmp:?}/dup/$dm_f"
				dup_pre="dup: a repeated function body: $dm_f:rm_fresh_a = $dm_f:rm_fresh_b (lines "
				if ! rs_dup "${tmp:?}/dup" "${tmp:?}/dup-known-mut" "${tmp:?}/dup-mut.out"; then
					bad "the duplicate-body check failed to run on the control ($dm)"
				fi
				case $(cat "${tmp:?}/dup-mut.out") in
					"$dup_pre"*", $dup_hash") ;;
					*) cat "${tmp:?}/dup-mut.out"
						bad "the duplicate-body control ($dm), unswapped, is not refused by its own line alone" ;;
				esac
				{ cat "$rm_dir/$dm_f"; dup_swap "$dup_n" rm_fresh_a 'float a, float b'
					dup_swap "$dup_n" rm_fresh_b 'float b, float a'; } > "${tmp:?}/dup/$dm_f"
				dup_pre="" ;;
		esac
		rs_dup "${tmp:?}/dup" "${tmp:?}/dup-known-mut" "${tmp:?}/dup-mut.out" && dm_ran=1 || dm_ran=0
		[ "$dm" != dupkey ] || dup_cap=$((dup_cap - 2))
		if [ "$dm_ran" = 0 ]; then
			bad "the duplicate-body check failed to run on the mutant ($dm)"
		elif cmp -s "$rm_dir/$dm_f" "${tmp:?}/dup/$dm_f"; then
			bad "the duplicate-body mutant ($dm) changed nothing"
		elif [ -z "$dup_pre" ]; then
			if [ -s "${tmp:?}/dup-mut.out" ]; then
				cat "${tmp:?}/dup-mut.out"
				bad "the duplicate-body check refuses the same text with its parameters swapped ($dm)"
			else
				dup_ctl=$((dup_ctl + 1))
				[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  duplicate-body control %s: passes\n' "$dm"
			fi
		elif [ ! -s "${tmp:?}/dup-mut.out" ]; then
			bad "the duplicate-body check passes the mutant ($dm)"
		elif [ "$(wc -l < "${tmp:?}/dup-mut.out" | tr -d ' ')" != 1 ]; then
			cat "${tmp:?}/dup-mut.out"
			bad "the duplicate-body mutant ($dm) is not refused by its own line alone"
		else
			case $(cat "${tmp:?}/dup-mut.out") in
				"$dup_pre"*) if [ "$dm" = structdef ]; then dup_ctl=$((dup_ctl + 1)); else dup_mut=$((dup_mut + 1)); fi
					[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  duplicate-body mutant %s: %s\n' "$dm" "$(cat "${tmp:?}/dup-mut.out")" ;;
				*) cat "${tmp:?}/dup-mut.out"
					bad "the duplicate-body mutant ($dm) is refused by another line than its own" ;;
			esac
		fi
	done
	rm -rf "${tmp:?}/dup" "${tmp:?}/dup-known-mut" "${tmp:?}/rm_fresh_outside.h"
	[ "$dup_mut" -eq 13 ] || bad "the duplicate-body check refused $dup_mut of its 13 mutants"
	[ "$dup_ctl" -eq 4 ] || bad "the duplicate-body check passed $dup_ctl of its 4 controls"
fi
seg 10.28 "; ${dup_stats:-no duplicate-body count}, $dup_known_n on dup_known (dup_cap $dup_cap), $dup_mut mutants refused, $dup_ctl controls passed"
if ! command -v python3 > /dev/null 2>&1; then
	: # reported above
elif ! rs_menu src/client/menu "${tmp:?}/menu-exempt" "${tmp:?}/menu.out"; then
	bad "the menu-reader check (rs.py menu) failed to run"
elif [ -s "${tmp:?}/menu.out" ]; then
	cat "${tmp:?}/menu.out"
	bad "src/client/menu reads a renderer cvar outside menu_exempt, not through a common/rm_*_reader.h reader, or an exempt count is above the reads (lines above)"
else
	# shellcheck disable=SC2046 # the four counts; a missing or short file leaves zeros, refused below
	set -- $(cat "${tmp:?}/rs-menu-stats" 2> /dev/null || :)
	[ $# -eq 4 ] || { bad "the menu-reader check wrote no statistics (4 counts)"; set -- 0 0 0 0; }
	menu_via0=$3 # the reads through a reader now: a control adds one (reader) or none (otherfile) to it
	# an independent pin of that count: a plain grep for a reader around a literal r_* cvar read, not rs.py's parse
	menu_grep=$(grep -rEo 'rm_[a-z]+_read\(Cvar_VariableValue\("r_[A-Za-z0-9_]*"\)\)' src/client/menu 2> /dev/null | wc -l | tr -d ' ')
	case $menu_grep in
		'' | *[!0-9]*) bad "the menu-reader pin could not count the reader calls in src/client/menu"; menu_grep=-1 ;;
	esac
	[ "$menu_grep" -eq "$menu_via0" ] || bad "the menu-reader check counts $menu_via0 reads through a reader but a grep of src/client/menu finds $menu_grep"
	menu_stats="$1 menu files, $2 reads of an r_* cvar or of a name not a literal, $3 through a reader"
	[ "$2" -ge 90 ] || bad "the menu-reader check found $2 raw reads, fewer than the 90 it should"
	for mm in newcvar again getval getname findval derefget indexget cached deref member byname wrongreader rulereader valueof valueofname stale dupkey reader otherfile; do
		rm -rf "${tmp:?}/menu"
		cp -R src/client/menu "${tmp:?}/menu"
		cp "${tmp:?}/menu-exempt" "${tmp:?}/menu-exempt-mut"
		mm_f=videomenu.c
		mm_new() { # <body>: a function of that body at the end of the mutant's file
			printf '\nstatic float\nFresh(const char *name)\n{\n\t%s\n}\n' "$1" >> "${tmp:?}/menu/$mm_f"
		}
		mm_one() { # <cvar>: the line of the only read of a cvar that is not exempt in the file
			mm_pat="menu: $mm_f reads $1 1 time (line *), 0 exempt: a read of a renderer cvar not through a common/rm_\\*_reader.h reader"
		}
		mm_more() { # <cvar> <exempt reads>: the line of one more read than the exempt ones
			mm_pat="menu: $mm_f reads $1 $(($2 + 1)) times (lines *), $2 exempt: a read of a renderer cvar not through a common/rm_\\*_reader.h reader"
		}
		case $mm in
			newcvar) mm_new 'return Cvar_VariableValue("r_rt_sunscale");'; mm_one r_rt_sunscale ;;
			again) mm_new 'return Cvar_VariableValue ( "r_presentation" );'; mm_more r_presentation 4 ;;
			getval) mm_f=optimize.c; mm_new 'return Cvar_Get("r_rt_sun", "0", 0)->value;'; mm_one r_rt_sun ;;
			# a name that is not a literal, with the parentheses of a call in the arguments
			getname) mm_new 'return Cvar_Get(Name(name), va("%d)", 1), CVAR_ARCHIVE)->value;'; mm_more '(by-name)' 43 ;;
			findval) mm_new 'return atof(Cvar_FindVar("r_rt_sun")->string);'; mm_one r_rt_sun ;;
			derefget) mm_new 'return (*Cvar_Get("r_rt_sun", "0", 0)).value;'; mm_one r_rt_sun ;;
			indexget) mm_new 'return Cvar_Get("r_rt_sun", "0", 0)[0].value;'; mm_one r_rt_sun ;;
			cached) mm_new 'return r_vsync->value;'; mm_more r_vsync 1 ;;
			deref) mm_new 'return (*r_vsync).value;'; mm_more r_vsync 1 ;;
			member) mm_new 's.cv = Cvar_Get("r_rt_sun", "0", 0); return s.cv->value;'; mm_one r_rt_sun ;;
			byname) mm_new 'return Cvar_VariableValue(name);'; mm_more '(by-name)' 43 ;;
			# a reader is its own cvar's alone
			wrongreader) mm_f=vidrules.c; mm_new 'return rm_fx_read(Cvar_VariableValue("r_rt_denoiser"));'; mm_one r_rt_denoiser ;;
			# a rule over values (None in READERS) is no cvar's reader, not even of the one it is about (FIX474)
			rulereader) mm_f=vidrules.c; mm_new 'return rm_fx_full(Cvar_VariableValue("r_metalfx_scale"));'; mm_one r_metalfx_scale ;;
			# through the function that takes the name and returns the value (FIX510)
			valueof) mm_new 'return HeldValue("r_rt_temporal");'; mm_one r_rt_temporal ;;
			valueofname) mm_new 'return HeldValue(name);'; mm_more '(by-name)' 43 ;;
			stale) grep -vF 'HeldValue("r_hdr")' src/client/menu/$mm_f > "${tmp:?}/menu/$mm_f" || :
				mm_pat='menu: videomenu.c reads r_hdr 0 times, menu_exempt says 1: lower its count or strike it off' ;;
			# a cvar and file listed twice (the count one read, as the lines say)
			dupkey) mm_new 'return Cvar_VariableValue("r_rt_sunscale");'
				for dn in 1 2; do printf '%s\n' 'r_rt_sunscale videomenu.c 1 | twice' >> "${tmp:?}/menu-exempt-mut"; done
				mm_pat='menu: a menu_exempt key is listed twice: r_rt_sunscale videomenu.c 1 | twice' ;;
			# the renderer's own reader around the read: passes
			reader) mm_f=vidrules.c; mm_new 'return rm_fx_read(Cvar_VariableValue("r_metalfx"));'; mm_pat="" ;;
			# videomenu.c's r_vsync is set from the cvar, another file's variable of that name is not: passes
			otherfile) mm_f=vidrules.c; mm_new 'return r_vsync->value;'; mm_pat="" ;;
		esac
		if ! rs_menu "${tmp:?}/menu" "${tmp:?}/menu-exempt-mut" "${tmp:?}/menu-mut.out"; then
			bad "the menu-reader check failed to run on the mutant ($mm)"
			continue
		fi
		if cmp -s "src/client/menu/$mm_f" "${tmp:?}/menu/$mm_f"; then
			bad "the menu-reader mutant ($mm) changed nothing"
		elif [ -z "$mm_pat" ]; then
			mm_via=$menu_via0
			[ "$mm" = otherfile ] || mm_via=$((menu_via0 + 1))
			if [ -s "${tmp:?}/menu-mut.out" ] || [ "$(cut -d' ' -f3 "${tmp:?}/rs-menu-stats")" != "$mm_via" ]; then
				cat "${tmp:?}/menu-mut.out"
				bad "the menu-reader control ($mm) is refused, or does not count $mm_via read through a reader"
			else
				menu_ctl=$((menu_ctl + 1))
				[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  menu-reader control %s: passes, %s read through a reader\n' "$mm" "$mm_via"
			fi
		elif [ "$(wc -l < "${tmp:?}/menu-mut.out" | tr -d ' ')" != 1 ]; then
			cat "${tmp:?}/menu-mut.out"
			bad "the menu-reader mutant ($mm) is not refused by its own line alone"
		else
			# shellcheck disable=SC2254 # mm_pat is a pattern
			case $(cat "${tmp:?}/menu-mut.out") in
				$mm_pat) menu_mut=$((menu_mut + 1))
					[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  menu-reader mutant %s: %s\n' "$mm" "$(cat "${tmp:?}/menu-mut.out")" ;;
				*) cat "${tmp:?}/menu-mut.out"
					bad "the menu-reader mutant ($mm) is refused by another line than its own" ;;
			esac
		fi
	done
	rm -rf "${tmp:?}/menu"
	[ "$menu_mut" -eq 17 ] || bad "the menu-reader check refused $menu_mut of its 17 mutants"
	[ "$menu_ctl" -eq 2 ] || bad "the menu-reader check passed $menu_ctl of its 2 controls"
fi
seg 10.29 "; ${menu_stats:-no menu-reader count}, all on menu_exempt's $menu_exempt_n lines, $menu_mut mutants refused, $menu_ctl controls passed"

# (3) FIX419: the readers of common/rm_show_reader.h and common/rm_ab_value.h are called, not written again (rs.py's seam).
# The show reader, in the .c, .h and .m files under src/client/refresh/metal/: no two functions rm_*_show outside common/
# have one body, whatever their parameter is, and none has rm_show_read's; comments, spacing, the parameter's name and the
# name of the RM_*_SHOW_MAX do not count. A function that only calls rm_show_read is one with another when both name one
# maximum. Not seen: a copy spelled another way, and one in the menu, which the parity test holds to the same answers.
# The A/B spec, under src/client/menu/: the character constant '|' is on one line alone, in rtpreset.c (RTP_ValueOk's), and
# no str*, Q_str*, mem* or sscanf call takes Cvar_VariableString("r_rt_ab"), a variable that the same function sets from
# just that, a name ab_spec, or a literal with a '|'. Not seen, among others: a '|' written as a number or held in a
# variable, and the text of r_rt_ab taken through a cvar_t, a cast or a conditional, or handed on under another name.
# Neither passes on nothing: seven show functions, RTP_ValueOk's '|' and one call of rm_ab_* must be read. Mutants: two
# equal bodies of two parameter types, one copy of rm_show_read, one maximum twice, a split by each of strchr, strstr,
# strtok, sscanf, memchr on a variable (var) and a loop, and no rtpreset.c. Controls, which must pass: an rm_*_show with a
# rule of its own (own), a call of rm_ab_bar (bar).
rs_seam() { # <metal dir> <menu dir> <out>
	rm -f "${tmp:?}/rs-seam-stats"
	python3 -I "${tmp:?}/rs.py" seam "$1" "$2" "${tmp:?}/rs-seam-stats" > "$3"
}
seam_mut=0 seam_ctl=0 seam_stats=""
if ! command -v python3 > /dev/null 2>&1; then
	: # reported above
elif ! rs_seam "$rm_dir" src/client/menu "${tmp:?}/seam.out"; then
	bad "the shared-rule check (rs.py seam) failed to run"
elif [ -s "${tmp:?}/seam.out" ]; then
	cat "${tmp:?}/seam.out"
	bad "an rm_*_show function repeats a body, or a menu file splits an r_rt_ab spec by hand (lines above)"
else
	# shellcheck disable=SC2046 # the three counts; a missing or short file leaves zeros, refused below
	set -- $(cat "${tmp:?}/rs-seam-stats" 2> /dev/null || :)
	[ $# -eq 3 ] || { bad "the shared-rule check wrote no statistics (3 counts)"; set -- 0 0 0; }
	seam_stats="$1 show functions, $2 menu files with $3 calls of rm_ab_value.h"
	[ "$1" -ge 7 ] && [ "$3" -ge 1 ] || bad "the shared-rule check read $1 show functions and $3 calls of rm_ab_*, fewer than the 7 and 1 it should"
	sm_show() { # <function(parameter)> <body>: a show function at the end of the mutant's rm_rtao.c
		printf '\nint\n%s\n{\n%s\n}\n' "$1" "$2" >> "${tmp:?}/seam/rm_rtao.c"
	}
	sm_ab() { # <statements>: a function of them at the end of the mutant's vidrules.c
		printf '\nstatic void\nFresh(const char *ab_spec, char *buf)\n{\n\t%s\n}\n' "$1" >> "${tmp:?}/seam-menu/vidrules.c"
	}
	for sm in two one max strchr strstr strtok sscanf var loop unread own bar; do
		rm -rf "${tmp:?}/seam" "${tmp:?}/seam-menu"
		cp -R "$rm_dir" "${tmp:?}/seam"
		cp -R src/client/menu "${tmp:?}/seam-menu"
		sm_pat="seam: vidrules.c looks for a '|' or reads into an r_rt_ab spec on 1 line (*), 0 known: *"
		case $sm in
			# shellcheck disable=SC2016 # no expansion: C text
			two) sm_show 'rm_new_show(float x)' '	return (x < (float)RM_NEW_SHOW_MAX) ? 1 : RM_NEW_SHOW_MAX;'
				sm_show 'rm_newer_show(double x)' '	return (x < (float)RM_NEWER_SHOW_MAX) ? 1 : RM_NEWER_SHOW_MAX; /* a copy */'
				sm_pat="seam: rm_rtao.c:rm_newer_show and rm_rtao.c:rm_new_show have one body: *" ;;
			one) sm_show 'rm_new_show(float x)' '	if (!isfinite(x) || !(x > 0)) { return 0; }
	return (x >= RM_NEW_SHOW_MAX) ? RM_NEW_SHOW_MAX : (int)x;'
				sm_pat="seam: rm_rtao.c:rm_new_show and common/rm_show_reader.h:rm_show_read have one body: *" ;;
			max) sm_show 'rm_new_show(float x)' '	return rm_show_read(x, RM_RTAO_SHOW_MAX);'
				sm_pat="seam: rm_rtao.c:rm_new_show and rm_rtao.c:rm_rtao_show have one body: *" ;;
			strchr) sm_ab "buf[0] = *strchr(ab_spec, '|');" ;;
			strstr) sm_ab 'buf[0] = strstr(ab_spec, "r_rt_water=0") != NULL;' ;;
			strtok) sm_ab 'buf = strtok(buf, "|");' ;;
			sscanf) sm_ab 'sscanf(Cvar_VariableString("r_rt_ab"), "%s", buf);' ;;
			var) sm_ab 'const char *mine = Cvar_VariableString("r_rt_ab"); buf[0] = memchr(mine, 59, 4) != NULL;' ;;
			loop) sm_ab "while (*buf && *buf != '|') { buf++; }" ;;
			unread) rm "${tmp:?}/seam-menu/rtpreset.c"
				sm_pat="seam: rtpreset.c *" ;;
			own) sm_show 'rm_new_show(float x)' '	return x == 3;'; sm_pat="" ;;
			bar) sm_ab 'buf[0] = *rm_ab_bar(ab_spec);'; sm_pat="" ;;
		esac
		if ! rs_seam "${tmp:?}/seam" "${tmp:?}/seam-menu" "${tmp:?}/seam-mut.out"; then
			bad "the shared-rule check failed to run on the mutant ($sm)"
			continue
		fi
		# shellcheck disable=SC2254 # sm_pat is a pattern
		case $(cat "${tmp:?}/seam-mut.out") in
			$sm_pat) if [ -n "$sm_pat" ]; then seam_mut=$((seam_mut + 1)); else seam_ctl=$((seam_ctl + 1)); fi
				[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  shared-rule mutant %s: %s\n' "$sm" "$(cat "${tmp:?}/seam-mut.out")" ;;
			*) cat "${tmp:?}/seam-mut.out"
				bad "the shared-rule check does not answer the mutant ($sm) with its own line, or refuses a control" ;;
		esac
	done
	rm -rf "${tmp:?}/seam" "${tmp:?}/seam-menu"
	[ "$seam_mut" -eq 10 ] && [ "$seam_ctl" -eq 2 ] || bad "the shared-rule check refused $seam_mut of its 10 mutants and passed $seam_ctl of its 2 controls"
fi
seg 10.291 "; ${seam_stats:-no shared-rule count}, $seam_mut mutants refused, $seam_ctl controls passed"

# the effect table (TASK179): tests/metal/rm_rtfx_test.c over rm_rtfx.c and rm_rtgate.c, the order every walk
# takes, each row's switch against the gate's table, and the pipeline rule of rmb_gbuf_pipe3d. fxbuild <dir>
# <out>: the test built over rm_rtfx.c and rm_rtgate.c of <dir> (a scratch copy finds the headers by -I)
fxbuild() {
	# shellcheck disable=SC2086 # flags and fxhost are word lists
	cco $flags $fxhost -I"$rm_dir" -o "$2" tests/metal/rm_rtfx_test.c "$1/rm_rtfx.c" "$1/rm_rtgate.c" -lm
}
rtfx=""
if ! fxbuild "$rm_dir" "${tmp:?}/rm_rtfx_test" > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_rtfx_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rm_rtfx_test" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtfx_test.c failed"
else
	rtfx=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtfx_test: //')
	case $rtfx in *", 0 failed") ;; *) bad "tests/metal/rm_rtfx_test.c printed no result line"; rtfx="";; esac
fi
seg 11 ", effect table ${rtfx:-host test}"
# Scratch mutants the test must fail: two effects swapped in the order; the AO's switch changed in the
# table but not in the gate, then in the gate but not in the table; the raster's surface choice inverted;
# the forward pipeline asked for every pipe but the blended world face's; the AO row's show and post
# entries swapped; the water's frame entry NULL; the post walk emptied; the resolve walk going on past
# the first yes (the AO's resolve called after the shadows' drew); the wanted walk going on past the first yes
# FIX362: the walk of the stage lines emptied, and the water's left out of it
# FIX519: the direct light left out of the walk that asks whether a frame will trace a view
fxh_mutants=0
if [ -n "$rtfx" ]; then
	mkdir "${tmp:?}/fxm"
	if [ "$mskip" != 1 ]; then
	for fxm in order tablesw gatesw surf forward aoswap wframe dirwill postempty resolvego wantedgo wantedbut drawnempty wdrawn; do
		cp "$rm_dir/rm_rtfx.c" "$rm_dir/rm_rtgate.c" "${tmp:?}/fxm/"
		case $fxm in
			order) sed 's/RM_RTFX_DIRECT, RM_RTFX_MODELS, RM_RTFX_SHADOWS, RM_RTFX_AO, RM_RTFX_SUN, RM_RTFX_WATER/RM_RTFX_DIRECT, RM_RTFX_MODELS, RM_RTFX_SHADOWS, RM_RTFX_SUN, RM_RTFX_AO, RM_RTFX_WATER/' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			tablesw) sed 's/"ao", "r_rt_ao"/"ao", "r_rt_ambient"/' "$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			gatesw) sed 's/^	"r_rt_ao",$/	"r_rt_ambient",/' "$rm_dir/rm_rtgate.c" > "${tmp:?}/fxm/rm_rtgate.c" ;;
			surf) sed 's/surf ? RM_RTFX_PIPE_RASTER_SURF : RM_RTFX_PIPE_RASTER;/surf ? RM_RTFX_PIPE_RASTER : RM_RTFX_PIPE_RASTER_SURF;/' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			forward) sed 's/if ((pipe == RM_PIPE_WORLD_TEXC_BLEND) \&\& forward/if ((pipe != RM_PIPE_WORLD_TEXC_BLEND) \&\& forward/' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			aoswap) sed 's/FX(rmb_rtao_fx_trace), FX(rmb_rtao_fx_resolve), FX(rmb_rtao_fx_show), NULL,/FX(rmb_rtao_fx_trace), FX(rmb_rtao_fx_resolve), NULL, FX(rmb_rtao_fx_show),/' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			wframe) sed 's/FX(RM_RTW_Frame)/NULL/' "$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			dirwill) sed 's/FX(RM_RTDir_Will)/NULL/' "$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			postempty) awk '/^rm_rtfx_post\(/ { f = 1 } { print } f && /^\tint k;$/ { print "\n\treturn;"; f = 0 }' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			drawnempty) awk '/^rm_rtfx_drawn\(/ { f = 1 } { print } f && /^\tint k;$/ { print "\n\treturn;"; f = 0 }' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			wdrawn) sed 's/FX(RM_RTW_Drawn)/NULL/' "$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			resolvego) awk '/^rm_rtfx_resolve\(/ { f = 1 } f && /return 1;/ { sub(/return 1;/, "continue;"); f = 0 } { print }' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			wantedbut) sed 's/(rm_rtfx_order\[k\] != id)/(k != id)/' "$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
			wantedgo) awk '/^rm_rtfx_wanted\(/ { f = 1 } f && /^\tint k;$/ { $0 = "\tint k, r = 0;" }
				f && /return 1;/ { sub(/return 1;/, "r = 1;") } f && /return 0;/ { sub(/return 0;/, "return r;") }
				/^}/ { f = 0 } { print }' "$rm_dir/rm_rtfx.c" > "${tmp:?}/fxm/rm_rtfx.c" ;;
		esac
		if cmp -s "$rm_dir/rm_rtfx.c" "${tmp:?}/fxm/rm_rtfx.c" && cmp -s "$rm_dir/rm_rtgate.c" "${tmp:?}/fxm/rm_rtgate.c"; then
			bad "the effect-table mutant ($fxm) changed nothing"
		elif ! fxbuild "${tmp:?}/fxm" "${tmp:?}/fxm/t" > "${tmp:?}/fxm.out" 2>&1; then
			cat "${tmp:?}/fxm.out"
			bad "the effect-table mutant ($fxm) does not compile"
		elif "${tmp:?}/fxm/t" > "${tmp:?}/fxm.out" 2>&1; then
			bad "tests/metal/rm_rtfx_test.c passes the effect-table mutant ($fxm)"
		else
			fxh_mutants=$((fxh_mutants + 1))
		fi
	done
	fi
fi
seg 12 ", $fxh_mutants table mutants refused, no effect outside it in rm_main.c or rmb_gbuf.m"

# who has the light in the air (TASK426): tests/metal/rm_rtairscene_test.c over the scene's file, the map's data, and
# the effect table with the host's stubs for the other effects. The first mutant's walk asks itself and never ends.
airwho_from="rm_rtairscene.c rm_rtdata.c rm_rtfx.c"
airwho_test() { # <dir>: the test over its copies of those files, run; 99: it does not compile
	# shellcheck disable=SC2086 # flags, san and fxhost are word lists
	cco $flags $san $fxhost -I"$rm_dir" -o "${tmp:?}/rm_rtairscene_test" tests/metal/rm_rtairscene_test.c \
		"$1/rm_rtairscene.c" "$1/rm_rtdata.c" "$1/rm_rtfx.c" "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtlights.c" src/common/shared/shared.c \
		-lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_rtairscene_test" > "${tmp:?}/out" 2>&1
}
airwho="" airwho_mut=0
mkdir "${tmp:?}/airwho"
if ! airwho_test "$rm_dir"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtairscene_test.c failed or does not compile"
else
	airwho=$(sed -n 's/^rm_rtairscene_test: //p' "${tmp:?}/out" | tail -n 1)
	case $airwho in *", 0 failed") ;; *) bad "tests/metal/rm_rtairscene_test.c printed no result line"; airwho="";; esac
	if [ "$mskip" != 1 ]; then
	while IFS='@' read -r airwho_f airwho_m; do
		for f in $airwho_from; do cp "$rm_dir/$f" "${tmp:?}/airwho/"; done
		sed "$airwho_m" "$rm_dir/$airwho_f.c" > "${tmp:?}/airwho/$airwho_f.c"
		rc=0
		airwho_test "${tmp:?}/airwho" || rc=$?
		if cmp -s "$rm_dir/$airwho_f.c" "${tmp:?}/airwho/$airwho_f.c" || [ "$rc" = 99 ]; then
			bad "the mutant of who has the air ($airwho_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_rtairscene_test.c passes a mutant ($airwho_m)"
		else
			airwho_mut=$((airwho_mut + 1))
		fi
	done <<'EOT'
rm_rtairscene@s/rm_rtfx_wanted_but(RM_RTFX_AIR))/rm_rtfx_wanted())/
rm_rtairscene@s/rm_rtfx_wanted_but(RM_RTFX_AIR))/0)/
rm_rtairscene@s/mode == RM_PRES_RETRO,/0,/
rm_rtdata@s/(RM_PresentationMode() == RM_PRES_RETRO)/(RM_PresentationMode() != RM_PRES_RTPRIMARY)/
rm_rtdata@s/if (!rtd_say && (RM_PresentationMode/if (0 \&\& (RM_PresentationMode/
EOT
	fi
fi
seg 12.1 "; who has the air ${airwho:-host test}, $airwho_mut mutants refused"

# what the direct light's view is handed over with (TASK433): tests/metal/rm_rtdirscene_test.c over rm_rtdirscene.c
# whole and the real rm_rtdir.c. The mutants: without the tone pass the live light, or the brightness, stays; the
# measures of before the switches went off are kept; nothing is said when the air cannot have the direct light; the
# particles get the brightness of a view before, or the one that the tone pass refused; with the mood (TASK446) an
# explosion, a shot or a laser keeps its whole light, or an explosion or a shot its whole reach, or the mood's strength
# does not count; the glass of a monitor (TASK450) mirrors in a lent view, is handed no brightness, or another strength
# than the setting's
dirsc_test() { # <rm_rtdirscene.c>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags and san are word lists
	cco $flags $san '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -I"$rm_dir/header" -o "${tmp:?}/rm_rtdirscene_test" \
		tests/metal/rm_rtdirscene_test.c "$1" "$rm_dir/rm_rtdir.c" "$rm_dir/rm_rtlights.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rtao.c" \
		"$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
		src/common/shared/shared.c -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_rtdirscene_test" > "${tmp:?}/out" 2>&1
}
dirsc="" dirsc_mut=0
if ! dirsc_test "$rm_dir/rm_rtdirscene.c"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_rtdirscene_test.c failed or does not compile"
else
	dirsc=$(sed -n 's/^rm_rtdirscene_test: //p' "${tmp:?}/out" | tail -n 1)
	case $dirsc in *", 0 failed") ;; *) bad "tests/metal/rm_rtdirscene_test.c printed no result line"; dirsc="";; esac
	if [ "$mskip" != 1 ]; then
	while IFS='~' read -r ds_fn ds_from ds_to; do
		ds_t=$(fn_sub "$rm_dir/rm_rtdirscene.c" "$ds_fn" "$ds_from" "$ds_to" "${tmp:?}/rm_rtdirscene_mut.c")
		sed 's|#include "header/|#include "|' "${tmp:?}/rm_rtdirscene_mut.c" > "${tmp:?}/dirsc.c"
		rc=0
		dirsc_test "${tmp:?}/dirsc.c" || rc=$?
		if [ "$ds_t" != 1 ] || [ "$rc" = 99 ]; then
			cat "${tmp:?}/out"
			bad "the direct light's scene mutant of $ds_fn ($ds_from) does not compile, or its target is there $ds_t times, not once"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_rtdirscene_test.c passes the mutant of $ds_fn ($ds_from -> $ds_to)"
		else
			dirsc_mut=$((dirsc_mut + 1))
		fi
	done <<'EOT'
RM_RTDir_View~		live = 0;~		;
RM_RTDir_View~		adapt = 0;~		;
RM_RTDir_View~RM_RTDir_Measure(0, 0);~;
RM_RTDir_Lend~if (dir_refused)~if (0)
RM_RTDir_Bright~dir_viewed ? dir_bright : 0~dir_bright
RM_RTDir_View~	dir_bright = adapt;~	dir_bright = dir_adapt.k;
RM_RTDir_View~rm_rtdir_live_fire(&dl[k], reach, power~rm_rtdir_live_fire(&dl[k], stretch, power
RM_RTDir_View~rm_rtdir_live_fire(&dl[k], reach, power~rm_rtdir_live_fire(&dl[k], reach, strength
RM_RTDir_View~rm_rtdir_live_dlight(&dl[k], reach, power)~rm_rtdir_live_dlight(&dl[k], stretch, power)
RM_RTDir_View~rm_rtdir_live_dlight(&dl[k], reach, power)~rm_rtdir_live_dlight(&dl[k], reach, strength)
RM_RTDir_View~else if (live || (adapt > 0))~else if (live)
RM_RTDir_View~else if (live || (adapt > 0))~else
RM_RTDir_View~dl[k].color[3] = MTL_RTSHOT;~;
RM_RTDir_View~RM_RTDir_Beams(dl, k, power)~RM_RTDir_Beams(dl, k, strength)
RM_RTDir_Beams~				power, b))~				(power > 0) ? 1.0f : 0.0f, b))
RM_RTDir_View~mtl_mood_mix(1.0f, MTL_MOOD_FLASH_REACH, mood)~MTL_MOOD_FLASH_REACH
RM_RTDir_View~strength * mtl_mood_share(MTL_MOOD_FLASH, mood)~strength * MTL_MOOD_FLASH
RM_RTDir_View~v.sky[3] = RM_RT_HitsModels() ? 1.0f : 0.0f;~v.sky[3] = 1.0f;
RM_RTDir_View~v.sky[3] = RM_RT_HitsModels() ? 1.0f : 0.0f;~;
RM_RTDir_View~rmb_rtdir_set_glass(dir_lent ? 0.0f : RM_Effect(r_rt_glass), (adapt > 0) ? adapt : 1.0f);~rmb_rtdir_set_glass(RM_Effect(r_rt_glass), (adapt > 0) ? adapt : 1.0f);
RM_RTDir_View~rmb_rtdir_set_glass(dir_lent ? 0.0f : RM_Effect(r_rt_glass), (adapt > 0) ? adapt : 1.0f);~rmb_rtdir_set_glass(dir_lent ? 0.0f : RM_Effect(r_rt_glass), 1.0f);
RM_RTDir_View~rmb_rtdir_set_glass(dir_lent ? 0.0f : RM_Effect(r_rt_glass), (adapt > 0) ? adapt : 1.0f);~rmb_rtdir_set_glass(dir_lent ? 0.0f : 1.0f, (adapt > 0) ? adapt : 1.0f);
EOT
	fi
fi
seg 12.2 "; the direct light's view ${dirsc:-host test}, $dirsc_mut mutants refused"

# the preset to table script (TASK195, slice 2): the rows it prints for a fixture preset, compiled
# into rm_rtgate.c as the enhanced overlay, must make rm_pres_value return the preset's values; a
# fixture with a line that is no "set" and one with a name outside the tuning cvars must be refused
pt=scripts/rt/preset-to-table.sh
ptfix=tests/fixtures/rt-preset
if ! "$pt" "$ptfix/good.cfg" --as enhanced > "${tmp:?}/pt.h" 2> "${tmp:?}/pt.err"; then
	cat "${tmp:?}/pt.err"
	bad "$pt refused $ptfix/good.cfg"
elif ! "$pt" "$ptfix/good.cfg" > "${tmp:?}/pt.def" 2>&1 || ! grep -q '^r_rt_ao_range: 128 -> 256$' "${tmp:?}/pt.def"; then
	bad "$pt --as defaults did not list r_rt_ao_range: 128 -> 256 for $ptfix/good.cfg"
else
	ptvals=$(sed -n 's/^set \([A-Za-z0-9_]*\) "\([0-9.]*\)"$/\1=\2/p' "$ptfix/good.cfg")
	# shellcheck disable=SC2086 # flags is a word list; ptvals is name=value pairs without blanks
	if ! cco $flags $fxhost -include "${tmp:?}/pt.h" -o "${tmp:?}/rm_pres_table_test" tests/metal/rm_pres_table_test.c \
		"$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtfx.c" -lm > "${tmp:?}/cc.out" 2>&1; then
		cat "${tmp:?}/cc.out"
		bad "tests/metal/rm_pres_table_test.c does not compile with the rows of $pt"
	elif ! "${tmp:?}/rm_pres_table_test" $ptvals > "${tmp:?}/out" 2>&1; then
		cat "${tmp:?}/out"
		bad "rm_pres_value does not return the preset's values under the rows of $pt"
	fi
fi
# a preset with r_hdr and r_hdr_peak: the overlay must not carry them, the defaults output must
if ! "$pt" "$ptfix/hdr.cfg" --as enhanced > "${tmp:?}/pt.hdr" 2> /dev/null || grep -q 'r_hdr' "${tmp:?}/pt.hdr" ||
	! grep -q 'r_rt_ao_range' "${tmp:?}/pt.hdr"; then
	bad "$pt --as enhanced put r_hdr or r_hdr_peak into the overlay of $ptfix/hdr.cfg"
elif ! "$pt" "$ptfix/hdr.cfg" 2>&1 | grep -q '^r_hdr: 0 -> 1$'; then
	bad "$pt --as defaults did not list r_hdr: 0 -> 1 for $ptfix/hdr.cfg"
fi
# TASK237: every mode's rows name a macro that the shared table (common/rm_pres_table.h) defines
for ptm in enhanced:ENHANCED retro:RETRO raytraced:RTPRIMARY; do
	if ! "$pt" "$ptfix/good.cfg" --as "${ptm%%:*}" > "${tmp:?}/pt.out" 2> /dev/null ||
		! grep -qx "#define RM_PRES_${ptm#*:}_ROWS \\\\" "${tmp:?}/pt.out" ||
		! grep -qx "#define RM_PRES_${ptm#*:}_ROWS \\\\" "$rm_dir/common/rm_pres_table.h"; then
		bad "$pt --as ${ptm%%:*} printed no RM_PRES_${ptm#*:}_ROWS that $rm_dir/common/rm_pres_table.h defines"
	fi
done
for ptbad in badline badname; do
	if "$pt" "$ptfix/$ptbad.cfg" > "${tmp:?}/pt.out" 2>&1; then
		bad "$pt accepted $ptfix/$ptbad.cfg"
	elif ! grep -q "$ptbad.cfg:2: refused" "${tmp:?}/pt.out"; then
		bad "$pt refused $ptfix/$ptbad.cfg without naming its line"
	fi
done

# rtg_names <dir>: name=default for each Cvar_Get("r_rt_ of the directory's .c and .m files, the
# files joined into one line so a call over several lines is seen; a default that is not a
# literal gives the name alone. Sorted, each pair once.
rtg_names() {
	cat "$1"/*.c "$1"/*.m | tr '\n\r' '  ' |
		grep -oE 'Cvar_Get[[:space:]]*\([[:space:]]*"r_rt_[A-Za-z0-9_]*"([[:space:]]*,[[:space:]]*"[^"]*")?' |
		sed -E 's/^Cvar_Get[[:space:]]*\([[:space:]]*"([^"]*)"([[:space:]]*,[[:space:]]*"([^"]*)")?$/\1=\3/; s/=$//; s/ /_/g' |
		sort -u
}
# rtg_table <dir>: 0 when the gate's table classifies every r_rt_* cvar of the directory
rtg_table() {
	names=$(rtg_names "$1") || return 1
	[ -n "$names" ] || { echo "  no Cvar_Get(\"r_rt_ in $1"; return 1; }
	# shellcheck disable=SC2086 # names is a word list of name=default pairs
	"${tmp:?}/rm_rtgate_test" --names $names
}
rtg_mutants=0
if [ -x "${tmp:?}/rm_rtgate_test" ]; then
	if ! rtg_table "$rm_dir" > "${tmp:?}/rtg.out" 2>&1; then
		cat "${tmp:?}/rtg.out"
		bad "an r_rt_* cvar of $rm_dir is not in rm_rtgate.c's table, or a row is stale (see above)"
	fi
	rtg_cvars=$(tail -n 1 "${tmp:?}/rtg.out" | sed 's/^rm_rtgate_test: //; s/ names,.*//')
	mkdir "${tmp:?}/rtgmut"
	rtg_mut=1
	while [ "$rtg_mut" -le 4 ]; do
		rm -f "${tmp:?}"/rtgmut/*
		cp "$rm_dir"/*.c "$rm_dir"/*.m "${tmp:?}/rtgmut/"
		case $rtg_mut in
			1) printf '%s\n' 'static void f(void) { ri.Cvar_Get("r_rt_mutant", "0", CVAR_ARCHIVE); }' > "${tmp:?}/rtgmut/zz_mutant.c" ;;
			2) printf '%s\n' 'static void f(void) { ri.Cvar_Get(' '	"r_rt_mutant", "0", 0); }' > "${tmp:?}/rtgmut/zz_mutant.c" ;;
			3) sed 's/Cvar_Get("r_rt_water_show"/Cvar_Get("x_rt_water_show"/' "$rm_dir/rm_rtwaterscene.c" \
				> "${tmp:?}/rtgmut/rm_rtwaterscene.c" ;;
			4) sed 's/Cvar_Get("r_rt_ao", "0"/Cvar_Get("r_rt_ao", "1"/' "$rm_dir/rm_rtaoscene.c" > "${tmp:?}/rtgmut/rm_rtaoscene.c" ;;
		esac
		if cmp -s "$rm_dir/rm_rtwaterscene.c" "${tmp:?}/rtgmut/rm_rtwaterscene.c" &&
			cmp -s "$rm_dir/rm_rtaoscene.c" "${tmp:?}/rtgmut/rm_rtaoscene.c" && [ ! -f "${tmp:?}/rtgmut/zz_mutant.c" ]; then
			bad "the cvar-table mutant $rtg_mut changed nothing"
		elif rtg_table "${tmp:?}/rtgmut" > "${tmp:?}/rtgmut.out" 2>&1; then
			cat "${tmp:?}/rtgmut.out"
			bad "the cvar-table check passes mutant $rtg_mut"
		else
			rtg_mutants=$((rtg_mutants + 1))
		fi
		rtg_mut=$((rtg_mut + 1))
	done
fi
seg 15 ", ${rtg_cvars:-no} r_rt_* cvars classified, $rtg_mutants table mutants refused"

# strip <file>: the file with its comments and the contents of its string and
# character literals blanked, its line numbers kept (for the code-only patterns)
strip() {
	awk '
	BEGIN { st = 0; q = sprintf("%c", 39); bs = sprintf("%c", 92) }   # st: 0 code, 1 block comment, 2 string, 3 char
	{
		out = ""; n = length($0); i = 1
		while (i <= n) {
			c = substr($0, i, 1); d = substr($0, i, 2)
			if (st == 1) {
				if (d == "*/") { st = 0; out = out "  "; i += 2 } else { out = out " "; i++ }
				continue
			}
			if (st >= 2) {
				if (c == bs) { out = out "  "; i += 2; continue }
				if ((st == 2 && c == "\"") || (st == 3 && c == q)) { st = 0; out = out c } else { out = out " " }
				i++; continue
			}
			if (d == "/*") { st = 1; out = out "  "; i += 2; continue }
			if (d == "//") { break }
			if (c == "\"") { st = 2 } else if (c == q) { st = 3 }
			out = out c; i++
		}
		# a literal ends with its line, unless the line ends in a backslash (spliced
		# to the next one before the literal is read); clang splices a backslash
		# followed by blanks or a CR before the newline as well
		t = $0; sub(/[ \t\r]+$/, "", t)
		if (st >= 2 && substr(t, length(t), 1) != bs) { st = 0 }
		print out
	}' "$1"
}

# (c) the vocabulary check of one directory: prints what it found, 1 on a finding or a
# tool error. A gl[A-Z] call and a GL_ identifier are looked for in code only, outside
# comments and string literals (N2 copies gl1's gl_texturemode value strings, "GL_NEAREST"
# and the rest, as literals); the two includes are looked for in the raw text.
vgrep() { # <pattern> <file to search> <file to name>
	rc=0
	grep -nE "$1" "$2" > "${tmp:?}/vocab.out" 2>&1 || rc=$?
	case $rc in
		0) sed "s|^|  $3:|" "${tmp:?}/vocab.out"; return 2 ;;
		1) return 0 ;;
		*) echo "  grep failed ($rc) on $3"; return 1 ;;
	esac
}
# The causes found go into $causes (the summary line names them): vocab runs in this
# shell, its output redirected, not in a subshell.
cause() {
	case " $causes " in *" $1 "*) ;; *) causes="${causes:+$causes }$1" ;; esac
	found=1
}
vocab() {
	d=$1 found=0 causes=""
	if [ -L "$d" ] || [ ! -d "$d" ]; then
		echo "  $d is not a directory (or is a symbolic link)"
		return 1
	fi
	links=$(find "$d" -type l -print) || { echo "  find failed on $d"; return 1; }
	if [ -n "$links" ]; then
		printf '  symbolic link: %s\n' $links
		cause symlink
	fi
	files=$(find "$d" -type f -print) || { echo "  find failed on $d"; return 1; }
	for f in $files; do
		# the scanned kinds; any other file (.mm, .cpp, .inc, ...) fails the check, but
		# Finder's .DS_Store, which nothing compiles (an include of it is refused below)
		case $f in
			*.c|*.h|*.m|*.metal) ;;
			*/.DS_Store) continue ;;
			*) echo "  $f: not a scanned kind of file (.c .h .m .metal)"; cause unscanned; continue ;;
		esac
		strip "$f" > "${tmp:?}/vocab.code" || { echo "  awk failed on $f"; return 1; }
		for pat in '(^|[^A-Za-z0-9_])gl[A-Z][A-Za-z0-9_]*[[:space:]]*\(' '(^|[^A-Za-z0-9_])GL_[A-Za-z0-9_]'; do
			r=0; vgrep "$pat" "${tmp:?}/vocab.code" "$f" || r=$?
			case $r in 0) ;; 2) cause opengl ;; *) return 1 ;; esac
		done
		for pat in '#[[:space:]]*(include|import)[[:space:]]*<OpenGL/' \
			'#[[:space:]]*(include|import)[[:space:]]*[<"]([^>"]*/)?gl1/' \
			'#[[:space:]]*(include|import)[[:space:]]*[<"]([^>"]*/)?[.]DS_Store[>"]'; do
			r=0; vgrep "$pat" "$f" "$f" || r=$?
			case $r in 0) ;; 2) cause opengl ;; *) return 1 ;; esac
		done
	done
	return $found
}

# the mutants: each must fail the check; the clean file must pass it. Clean: GL_ and gl
# calls inside comments and string literals, lower-case gl_ in code.
mkdir "${tmp:?}/mut"
printf '%s\n' '/* glClear(GL_COLOR_BUFFER_BIT) in a comment' '   over two lines GL_ONE */' \
	'int rm_glossary, gl_texturemode;' \
	'static const char *modes[] = { "GL_NEAREST", "GL_LINEAR_MIPMAP_LINEAR", "a \" GL_X" };' \
	"char q = '\"'; // GL_RGBA glFinish() after a line comment" 'const char *s = "glClear(";' \
	"char e = '\\\\'; const char *t = \"GL_ZERO\";" > "${tmp:?}/mut/clean.c"
for e in h m metal; do
	cp "${tmp:?}/mut/clean.c" "${tmp:?}/mut/clean.$e"
done
vocab "${tmp:?}/mut" > "${tmp:?}/mut.out" || { cat "${tmp:?}/mut.out"; bad "the vocabulary check fails a clean file"; }
# Each text mutant is written once per scanned kind of file (@NL@ is a line break):
# a literal continued over a line by a backslash, and one left open at the end of its
# line, are followed by code. Then a symbolic link and a file of an unscanned kind.
mutants=0
mutant() { # <label> [<cause>]: the check must fail the directory mut/, naming <cause>
	[ "$mskip" != 1 ] || return 0
	if vocab "${tmp:?}/mut" > "${tmp:?}/mut.out"; then
		bad "the vocabulary check passes a mutant ($1)"
	elif [ "$causes" != "${2:-opengl}" ]; then
		bad "the vocabulary check names \"$causes\", not \"${2:-opengl}\", for a mutant ($1)"
	else
		mutants=$((mutants + 1))
	fi
}
fresh() {
	rm -rf "${tmp:?}/mut"
	mkdir "${tmp:?}/mut"
	cp "${tmp:?}/probe.c" "${tmp:?}/mut/ok.c"
}
for m in 'glClear(0);' 'x = glGetError ();' 'int y = GL_RGBA;' 'f("GL_NEAREST", GL_LINEAR);' \
	'/* a comment */ int z = GL_ONE; /* ends */' 'char *s = "a\"b"; int w = GL_ZERO;' \
	"char c = '\"'; int v = GL_ONE;" \
	'static const char *rm_s = "abc\@NL@def"; static int rm_x = GL_RGBA;' \
	'static const char *rm_s = "abc\ @NL@def"; static int rm_x = GL_RGBA;' \
	'static const char *rm_s = "abc\@CR@@NL@def"; static int rm_x = GL_RGBA;@CR@' \
	'const char *rm_u = "abc@NL@int rm_v = GL_ONE;' \
	'#include <OpenGL/gl.h>' '#import <OpenGL/gl3.h>' '#include "../gl1/header/local.h"' \
	'#include <gl1/gl1.h>' '#import "gl1/x.h"' '#include ".DS_Store"'; do
	for e in c h m metal; do
		fresh
		printf '%s\n' "$m" | awk '{ gsub(/@CR@/, "\r"); gsub(/@NL@/, "\n"); print }' > "${tmp:?}/mut/m.$e"
		mutant "$m in m.$e"
	done
done
fresh
ln -s "$PWD/tests/metal/rm_host_ref.c" "${tmp:?}/mut/hidden.c"
mutant "a symbolic link" symlink
for e in mm cpp inc; do
	fresh
	printf '%s\n' '#include <OpenGL/gl.h>' > "${tmp:?}/mut/m.$e"
	mutant "an unscanned m.$e" unscanned
done
# Finder's .DS_Store is not judged: beside a clean file it passes
fresh
printf 'Bud1 GL_RGBA glClear(\n' > "${tmp:?}/mut/.DS_Store"
vocab "${tmp:?}/mut" > "${tmp:?}/mut.out" || { cat "${tmp:?}/mut.out"; bad "the vocabulary check fails a .DS_Store"; }
# a tool error fails it too: a missing directory, and a grep that exits 2
if vocab "${tmp:?}/no-such-dir" > "${tmp:?}/mut.out"; then
	bad "the vocabulary check passes a missing directory"
fi
fresh
mkdir "${tmp:?}/stub"
printf '#!/bin/sh\nexit 2\n' > "${tmp:?}/stub/grep"
chmod +x "${tmp:?}/stub/grep"
if (PATH="${tmp:?}/stub:$PATH"; vocab "${tmp:?}/mut" > "${tmp:?}/mut.out"); then
	bad "the vocabulary check passes when grep fails"
fi

if ! vocab "$rm_dir" > "${tmp:?}/vocab.tree"; then
	cat "${tmp:?}/vocab.tree"
	bad "$rm_dir fails the vocabulary check (${causes:-a tool error}; opengl: OpenGL vocabulary, symlink: a symbolic link, unscanned: a file of another kind)"
fi
seg 16 "; $mutants vocabulary mutants refused"

# (d) the flush points. flushed <file> <function> <call>: 0 when the function is
# defined in the file (its name at the start of a line, its body up to the next
# "}" in column 0) and calls RM_Flush2D(); as a statement, outside comments and
# string literals, before the first <call> in that body; 1 otherwise.
flushed() {
	strip "$1" > "${tmp:?}/flush.code" || return 1
	awk -v fn="$2" -v call="$3" '
		$0 ~ "^" fn "\\(" { body = 1; found = 1; next }
		body && /^}/ { body = 0 }
		body && !fl && $0 ~ /^[ \t]*RM_Flush2D\(\);/ { fl = NR }
		body && !at && index($0, call) { at = NR }
		END { exit !found ? 2 : (fl && at && fl < at) ? 0 : 1 }' "${tmp:?}/flush.code"
}
# flush_mutant <kind> <file> <function> <call>: the file with that flush point broken
flush_mutant() {
	case $1 in
		removed) awk -v fn="$3" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && /^[ \t]*RM_Flush2D\(\);/ { next } { print }' "$2" ;;
		commented) awk -v fn="$3" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && /^[ \t]*RM_Flush2D\(\);/ { sub(/RM_Flush2D\(\);/, "/* RM_Flush2D(); */") } { print }' "$2" ;;
		moved) awk -v fn="$3" -v call="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && held == "" && !done && /^[ \t]*RM_Flush2D\(\);/ { held = $0; done = 1; next }
			{ print } b && held != "" && index($0, call) { print held; held = "" }' "$2" ;;
		renamed) sed "s/^$3(/$3_old(/" "$2" ;;
	esac
}
flush_mutants=0
if [ "$mskip" != 1 ]; then
for point in "rm_main.c RI_RenderFrame rmb_pass_3d(" "rm_main.c RI_EndFrame rmb_frame_end(" \
	"rm_misc.c R_ScreenShot rmb_read(" "rm_draw.c RDraw_Fill rmb_draw_2d("; do
	# shellcheck disable=SC2086 # three words: file, function, call
	set -- $point
	f=$rm_dir/$1 fn=$2 call=$3
	rc=0
	flushed "$f" "$fn" "$call" || rc=$?
	if [ "$rc" = 2 ]; then
		bad "function $fn not found in $f"
		continue
	elif [ "$rc" != 0 ]; then
		bad "$f: $fn does not call RM_Flush2D() before $call: what was queued before would be drawn over it"
		continue
	fi
	for m in removed commented moved renamed; do
		flush_mutant "$m" "$f" "$fn" "$call" > "${tmp:?}/flush-mutant.c"
		# the renamed function is "not found" (2), the others "no flush before the call" (1)
		case $m in renamed) want=2 ;; *) want=1 ;; esac
		rc=0
		flushed "${tmp:?}/flush-mutant.c" "$fn" "$call" || rc=$?
		if cmp -s "$f" "${tmp:?}/flush-mutant.c"; then
			bad "the flush-point mutant ($m) of $fn changed nothing"
		elif [ "$rc" = 0 ]; then
			bad "the flush-point check passes a mutant of $fn (the flush $m)"
		elif [ "$rc" != "$want" ]; then
			bad "the flush-point check gives status $rc, not $want, for a mutant of $fn ($m)"
		else
			flush_mutants=$((flush_mutants + 1))
		fi
	done
done
fi
seg 17 "; 4 flush points, $flush_mutants flush mutants refused"

# (l) FIX367 (AR-01 of docs/reviews/2026-12-13-window-7820a730.md): the ray-traced effects have one render-stage
# pass, rmb_rt_stage_pass of rmb_rt.m. The rules run over the glob rmb_rt*.m, so a new file is counted from its
# first line. Comments and literals are blanked (rmb_rt.m's second "supportsRaytracingFromRender" is its
# message) and the lines joined, so a line break, a tab or a blank hides nothing.
# The ways to spell a second pass, and the rule that refuses each:
#   pass  the class named: [MTLRenderPassDescriptor renderPassDescriptor], [[MTLRenderPassDescriptor alloc] init],
#         new, .new, a variable, parameter or cast of that type (today 2: the variable and the one that makes it)
#   open  a descriptor from another file, as an id, or of a class looked up by name: the encoder opened with it
#         ([cmd renderCommandEncoderWithDescriptor:], the parallel one, rmb_frame_open_pass)
#   test  the device asked, or the caps' copy of its answer (raytracing_render)
#   ran   .ran or ->ran assigned, also by |= and the like or in an initializer
# Not seen: a pass opened by a function or macro of a file outside the glob, or by a selector made from a string;
# the device asked through a key string, or by a function elsewhere; ran written through a pointer, memset, ++ or
# a whole struct, or in parentheses ((stage.ran) = 1); a backslash line continuation inside a name or before the =;
# and a "ran" flag of another name, which is refused only by the pass it needs.
only_rule() { # <rule>: its pattern, where it may be and how often, and what it is
	case $1 in
		pass) or_pat='MTL4?RenderPassDescriptor' or_want='rmb_rt.m:2' or_what='a render pass descriptor' ;;
		open) or_pat='[rR]enderCommandEncoderWithDescriptor|rmb_frame_open_pass' or_want='rmb_rt.m:1' or_what='a render pass opened' ;;
		test) or_pat='supportsRaytracingFromRender|raytracing_render' or_want='rmb_rt.m:1' or_what='the render-stage device test' ;;
		ran) or_pat='(\.|->)[[:space:]]*ran[[:space:]]*([-+*/%&|^]|<<|>>)?=([^=]|$)' or_what='what ran, written'
			or_want='rmb_rt.m:4 rmb_rtao.m:2 rmb_rtshadow.m:2 rmb_rtsun.m:1 rmb_rtwater.m:1' ;;
	esac
}
only_code() { # <file> <out>: its code on one line
	strip "$1" > "${tmp:?}/only.code" && tr '\n' ' ' < "${tmp:?}/only.code" > "$2"
}
only_in() { # <directory of only_code's files>: a line for each rule that is broken; all are where no file is
	LC_ALL=C
	export LC_ALL
	for or in pass open test ran; do
		only_rule "$or"
		or_got=
		for or_f in "$1"/rmb_rt*.m; do
			[ -f "$or_f" ] || continue
			or_n=$(grep -oE -e "$or_pat" "$or_f" | wc -l | tr -d ' ')
			[ "$or_n" = 0 ] || or_got="$or_got ${or_f##*/}:$or_n"
		done
		[ "${or_got# }" = "$or_want" ] || echo "$or: $or_what is in${or_got:- no file}, not in $or_want alone"
	done
}
only_mut=0
or_d=${tmp:?}/only
mkdir "$or_d" "${tmp:?}/only.none"
for f in "$rm_dir"/rmb_rt*.m; do
	[ -f "$f" ] || continue
	only_code "$f" "$or_d/${f##*/}" || bad "$f: its code could not be read for the render-stage rules"
done
or_out=$(only_in "$or_d")
if [ -n "$or_out" ]; then
	bad "rmb_rt*.m: the render stage has one pass, one device test and counted writes of what ran (docs/runbook/FIX367.md): $or_out"
elif [ "$(only_in "${tmp:?}/only.none" | wc -l | tr -d ' ')" != 4 ]; then
	bad "the render-stage rules pass a directory without a file rmb_rt*.m"
elif [ "$mskip" != 1 ]; then
	# each rule's fault in rmb_rtdir.m, behind a line that is there once, and in another spelling in a new file; "none" is no fault
	or_at='	rmb_rtdir_show(io->enc);'
	[ "$(grep -cxF "$or_at" "$rm_dir/rmb_rtdir.m")" = 1 ] || bad "rmb_rtdir.m: the render-stage mutants' line is not there once: $or_at"
	for m in pass:dir pass:new open:dir open:new test:dir test:new ran:dir ran:new none:new; do
		case $m in
			pass:dir) or_t='MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];' or_n=2 ;;
			pass:new) or_t='id rp = [[ MTLRenderPassDescriptor\n\talloc] init];' or_n=1 ;;
			open:dir) or_t='id re = [cmd renderCommandEncoderWithDescriptor:rmb_gbuf_rp()];' or_n=1 ;;
			open:new) or_t='re = rmb_frame_open_pass(rmb_gbuf_rp(),\n\t\t0, 0, 0);' or_n=1 ;;
			test:dir) or_t='if (!rmb_device.supportsRaytracingFromRender) { refused = 1; }' or_n=1 ;;
			test:new) or_t='refused = !caps->raytracing_render;' or_n=1 ;;
			ran:dir) or_t='stage.ran = RM_RTG_STAGE_RENDER;' or_n=1 ;;
			ran:new) or_t='s->ran\n\t\t= RM_RTG_STAGE_RENDER;' or_n=1 ;;
			none:new) or_t='/* MTLRenderPassDescriptor, stage.ran = 1 */ if (s->ran == 1) puts("supportsRaytracingFromRender");' or_n=0 ;;
		esac
		or_f=rmb_rt${m#*:}.m
		if [ "$or_f" = rmb_rtdir.m ]; then
			awk -v at="$or_at" -v t="$or_t" '{ print } $0 == at { print "\t" t }' "$rm_dir/$or_f" > "${tmp:?}/only.m"
		else
			printf 'void\nrmb_rtnew_trace(void)\n{\n\t%b\n}\n' "$or_t" > "${tmp:?}/only.m"
		fi
		only_code "${tmp:?}/only.m" "$or_d/$or_f" || bad "the render-stage mutant ($m) could not be read"
		or_out=$(only_in "$or_d")
		# its own rule's line and no other, with the file and the count in it
		case "$m $(printf '%s\n' "$or_out" | wc -l | tr -d ' ') $or_out " in
			"none:new 1  ") ;;
			"$m 1 ${m%:*}: "*" $or_f:$or_n"[,\ ]*) only_mut=$((only_mut + 1))
				[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  render-stage mutant %s: refused (%s)\n' "$m" "$or_out" ;;
			*) bad "the render-stage rules say \"$or_out\" of the mutant $m, not its own rule's line with $or_f:$or_n" ;;
		esac
		rm -f "$or_d/$or_f"
		[ "$or_f" != rmb_rtdir.m ] || only_code "$rm_dir/$or_f" "$or_d/$or_f"
	done
	[ "$only_mut" -eq 8 ] || bad "the render-stage rules refused $only_mut of their 8 mutants"
fi
seg 17.5 "; 4 rules of the one render-stage pass over rmb_rt*.m, $only_mut mutants refused"

# (g) the ray-tracing gate's call seats in rm_main.c (TASK60). seated <file>: after comments and
# string literals are stripped, prints the broken rules, one word each, and returns 1 if any; 2 when
# RI_Init or RI_BeginFrame is not defined in the file (its name at the start of a line, its body up
# to the next "}" in column 0); 0 otherwise. The rules:
#   frame    RI_BeginFrame's first statement, after its declarations and a "(void)<name>;", is
#            RM_RTG_Frame(); (RM_RTG_Init calls it too, so a removal still links)
#   rtinit   RI_Init calls RM_RT_Init(&rtcaps); before ri.Vid_MenuInit(
#   rtginit  RI_Init calls RM_RTG_Init(); after its RM_RT_Init( and before ri.Vid_MenuInit(
#   rtflag   RI_Init sets rtcaps.raytracing = rm_rtg_traces(&rm_rtg); after its rm_rtg_decide( and before
#            RM_RT_Init(&rtcaps); (without it rtcaps is a copy of caps and the scenes skip the gate)
#   rawcaps  no *_Init( of the file takes the raw &caps, other than RM_FX_Init: the MetalFX scalers
#            trace nothing and RM_FX_Init reads only caps.families and caps.device; every scene that traces takes
#            rtcaps, whose raytracing is the gate's answer
seated() {
	strip "$1" > "${tmp:?}/seat.code" || return 1
	awk '
		{
			line = $0
			while (match(line, /[A-Za-z_][A-Za-z0-9_]*_Init[ \t]*\([ \t]*&[ \t]*caps[ \t]*[,)]/)) {
				name = substr(line, RSTART, RLENGTH); sub(/[ \t]*\(.*/, "", name)
				if (name != "RM_FX_Init") raw = 1
				line = substr(line, RSTART + RLENGTH)
			}
		}
		/^RI_BeginFrame\(/ { bf = 1; bfound = 1; next }
		/^RI_Init\(/ { ri = 1; ifound = 1; next }
		(bf || ri) && /^}/ { bf = 0; ri = 0 }
		bf && !first {
			if ($0 ~ /^[ \t]*$/ || $0 ~ /^[ \t]*[{][ \t]*$/) next
			if ($0 ~ /^[ \t]*\(void\)[ \t]*[A-Za-z_][A-Za-z0-9_]*[ \t]*;[ \t]*$/) next
			if ($0 !~ /^[ \t]*(return|goto|else|case|do)[^A-Za-z0-9_]/ &&
				$0 ~ /^[ \t]*([A-Za-z_][A-Za-z0-9_]*[ \t]+)+[*]*[A-Za-z_][A-Za-z0-9_]*[ \t]*(=|;|,|\[)/) next
			first = 1
			if ($0 ~ /^[ \t]*RM_RTG_Frame\(\);[ \t]*$/) frame = 1
		}
		ri && !dec && /rm_rtg_decide[ \t]*\(/ { dec = NR }
		ri && !asg && /^[ \t]*rtcaps[.]raytracing[ \t]*=[ \t]*rm_rtg_traces[ \t]*\([ \t]*&[ \t]*rm_rtg[ \t]*\)[ \t]*;/ { asg = NR }
		ri && !rt && /^[ \t]*RM_RT_Init\(&rtcaps\);/ { rt = NR }
		ri && !rta && /^[ \t]*RM_RT_Init\(/ { rta = NR }
		ri && rta && !rtg && /^[ \t]*RM_RTG_Init\(\);/ { rtg = NR }
		ri && !menu && index($0, "ri.Vid_MenuInit(") { menu = NR }
		END {
			if (!bfound || !ifound) exit 2
			out = ""
			if (!frame) out = out " frame"
			if (!rt || !menu || rt > menu) out = out " rtinit"
			if (!rtg || !menu || rtg > menu) out = out " rtginit"
			if (!asg || !dec || !rt || asg < dec || asg > rt) out = out " rtflag"
			if (raw) out = out " rawcaps"
			if (out != "") { print substr(out, 2); exit 1 }
			exit 0
		}' "${tmp:?}/seat.code"
}
# seat_mutant <kind> <file>: the file with one seat broken
seat_mutant() {
	case $1 in
		noframe) awk '/^RI_BeginFrame\(/ { b = 1 } b && /^}/ { b = 0 }
			b && /^[ \t]*RM_RTG_Frame\(\);/ { next } { print }' "$2" ;;
		framelate) awk '/^RI_BeginFrame\(/ { b = 1 } b && /^}/ { b = 0 }
			b && held == "" && !done && /^[ \t]*RM_RTG_Frame\(\);/ { held = $0; done = 1; next }
			{ print } b && held != "" && /;[ \t]*$/ { print held; held = "" }' "$2" ;;
		rawrt) sed 's/RM_RT_Init(&rtcaps);/RM_RT_Init(\&caps);/' "$2" ;;
		nortg) awk '/^RI_Init\(/ { b = 1 } b && /^}/ { b = 0 }
			b && /^[ \t]*RM_RTG_Init\(\);/ { next } { print }' "$2" ;;
		rtglate) awk '/^RI_Init\(/ { b = 1 } b && /^}/ { b = 0 }
			b && held == "" && !done && /^[ \t]*RM_RTG_Init\(\);/ { held = $0; done = 1; next }
			{ print } b && held != "" && index($0, "ri.Vid_MenuInit(") { print held; held = "" }' "$2" ;;
		noflag) awk '/^RI_Init\(/ { b = 1 } b && /^}/ { b = 0 }
			b && /^[ \t]*rtcaps[.]raytracing[ \t]*=/ { next } { print }' "$2" ;;
		flaglate) awk '/^RI_Init\(/ { b = 1 } b && /^}/ { b = 0 }
			b && held == "" && !done && /^[ \t]*rtcaps[.]raytracing[ \t]*=/ { held = $0; done = 1; next }
			{ print } b && held != "" && /^[ \t]*RM_RT_Init\(&rtcaps\);/ { print held; held = "" }' "$2" ;;
		flagraw) sed 's/^\([[:space:]]*rtcaps[.]raytracing[[:space:]]*=[[:space:]]*\)rm_rtg_traces([^;]*);/\1caps.raytracing;/' "$2" ;;
		rawother) awk '{ print } /^[ \t]*RM_FX_Init\(&caps\);/ { print "\tRM_SUN_Init(&caps);" }' "$2" ;;
		renamedframe) sed 's/^RI_BeginFrame(/RI_BeginFrame_old(/' "$2" ;;
		renamedinit) sed 's/^RI_Init(/RI_Init_old(/' "$2" ;;
	esac
}
seat_main=$rm_dir/rm_main.c
seat_mutants=0
rc=0
seated "$seat_main" > "${tmp:?}/seat.out" || rc=$?
if [ "$rc" = 2 ]; then
	bad "RI_Init or RI_BeginFrame not found in $seat_main"
elif [ "$rc" != 0 ]; then
	bad "$seat_main: the ray-tracing gate's call seats are broken ($(cat "${tmp:?}/seat.out"); frame: RM_RTG_Frame(); first in RI_BeginFrame, rtinit: RM_RT_Init(&rtcaps); in RI_Init, rtginit: RM_RTG_Init(); after it, rtflag: rtcaps.raytracing = rm_rtg_traces(&rm_rtg); between rm_rtg_decide and RM_RT_Init, rawcaps: an *_Init(&caps) other than RM_FX_Init)"
else
	if [ "$mskip" != 1 ]; then
	for m in noframe framelate rawrt nortg rtglate noflag flaglate flagraw rawother renamedframe renamedinit; do
		# a renamed function is "not found" (2), the others name the rules they break (1)
		case $m in
			noframe|framelate) want=frame ;;
			rawrt) want="rtinit rtflag rawcaps" ;;
			nortg|rtglate) want=rtginit ;;
			noflag|flaglate|flagraw) want=rtflag ;;
			rawother) want=rawcaps ;;
			*) want="" ;;
		esac
		seat_mutant "$m" "$seat_main" > "${tmp:?}/seat-mutant.c"
		rc=0
		seated "${tmp:?}/seat-mutant.c" > "${tmp:?}/seat.out" || rc=$?
		got=$(cat "${tmp:?}/seat.out")
		if cmp -s "$seat_main" "${tmp:?}/seat-mutant.c"; then
			bad "the seat mutant ($m) of $seat_main changed nothing"
		elif [ "$rc" = 0 ]; then
			bad "the seat check passes a mutant of $seat_main ($m)"
		elif [ -z "$want" ] && [ "$rc" != 2 ]; then
			bad "the seat check gives status $rc, not 2, for a mutant of $seat_main ($m)"
		elif [ -n "$want" ] && { [ "$rc" != 1 ] || [ "$got" != "$want" ]; }; then
			bad "the seat check names \"$got\" (status $rc), not \"$want\", for a mutant of $seat_main ($m)"
		else
			seat_mutants=$((seat_mutants + 1))
		fi
	done
	fi
fi
seg 19 "; 5 gate-seat rules, $seat_mutants seat mutants refused"

# (e) the kernels call the helpers their host tests drive. kcalls <file> <kernel> <helper>: 0 when
# the kernel is defined in the file (its name at the start of a line, its body up to the next "}" in
# column 0) and its body, outside comments and string literals, calls <helper>( ; 1 otherwise.
kcalls() {
	strip "$1" | deadif > "${tmp:?}/kcalls.code" || return 1
	awk -v fn="$2" -v h="$3" '
		$0 ~ "^" fn "\\(" { body = 1; found = 1 }
		body && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { hit = 1 }
		body && /^}/ { body = 0 }
		END { exit !found ? 2 : hit ? 0 : 1 }' "${tmp:?}/kcalls.code"
}
# deadif: stdin to stdout, the lines of dead preprocessor branches blanked (so a call there is no
# call): the part of an "#if 0" before its "#else" (the "#else" part is live), the "#else" part of an
# "#if 1", whatever the nesting; directive lines are blanked too, the line count is kept. The forms
# evaluated are "#if 0", "#if 1", "#if (0)" and "#if (1)" (blanks optional, so "#if(0)" too); every
# other condition ("#if X", "#if defined(X)", "#ifdef", "#ifndef", "#elif", "#if 00", "#if false")
# is taken as live on both branches, so a call kept there counts (the check cannot tell it is dead),
# and a live call is never refused for it. Every "#if" form, "#if(" included, opens a level, so each
# "#endif" closes its own.
deadif() {
	awk '
	function dead(   i) { for (i = 1; i <= depth; i++) if (off[i]) return 1; return 0 }
	{
		line = $0
		if (line ~ /^[ \t]*#[ \t]*if([^A-Za-z0-9_]|$)|^[ \t]*#[ \t]*if(n?def)[ \t]/) {
			depth++; kind[depth] = 2; off[depth] = 0
			if (line ~ /^[ \t]*#[ \t]*if([ \t]+0|[ \t]*\([ \t]*0[ \t]*\))[ \t]*$/) { kind[depth] = 0; off[depth] = 1 }
			else if (line ~ /^[ \t]*#[ \t]*if([ \t]+1|[ \t]*\([ \t]*1[ \t]*\))[ \t]*$/) { kind[depth] = 1 }
			print ""; next
		}
		if (line ~ /^[ \t]*#[ \t]*else/) {
			if (depth > 0) { if (kind[depth] == 0) off[depth] = 0; else if (kind[depth] == 1) off[depth] = 1 }
			print ""; next
		}
		if (line ~ /^[ \t]*#[ \t]*elif/) { if (depth > 0) off[depth] = 0; print ""; next }
		if (line ~ /^[ \t]*#[ \t]*endif/) { if (depth > 0) depth--; print ""; next }
		if (dead()) { print ""; next }
		print line
	}'
}
# kcall_mutant <kind> <file> <kernel> <helper>: the file with that call broken
kcall_mutant() {
	case $1 in
		renamed) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b { gsub(h "[ \t]*\\(", h "_x(") } { print }' "$2" ;;
		commented) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b { gsub(h "[ \t]*\\(", "/* & */ 0 * (") } { print }' "$2" ;;
		elsewhere) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b { gsub(h "[ \t]*\\(", h "_x(") } { print }
			END { print "static int kcall_elsewhere(void) { return " h "(0); }" }' "$2" ;;
		renamedkernel) sed "s/^$3(/$3_old(/" "$2" ;;
		deadcode) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { print "#if 0"; print; print "#else"; print "#endif"; next } { print }' "$2" ;;
		liveelse) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { print "#if 0"; print; print "#else"; print; print "#endif"; next } { print }' "$2" ;;
		deadnested) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { print "#if 0"; print "#ifdef X"; print "#endif"; print; print "#endif"; next } { print }' "$2" ;;
		deadnestedparen) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { print "#if 0"; print "#if(X)"; print "#endif"; print; print "#endif"; next } { print }' "$2" ;;
		deadparen) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { print "#if (0)"; print; print "#else"; print "#endif"; next } { print }' "$2" ;;
		deadparen2) awk -v fn="$3" -v h="$4" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
			b && $0 ~ "(^|[^A-Za-z0-9_])" h "[ \t]*\\(" { print "#if(1)"; print "#else"; print; print "#endif"; next } { print }' "$2" ;;
		joined) awk -v fn="$3" '
			held != "" { if (index($0, fn "(") == 1) { print held " " $0 } else { print held; print } held = ""; next }
			/^kernel void$/ || /^(static|fragment|RM_RTW_SHARED|RM_RTSUN_SHARED) [a-z0-9_]+$/ { held = $0; next }
			{ print }' "$2" ;;
	esac
}
kcall_mutants=0 kcall_pairs=0
if [ "$mskip" != 1 ]; then
for pair in "rm_rtwater.metal rm_rtw_ss_px mtl_rtw_ss_next" "rm_rtwater.metal rm_rtw_ss_px mtl_rtw_choose" \
	"rm_rtwater.metal rm_rtw_ws_px mtl_rtw_ws_next" "rm_rtwater.metal rm_rtw_ws_px mtl_rtw_choose_ws" \
	"rm_rtwater.metal rm_rtw_ss_at mtl_rtw_choose" "rm_rtwater.metal rm_rtw_ss_px rm_rtw_ss_at" \
	"rm_rtwater.metal rm_rtw_px_listed mtl_rtw_listed" \
	"rm_rtwater.metal rm_rtw_trace rm_rtw_ss_px" "rm_rtwater.metal rm_rtw_trace_ws rm_rtw_ws_px" \
	"rm_rtwater.metal rm_rtw_compact rm_rtw_px_listed" \
	"rm_rtwater_rs.metal rm_fragment_rtw_trace_rs rm_rtw_ss_px" \
	"rm_rtwater_rs.metal rm_fragment_rtw_trace_ws_rs rm_rtw_ws_px" \
	"rm_rtwater_rs.metal rm_fragment_rtw_trace_ws_rs rm_rtw_px_listed" \
	"rm_rtwater_rs.metal rm_rtw_rs_end rm_rtw_px_count" \
	"rm_rtsun.metal rm_rtsun_px_trace mtl_rtsun_gated" "rm_rtsun.metal rm_rtsun_px_trace mtl_rtsun_ndotl" \
	"rm_rtsun.metal rm_rtsun_px_trace rm_rtsun_hit" "rm_rtsun.metal rm_rtsun_px_light mtl_rtsun_light" \
	"rm_rtsun.metal rm_rtsun_trace rm_rtsun_px_trace" "rm_rtsun.metal rm_rtsun_trace rm_rtsun_px_light" \
	"rm_rtsun.metal rm_rtsun_trace rm_rtsun_px_count" \
	"rm_rtsun.metal rm_rtsun_trace_lo rm_rtsun_px_trace" "rm_rtsun.metal rm_rtsun_trace_lo rm_rtsun_px_count" \
	"rm_rtsun_rs.metal rm_fragment_rtsun_rs rm_rtsun_px_trace" "rm_rtsun_rs.metal rm_fragment_rtsun_rs rm_rtsun_px_light" \
	"rm_rtsun_rs.metal rm_fragment_rtsun_rs rm_rtsun_rs_count" \
	"rm_rtsun_rs.metal rm_fragment_rtsun_lo_rs rm_rtsun_px_trace" "rm_rtsun_rs.metal rm_fragment_rtsun_lo_rs rm_rtsun_rs_count" \
	"rm_rtsun_rs.metal rm_rtsun_rs_count rm_rtsun_px_count" \
	"rm_rtao.metal rm_rtao_temporal mtl_rtt_reproject" "rm_rtao.metal rm_rtao_temporal mtl_rtt_reject" \
	"rm_rtao.metal rm_rtao_temporal mtl_rtt_blend" "rm_rtao.metal rm_rtao_temporal mtl_rtt_count" \
	"rm_rtao.metal rm_rtao_temporal mtl_rtup_reproject" "rm_rtao.metal rm_rtao_temporal rm_rtao_hist_lo" \
	"rm_rtao.metal rm_rtao_hist_lo mtl_rtup_hist_w" \
	"rm_rtao.metal rm_rtao_temporal rm_rtao_surface" "rm_rtao.metal rm_rtao_surface mtl_rtup_surface" \
	"rm_rtshadow.metal rm_rts_temporal mtl_rtt_reproject" "rm_rtshadow.metal rm_rts_temporal mtl_rtt_reject" \
	"rm_rtshadow.metal rm_rts_temporal mtl_rtt_blend" "rm_rtshadow.metal rm_rts_temporal mtl_rtt_count" \
	"rm_rtshadow.metal rm_rts_temporal mtl_rtt_lights" "rm_rtshadow.metal rm_rts_temporal rm_rts_shade" \
	"rm_rtshadow.metal rm_rts_temporal rm_rts_finish" \
	"rm_rtsun.metal rm_rtsun_temporal mtl_rtt_reproject" "rm_rtsun.metal rm_rtsun_temporal mtl_rtt_reject" \
	"rm_rtsun.metal rm_rtsun_temporal mtl_rtt_blend" "rm_rtsun.metal rm_rtsun_temporal mtl_rtt_count" \
	"rm_rtdenoise.metal rm_rtd_filter mtl_rtd_weight" "rm_rtdenoise.metal rm_rtd_filter mtl_rtd_add" \
	"rm_rtdenoise.metal rm_rtd_filter mtl_rtd_result" "rm_rtdenoise.metal rm_rtao_denoise rm_rtd_filter" \
	"rm_rtdenoise.metal rm_rtsun_denoise rm_rtd_filter" "rm_rtdenoise.metal rm_rtao_denoise_lo rm_rtd_filter" \
	"rm_rtsun.metal rm_rtsun_temporal_lo mtl_rtup_reproject" "rm_rtsun.metal rm_rtsun_temporal_lo mtl_rtt_blend" \
	"rm_rtsun.metal rm_rtsun_denoise_lo mtl_rtd_weight" "rm_rtsun.metal rm_rtsun_up mtl_rtup_weights" \
	"rm_rtsun.metal rm_rtsun_up mtl_rtup_value" \
	"rm_rtshadow.metal rm_rts_trace_lo rm_rts_shade" "rm_rtshadow.metal rm_rts_temporal_lo rm_rts_shade" \
	"rm_rtshadow.metal rm_rts_temporal_lo mtl_rtup_reproject" "rm_rtshadow.metal rm_rts_temporal_lo mtl_rtt_reject" \
	"rm_rtshadow.metal rm_rts_temporal_lo mtl_rtt_blend" "rm_rtshadow.metal rm_rts_up rm_rts_lit" \
	"rm_rtshadow.metal rm_rts_up mtl_rtup_weights" "rm_rtshadow.metal rm_rts_up mtl_rtup_light" \
	"rm_rtshadow.metal rm_rts_up mtl_rts_holds" \
	"rm_rtwdenoise.metal rm_rtw_denoise mtl_rtd_rweight" "rm_rtwdenoise.metal rm_rtw_denoise mtl_rtd_add" \
	"rm_rtwdenoise.metal rm_rtw_denoise mtl_rtd_rresult" \
	"rm_rtwater.metal rm_rtw_trace_lo rm_rtw_ss_px" "rm_rtwater.metal rm_rtw_trace_ws_lo rm_rtw_ws_px" \
	"rm_rtwater.metal rm_rtw_compact_lo rm_rtw_px_listed" \
	"rm_rtwater.metal rm_rtw_denoise_lo mtl_rtd_rweight" "rm_rtwater.metal rm_rtw_denoise_lo mtl_rtd_add" \
	"rm_rtwater.metal rm_rtw_denoise_lo mtl_rtd_rresult" "rm_rtwater.metal rm_rtw_denoise_lo rm_rtw_lo_rok" \
	"rm_rtwater.metal rm_rtw_up mtl_rtup_bilinear" "rm_rtwater.metal rm_rtw_up mtl_rtup_weights" \
	"rm_rtwater.metal rm_rtw_up mtl_rtup_value" "rm_rtwater.metal rm_rtw_up rm_rtw_lo_rok" \
	"rm_rtwater.metal rm_rtw_up mtl_rtup_own" "rm_rtao.metal rm_rtao_upsample mtl_rtao_up_fallback" \
	"rm_rtao.metal rm_rtao_upsample rm_rtao_count_fallbacks"; do
	# shellcheck disable=SC2086 # three words: file, kernel, helper
	set -- $pair
	f=$rm_dir/$1 kn=$2 hp=$3
	rc=0
	kcalls "$f" "$kn" "$hp" || rc=$?
	if [ "$rc" = 2 ]; then
		bad "kernel $kn not found in $f"
		continue
	elif [ "$rc" != 0 ]; then
		bad "$f: the kernel $kn does not call $hp (the helper its host test drives)"
		continue
	fi
	kcall_pairs=$((kcall_pairs + 1))
	for m in renamed commented elsewhere renamedkernel deadcode deadnested deadnestedparen deadparen deadparen2 joined; do
		kcall_mutant "$m" "$f" "$kn" "$hp" > "${tmp:?}/kcall-mutant.metal"
		# a mutant that takes the function away is "not found" (2), the others "no call" (1)
		case $m in renamedkernel|joined) want=2 ;; *) want=1 ;; esac
		rc=0
		kcalls "${tmp:?}/kcall-mutant.metal" "$kn" "$hp" || rc=$?
		if cmp -s "$f" "${tmp:?}/kcall-mutant.metal"; then
			bad "the kernel-call mutant ($m) of $kn changed nothing"
		elif [ "$rc" = 0 ]; then
			bad "the kernel-call check passes a mutant of $kn (the call to $hp $m)"
		elif [ "$rc" != "$want" ]; then
			bad "the kernel-call check gives status $rc, not $want, for a mutant of $kn ($m)"
		else
			kcall_mutants=$((kcall_mutants + 1))
		fi
	done
	# the "#else" part of an "#if 0" is live: the call repeated there is still a call
	kcall_mutant liveelse "$f" "$kn" "$hp" > "${tmp:?}/kcall-live.metal"
	if cmp -s "$f" "${tmp:?}/kcall-live.metal" || ! kcalls "${tmp:?}/kcall-live.metal" "$kn" "$hp"; then
		bad "the kernel-call check refuses a call kept in the #else part of an #if 0 ($kn, $hp)"
	fi
done
fi
seg 20 "; $kcall_pairs kernel calls, $kcall_mutants kernel-call mutants refused"

# RT7's denoiser (TASK59 slice 2): the weight rule of common/mtl_rtd_math.h, run by
# tests/metal/rm_rtdenoise_test.c on the real header and on mutants it must fail (each must compile:
# the depth guide, the normal guide, the material, the count's cut at 16 and its scale dropped one at
# a time, the sums' guard against a weight or value that is not finite dropped); then the kernels'
# calls in rm_rtdenoise.metal pinned as text, each with mutants the pin must refuse: the depth guide
# (the neighbour's distance replaced by the pixel's own), the count scale (the strength's count
# replaced by 1), and the denoised value fed back into a history (a history written by the
# denoiser): each kernel's one output with its index, and no other write (TASK417: the AO's light at 5,
# the sun's at 6, the traced size's AO at 10; mutants: a history written by either of the AO's two
# kernels, and each of the three outputs at 9, where the back end leaves the history just written).
# TASK417: at the traced size the history holds a surface, and the kernel denoises where its low 8 bits
# are the world's (mutant: the whole number compared, which no wall with a normal is).
# With the Metal compiler each kernel mutant must also compile, and the real file with it.
rtd=""
rtd_tree() { # <dir>: a scratch tree of the test and its headers
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal/common" "$1/tests/metal"
	cp "$rm_dir/common/mtl_rtd_math.h" "$rm_dir/common/mtl_rtao_math.h" "$rm_dir/common/mtl_shader_math.h" \
		"$rm_dir/common/mtl_rtt_math.h" "$1/src/client/refresh/metal/common/"
	cp tests/metal/rm_gbuf_edges.h tests/metal/rm_rtdenoise_test.c "$1/tests/metal/"
}
rtd_build() { # <tree>: 0 when the tree's test builds
	# shellcheck disable=SC2086 # flags is a word list
	$cc $flags -o "$1/t" "$1/tests/metal/rm_rtdenoise_test.c" -lm > "${tmp:?}/cc.out" 2>&1
}
rtd_run() { # <tree>: 0 when the tree's test builds and passes
	rtd_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
rtd_tree "${tmp:?}/rtd"
if ! rtd_run "${tmp:?}/rtd"; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rtdenoise_test.c fails on the real files"
else
	rtd=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtdenoise_test: //')
	case $rtd in *", 0 failed") ;; *) bad "tests/metal/rm_rtdenoise_test.c printed no result line"; rtd="";; esac
fi
rtd_mutants=0
if [ "$mskip" != 1 ]; then
for m in depth normal mat countcut countflat finite rdepth rok tset tok tleave ttaps; do
	rtd_tree "${tmp:?}/rtdm"
	h=${tmp:?}/rtdm/src/client/refresh/metal/common/mtl_rtd_math.h
	case $m in
		depth) sed 's/return (w > 0.0f) \&\& (w <= 1.0f) ? w : 0.0f;/return 1.0f + 0.0f * w;/' ;;
		normal) sed 's|const float w = (c - MTL_RTD_NORMAL_MIN) / (1.0f - MTL_RTD_NORMAL_MIN);|const float w = 1.0f + 0.0f * c;|' ;;
		mat) sed 's/if ((m != mn) || !mtl_rtt_atleast1(cn))/if (((m != mn) \&\& 0) || !mtl_rtt_atleast1(cn))/' ;;
		# FIX222: the cut at 16 is mtl_rtd_counted's upper bound; the mutant counts every pattern from 1 up to +inf
		countcut) sed 's/return (u >= MTL_RTD_BITS_FULL) \&\& (u < MTL_RTD_BITS_NONE);/return (u >= MTL_RTD_BITS_FULL) \&\& (u <= MTL_RTT_BITS_INF);/' ;;
		countflat) sed 's|return (MTL_RTD_COUNT_NONE - n) / (MTL_RTD_COUNT_NONE - MTL_RTD_COUNT_FULL);|return 1.0f + 0.0f * n;|' ;;
		finite) sed 's/if (!(w > 0.0f) || !isfinite(w) || !isfinite(v))/if (!(w > 0.0f))/' ;;
		# slice 2b: the reflections' depth guide dropped; a neighbour without a reflection blurred in
		rdepth) sed 's/w = mtl_rtd_rtap(dx, dy) \* mtl_rtd_depth_w(d, dn);/w = mtl_rtd_rtap(dx, dy) * (1.0f + 0.0f * (d - dn));/' ;;
		rok) sed 's/if (!ok)$/if (!ok \&\& 0)/' ;;
		# TASK420: the words of one accumulation before, new histories trusted, a sample's history left, a corner's tile not read
		tset) sed 's/((c - 2u) % MTL_RTD_TILE_SETS)/((c - 1u) % MTL_RTD_TILE_SETS)/' ;;
		tok) sed 's/s\.ok = (c >= 2u) ? 1u : 0u;/s.ok = 1u;/' ;;
		tleave) sed 's/!traced && !mtl_rtd_tile_sampled(was);/!traced \&\& mtl_rtd_tile_sampled(was);/' ;;
		ttaps) sed 's/a\.t\[3\] = mtl_rtd_tile_at(x1, y1, w);/a.t[3] = a.t[0];/' ;;
	esac < "$rm_dir/common/mtl_rtd_math.h" > "$h"
	if cmp -s "$rm_dir/common/mtl_rtd_math.h" "$h"; then
		bad "the denoiser mutant ($m) changed nothing"
	elif ! rtd_build "${tmp:?}/rtdm"; then
		cat "${tmp:?}/cc.out"
		bad "the denoiser mutant ($m) does not compile, so it tests nothing"
	elif rtd_run "${tmp:?}/rtdm"; then
		bad "tests/metal/rm_rtdenoise_test.c passes the denoiser mutant ($m)"
	else
		rtd_mutants=$((rtd_mutants + 1))
	fi
done
fi
rtd_metal=""
if [ "$(uname -s)" = Darwin ] && command -v xcrun >/dev/null 2>&1 && xcrun -f metal >/dev/null 2>&1; then
	rtd_metal=1
fi
rtd_compile() { # <file.metal>: 0 when it compiles as the Makefile compiles rm_rtdenoise.metal
	xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "$1" -o "${tmp:?}/rtd.air" > "${tmp:?}/metal.out" 2>&1
}
rtd_body() { # <file> <function>: the function's body, its name at the start of a line up to the next "}" in column 0
	strip "$1" | awk -v fn="$2" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 } b { print }' | tr -s ' \t' '  '
}
# rtd_out <file>: "<function> <name> <index>" for each texture a function of the file can write, and
# "<function> <name> write" for each write, sorted, each once; a name it cannot read is "?"
rtd_out() {
	strip "$1" | awk '
		/^[A-Za-z_][A-Za-z0-9_]*\(/ { fn = substr($0, 1, index($0, "(") - 1) }
		{
			t = $0
			while (match(t, /access::(read_)?write[ \t]*>/)) {
				t = substr(t, RSTART + RLENGTH)
				d = t; sub(/^[ \t]*/, "", d)
				if (match(d, /^[A-Za-z0-9_]+[ \t]*\[\[texture\([0-9]+\)\]\]/)) {
					d = substr(d, 1, RLENGTH); n = d; sub(/[^A-Za-z0-9_].*/, "", n)
					sub(/.*\(/, "", d); sub(/\).*/, "", d); print fn, n, d
				} else print fn, "?"
			}
			t = $0
			while (match(t, /\.[ \t]*write[ \t]*\(/)) {
				d = substr(t, 1, RSTART - 1); t = substr(t, RSTART + RLENGTH)
				n = d; sub(/.*[^A-Za-z0-9_]/, "", n); print fn, (n == "") ? "?" : n, "write"
			}
		}' | sort -u
}
rtd_outs='rm_rtao_denoise light_out 5
rm_rtao_denoise light_out write
rm_rtao_denoise_lo acc_lo 10
rm_rtao_denoise_lo acc_lo write
rm_rtsun_denoise light_out 6
rm_rtsun_denoise light_out write'
rtd_pin() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		depth) rtd_body "$1" rm_rtd_filter | grep -qF 'mtl_rtd_weight(dx, dy, hc.y, hn.y, nc, nn, mc, mn, hn.w)' ;;
		count) rtd_body "$1" rm_rtd_filter | grep -qF 'return mtl_rtd_result(acc, hc.x, hc.w);' ;;
		# the denoiser writes the light, and at the traced size the AO that the upsample reads; never a history
		nohist) [ "$(rtd_out "$1")" = "$rtd_outs" ] ;;
		material) rtd_body "$1" rm_rtao_denoise_lo |
			grep -qF 'if ((((uint)hc.z & 255u) == MTL_GB_MAT_WORLD) && mtl_rtd_counted(hc.w) &&' ;;
	esac
}
rtd_kpins=0 rtd_kmut=0
dn=$rm_dir/rm_rtdenoise.metal
if [ -n "$rtd_metal" ] && ! rtd_compile "$dn"; then
	cat "${tmp:?}/metal.out"
	bad "rm_rtdenoise.metal does not compile"
fi
for p in "depth depth" "count count" "nohist nohist nohistlo aoat9 loat9 sunat9" "material material"; do
	kms=${p#* } p=${p%% *}
	if ! rtd_pin "$dn" "$p"; then
		bad "rm_rtdenoise.metal does not hold the denoiser's $p pin"
		continue
	fi
	rtd_kpins=$((rtd_kpins + 1))
	for m in $kms; do
		case $m in
			depth) sed 's/hc\.y, hn\.y, nc, nn,/hc.y, hc.y, nc, nn,/' "$dn" ;;
			count) sed 's/return mtl_rtd_result(acc, hc\.x, hc\.w);/return mtl_rtd_result(acc, hc.x, 1.0f);/' "$dn" ;;
			nohist) awk '/^rm_rtao_denoise\(/ { b = 1 } b && /^}/ { b = 0 }
				b && /texture\(8\)/ { print; print "\t\ttexture2d<float, access::write> hist_out [[texture(9)]],"; next }
				b && /light_out\.write\(/ { print; print "\t\t\thist_out.write(float4(ao, hc.y, hc.z, hc.w), px);"; next }
				{ print }' "$dn" ;;
			nohistlo) awk '/^rm_rtao_denoise_lo\(/ { b = 1 } b && /^}/ { b = 0 }
				b && /texture\(8\)/ { print; print "\t\ttexture2d<float, access::write> hist_out [[texture(9)]],"; next }
				b && /acc_lo\.write\(/ { print; print "\t\thist_out.write(float4(ao, hc.y, hc.z, hc.w), px);"; next }
				{ print }' "$dn" ;;
			aoat9) sed 's/light_out \[\[texture(5)\]\]/light_out [[texture(9)]]/' "$dn" ;;
			loat9) sed 's/acc_lo \[\[texture(10)\]\]/acc_lo [[texture(9)]]/' "$dn" ;;
			sunat9) sed 's/light_out \[\[texture(6)\]\]/light_out [[texture(9)]]/' "$dn" ;;
			material) sed 's/if ((((uint)hc\.z & 255u) == MTL_GB_MAT_WORLD)/if (((uint)hc.z == MTL_GB_MAT_WORLD)/' "$dn" ;;
		esac > "${tmp:?}/rtd-kernel.metal"
		if cmp -s "$dn" "${tmp:?}/rtd-kernel.metal"; then
			bad "the denoiser kernel mutant ($m) changed nothing"
		elif rtd_pin "${tmp:?}/rtd-kernel.metal" "$p"; then
			bad "the denoiser's $p pin passes its mutant ($m)"
		else
			mtl_later "$rtd_metal" "the denoiser kernel mutant ($m) does not compile, so it tests nothing" rtd_compile "${tmp:?}/rtd-kernel.metal"
		fi
	done
done
# slice 2b: the reflections' blur, rm_rtwdenoise.metal. Its call of mtl_rtd_rweight and the line that
# computes dn pinned with the depth guide's two mutants (the neighbour's distance replaced by the
# pixel's own in the call, rdepth, and dn never computed, rdist, round 2), and no history: its
# textures are the four it reads and writes, and refl_out is the one it writes. A mutant that reads a
# history (a fifth texture mixed into the blur) and one that writes one must be refused. Round 3: the
# class test of a tap, rm_rtd_rok, pinned whole (water, not a miss, the same MTL_RTW_CLASS_TRANS layer
# as the pixel), with mutants that drop the same-layer term (rlayer) and the not-a-miss term (rmiss).
rtw_rok='return (cn & MTL_RTW_CLASS_WATER) && ((cn & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS) && ((cn & MTL_RTW_CLASS_TRANS) == (cc & MTL_RTW_CLASS_TRANS));'
rtw_pin() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		rlayer | rmiss)
			rtd_body "$1" rm_rtd_rok | tr -d '\n' | tr -s ' ' | grep -qF "$rtw_rok" ;;
		# round 2: the pin also holds how dn is computed, so a neighbour's distance never taken fails it
		rdepth | rdist)
			rtd_body "$1" rm_rtw_denoise | grep -qF 'dn = ok ? rm_rtd_rdist(v, depth, wdist, uint2(q), cn) : dc;' &&
				rtd_body "$1" rm_rtw_denoise | grep -qF 'mtl_rtd_rweight(dx, dy, dc, dn, ok)' ;;
		histread | histwrite)
			[ "$(rtd_body "$1" rm_rtw_denoise | grep -c '\[\[texture(')" = 4 ] &&
				! strip "$1" | grep -E '\.write\(|access::(read_)?write>' | grep -vqE 'refl_out' ;;
	esac
}
wdn=$rm_dir/rm_rtwdenoise.metal
if [ -n "$rtd_metal" ] && ! rtd_compile "$wdn"; then
	cat "${tmp:?}/metal.out"
	bad "rm_rtwdenoise.metal does not compile"
fi
for p in rdepth rdist histread histwrite rlayer rmiss; do
	if ! rtw_pin "$wdn" "$p"; then
		bad "rm_rtwdenoise.metal does not hold the reflections' blur's $p pin"
		continue
	fi
	rtd_kpins=$((rtd_kpins + 1))
	case $p in
		rlayer) sed 's/((cn & MTL_RTW_CLASS_TRANS) == (cc & MTL_RTW_CLASS_TRANS))/true/' "$wdn" ;;
		rmiss) sed 's/ && ((cn & MTL_RTW_CLASS_FROM) != MTL_RTW_MISS)//' "$wdn" ;;
		rdepth) sed 's/mtl_rtd_rweight(dx, dy, dc, dn, ok)/mtl_rtd_rweight(dx, dy, dc, dc, ok)/' "$wdn" ;;
		rdist) sed 's/dn = ok ? rm_rtd_rdist(v, depth, wdist, uint2(q), cn) : dc;/dn = dc;/' "$wdn" ;;
		histread) awk '/^rm_rtw_denoise\(/ { b = 1 } b && /^}/ { b = 0 }
			b && /texture\(3\)/ { print; print "\t\ttexture2d<float, access::read> hist [[texture(4)]],"; next }
			b && /n = refl\.read\(uint2\(q\)\);/ { print; print "\t\t\tn = 0.5f * (n + hist.read(uint2(q)));"; next }
			{ print }' "$wdn" ;;
		histwrite) awk '/^rm_rtw_denoise\(/ { b = 1 } b && /^}/ { b = 0 }
			b && /texture\(3\)/ { print; print "\t\ttexture2d<float, access::write> hist_out [[texture(4)]],"; next }
			b && /^\trefl_out\.write\(float4/ { print; print "\thist_out.write(c, px);"; next }
			{ print }' "$wdn" ;;
	esac > "${tmp:?}/rtd-kernel.metal"
	if cmp -s "$wdn" "${tmp:?}/rtd-kernel.metal"; then
		bad "the reflections' blur's kernel mutant ($p) changed nothing"
	elif rtw_pin "${tmp:?}/rtd-kernel.metal" "$p"; then
		bad "the reflections' blur's $p pin passes its mutant"
	else
		mtl_later "$rtd_metal" "the reflections' blur's kernel mutant ($p) does not compile, so it tests nothing" rtd_compile "${tmp:?}/rtd-kernel.metal"
	fi
done
# TASK190 slice 2 (PM8, the card's default 10): the water scene turns the blur on with r_rt_temporal
# alone, so it runs under r_presentation 3 too (slice 2b's RT-primary gate, rm_rtt_wblur, is gone).
# Mutants: the RT-primary gate put back, the call commented out.
wsc=$rm_dir/rm_rtwaterscene.c
wsc_call='rmb_rtw_set_blur(RM_RTT_On());'
wsc_pin() { # <file>: 0 when the scene runs the blur with r_rt_temporal alone, under every presentation
	[ "$(strip "$1" | grep -cF "$wsc_call")" = 1 ] && ! strip "$1" | grep -q 'rmb_rtw_set_blur(.*RM_PRES_'
}
wsc_mut=0
if ! wsc_pin "$wsc" || grep -rqw 'rm_rtt_wblur' "$rm_dir"; then
	bad "rm_rtwaterscene.c does not run the reflections' blur under every presentation ($wsc_call)"
else
	if [ "$mskip" != 1 ]; then
	for m in gate commented; do
		case $m in
			gate) sed 's/rmb_rtw_set_blur(RM_RTT_On());/rmb_rtw_set_blur(RM_RTT_On() \&\& (RM_PresentationMode() != RM_PRES_RTPRIMARY));/' "$wsc" ;;
			commented) sed 's|^\(	rmb_rtw_set_blur(RM_RTT_On.*\)$|	/* \1 */|' "$wsc" ;;
		esac > "${tmp:?}/rtw-scene.c"
		if cmp -s "$wsc" "${tmp:?}/rtw-scene.c"; then
			bad "the reflections' blur's presentation mutant ($m) changed nothing"
		elif wsc_pin "${tmp:?}/rtw-scene.c"; then
			bad "the reflections' blur's presentation pin passes its mutant ($m)"
		else
			wsc_mut=$((wsc_mut + 1))
		fi
	done
	fi
fi
[ "$mskip" = 1 ] || [ "$wsc_mut" = 2 ] || bad "the reflections' blur's presentation pin refused $wsc_mut of its 2 mutants"
mtl_wait
rtd_kmut=$((rtd_kmut + ml_ok))
seg 5.6 "; denoiser ${rtd:-host test}, $rtd_mutants rule mutants, $rtd_kpins kernel pins with $rtd_kmut kernel mutants refused${rtd_metal:+ and compiled}, the blur under every presentation pinned with $wsc_mut mutants refused"
# slice 2b, round 3: r_rt_temporal through the A/B layer. It is a tuning row, so r_rt_ab's B side carries
# it, and both of its sites in rm_rtaoscene.c, the gate (RM_RTT_On) and the view's step (RM_RTT_ViewFor's
# alpha), must read it through RM_Effect. tests/metal/rm_rttab_test.c runs the real text of RM_Effect
# (rm_main.c), RM_RTT_On and the alpha line, copied into its rttab_body.c, over the real rm_ab_value and
# rm_rtt_alpha: a B side holding 0 turns the accumulation off, one holding 0.9 with A at 0 turns it on.
# Mutants: either site restored to the direct read of r_rt_temporal->value; each must build and fail it.
# TASK190 slice 3 adds RM_PresBelow (rm_main.c) and rm_view_rect (rm_pure.c) to rttab_body.c, over the real
# rm_fx_scale (rm_metalfx.c), and a third mutant: RM_PresBelow without its early return for RDF_NOWORLDMODEL.
rttab_fn() { # <file> <function>: the function's definition, its return type's line to the "}" in column 0
	awk -v fn="$2" 'b { print; if (/^}/) exit } $0 ~ "^" fn "\\(" { print prev; print; b = 1 } { prev = $0 }' "$1"
}
rttab_tree() { # <dir> <rm_rtaoscene.c> [<rm_main.c>]: rttab_body.c in <dir> from rm_main.c and the scene file given
	rm -rf "${1:?}"
	mkdir -p "$1"
	al=$(awk '/^RM_RTT_ViewFor\(/ { b = 1 } b && /^}/ { b = 0 } b && /^\talpha = / { print }' "$2")
	[ -n "$al" ] && [ "$(printf '%s\n' "$al" | wc -l | tr -d ' ')" = 1 ] || return 1
	{
		rttab_fn "${3:-$rm_dir/rm_main.c}" RM_Effect
		rttab_fn "${3:-$rm_dir/rm_main.c}" RM_PresBelow
		rttab_fn "$rm_dir/rm_pure.c" rm_view_ext
		rttab_fn "$rm_dir/rm_pure.c" rm_view_rect
		rttab_fn "$2" RM_RTT_On
		printf '%s\n' '' 'static float' 'rttab_view_alpha(void)' '{' '	float alpha;' '' "$al" '	return alpha;' '}'
	} > "$1/rttab_body.c"
	grep -q '^RM_Effect(' "$1/rttab_body.c" && grep -q '^RM_PresBelow(' "$1/rttab_body.c" &&
		grep -q '^rm_view_rect(' "$1/rttab_body.c" && grep -q '^RM_RTT_On(' "$1/rttab_body.c"
}
rttab_build() { # <dir>: 0 when the test builds over the dir's rttab_body.c
	# shellcheck disable=SC2086 # flags and fxhost are word lists
	cco $flags $fxhost -I"$1" -o "$1/t" tests/metal/rm_rttab_test.c "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtfx.c" \
		"$rm_dir/rm_rttemporal.c" "$rm_dir/rm_metalfx.c" -lm > "${tmp:?}/cc.out" 2>&1
}
rttab_run() { # <dir>: 0 when the test builds and passes
	rttab_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
rttab="" rttab_mut=0
aos=$rm_dir/rm_rtaoscene.c
if ! rttab_tree "${tmp:?}/rttab" "$aos"; then
	bad "RM_Effect, RM_RTT_On or RM_RTT_ViewFor's one alpha line was not found for tests/metal/rm_rttab_test.c"
elif ! rttab_run "${tmp:?}/rttab"; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rttab_test.c fails on the real files"
else
	rttab=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rttab_test: //')
	case $rttab in *", 0 failed") ;; *) bad "tests/metal/rm_rttab_test.c printed no result line"; rttab="";; esac
	if [ "$mskip" != 1 ]; then
	for m in ondirect viewdirect; do
		case $m in
			ondirect) sed 's/return rm_rtt_alpha(r_rt_temporal ? RM_Effect(r_rt_temporal) : 0\.0f) > 0\.0f;/return rm_rtt_alpha(r_rt_temporal ? r_rt_temporal->value : 0.0f) > 0.0f;/' "$aos" ;;
			viewdirect) sed 's/alpha = rm_rtt_alpha(r_rt_temporal ? RM_Effect(r_rt_temporal) : 0\.0f);/alpha = rm_rtt_alpha(r_rt_temporal ? r_rt_temporal->value : 0.0f);/' "$aos" ;;
		esac > "${tmp:?}/rttab-scene.c"
		if cmp -s "$aos" "${tmp:?}/rttab-scene.c"; then
			bad "the A/B temporal mutant ($m) changed nothing"
		elif ! rttab_tree "${tmp:?}/rttabm" "${tmp:?}/rttab-scene.c" || ! rttab_build "${tmp:?}/rttabm"; then
			cat "${tmp:?}/cc.out"
			bad "the A/B temporal mutant ($m) does not build, so it tests nothing"
		elif rttab_run "${tmp:?}/rttabm"; then
			bad "tests/metal/rm_rttab_test.c passes the A/B temporal mutant ($m)"
		else
			rttab_mut=$((rttab_mut + 1))
		fi
	done
	fi
	# TASK190 slice 3, I1: RM_PresBelow without its early return for the menu's player model (RDF_NOWORLDMODEL),
	# which then reads r_metalfx 0 between two world views reading 2; it must build and fail the two-view case
	sed '/^RM_PresBelow(/,/^}/s/if (fd->rdflags & RDF_NOWORLDMODEL)/if (0)/' "$rm_dir/rm_main.c" > "${tmp:?}/rttab-main.c"
	if cmp -s "$rm_dir/rm_main.c" "${tmp:?}/rttab-main.c"; then
		bad "the two-view mutant of RM_PresBelow changed nothing"
	elif ! rttab_tree "${tmp:?}/rttabm" "$aos" "${tmp:?}/rttab-main.c" || ! rttab_build "${tmp:?}/rttabm"; then
		cat "${tmp:?}/cc.out"
		bad "the two-view mutant of RM_PresBelow does not build, so it tests nothing"
	elif rttab_run "${tmp:?}/rttabm"; then
		bad "tests/metal/rm_rttab_test.c passes the two-view mutant of RM_PresBelow"
	elif ! grep -q '^FAIL .*model_view' "${tmp:?}/out"; then
		cat "${tmp:?}/out"
		bad "tests/metal/rm_rttab_test.c refuses the two-view mutant of RM_PresBelow, but not on the two-view case"
	else
		rttab_mut=$((rttab_mut + 1))
	fi
	[ "$mskip" = 1 ] || [ "$rttab_mut" = 3 ] || bad "tests/metal/rm_rttab_test.c refuses $rttab_mut of its 3 mutants"
fi
seg 5.65 "; temporal through A/B ${rttab:-host test}, $rttab_mut mutants refused"
# FIX234, FIX245, FIX519: the scaler made at the end of a map's registration (RM_FX_MapLoaded, rm_fxscene.c): the one
# the map's first world view asks for, under every presentation, with every effect, on a map with and without what an
# effect needs, unless the back end holds one of that kind. tests/metal/rm_fxmap_test.c runs the real text of the
# functions of fxmap_fns, copied into its fxmap_body.c by rttab_fn, over the real rm_rtgate.c, rm_rtfx.c (the host's
# stubs) and rm_metalfx.c and a recording back end. TASK375: with them RM_FX_Begin and R_ViewSize (rm_main.c), the
# sizes said for the video menu.
fxmap_fns="rm_pure.c:rm_hdr_mode rm_pure.c:rm_hdr_active rm_pure.c:rm_view_ext rm_pure.c:rm_view_rect
	rm_rt.c:rm_rt_wanted rm_rtshadow.c:rm_rts_on rm_rtao.c:rm_rtao_on rm_rtsun.c:rm_rtsun_on rm_rtsun.c:rm_rtsun_wanted
	rm_rtwater.c:rm_rtw_on rm_main.c:RM_Effect rm_main.c:RM_PresBelow rm_main.c:RM_PresFirstView rm_main.c:R_ViewSize
	rm_rtshadowscene.c:RM_RTS_Wanted rm_rtshadowscene.c:RM_RTS_Will rm_rtaoscene.c:RM_RTAO_Wanted
	rm_rtaoscene.c:RM_RTAO_Will rm_rtsunscene.c:RM_RTSun_Wanted rm_rtsunscene.c:RM_RTSun_Will
	rm_rtwaterscene.c:RM_RTW_Wanted rm_rtwaterscene.c:RM_RTW_Will rm_rtdirscene.c:RM_RTDir_Wanted
	rm_rtdirscene.c:RM_RTDir_Will rm_rtscene.c:RM_RT_Wanted rm_rtscene.c:RM_RT_MapLoaded
	rm_fxscene.c:RM_FX_EffectOn rm_fxscene.c:RM_FX_Sizes rm_fxscene.c:RM_FX_MapLoaded rm_fxscene.c:RM_FX_Begin"
fxmap_tree() { # <dir> [<file>]: fxmap_body.c in <dir> from the renderer's files, <file> in the place of the one of its name
	rm -rf "${1:?}"
	mkdir -p "$1"
	for fxmap_f in $fxmap_fns; do
		fxmap_src=$rm_dir/${fxmap_f%%:*}
		[ "${2##*/}" != "${fxmap_f%%:*}" ] || fxmap_src=$2
		rttab_fn "$fxmap_src" "${fxmap_f#*:}" > "$1/fn"
		[ -s "$1/fn" ] || { echo "no ${fxmap_f#*:} in ${fxmap_f%%:*}"; return 1; }
		cat "$1/fn" >> "$1/fxmap_body.c"
	done
}
fxmap_build() { # <dir>: 0 when the test builds over the dir's fxmap_body.c
	# shellcheck disable=SC2086 # flags and fxhost are word lists
	cco $flags $fxhost -I"$1" -o "$1/t" tests/metal/rm_fxmap_test.c "$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtfx.c" \
		"$rm_dir/rm_metalfx.c" -lm > "${tmp:?}/cc.out" 2>&1
}
fxmap_run() { # <dir>: 0 when the test builds and passes
	fxmap_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
fxmap="" fxmap_mut=0
if ! fxmap_tree "${tmp:?}/fxmap"; then
	bad "a function tests/metal/rm_fxmap_test.c runs was not found"
elif ! fxmap_run "${tmp:?}/fxmap"; then
	cat "${tmp:?}/cc.out"
	head -n 40 "${tmp:?}/out"
	tail -n 1 "${tmp:?}/out"
	bad "tests/metal/rm_fxmap_test.c fails on the real files"
else
	fxmap=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_fxmap_test: //')
	case $fxmap in *", 0 failed") ;; *) bad "tests/metal/rm_fxmap_test.c printed no result line"; fxmap="";; esac
	if [ "$mskip" != 1 ]; then
	mkdir -p "${tmp:?}/fxmaps"
	# Mutants, a line each: name~file~function~from~to~what its FAIL line holds. FIX234's early return for a held scaler
	# dropped; FIX245's prediction without RM_PresBelow, and at half the height; FIX519's: an effect wanted taken as
	# traced, the map's structures not asked, a held scaler of any kind kept, and in each effect's _Will what the map or
	# a cvar must give left out and a pass that failed to open taken to trace. TASK375's: the width drawn is the one shown
	while IFS='~' read -r m m_f m_fn m_from m_to want; do
		if [ "$(fn_sub "$rm_dir/$m_f" "$m_fn" "$m_from" "$m_to" "${tmp:?}/fxmaps/$m_f")" != 1 ]; then
			bad "the map-load scaler mutant ($m)'s target is not there once: $m_from"
		elif cmp -s "$rm_dir/$m_f" "${tmp:?}/fxmaps/$m_f"; then
			bad "the map-load scaler mutant ($m) changed nothing"
		elif ! fxmap_tree "${tmp:?}/fxmapm" "${tmp:?}/fxmaps/$m_f" || ! fxmap_build "${tmp:?}/fxmapm"; then
			cat "${tmp:?}/cc.out"
			bad "the map-load scaler mutant ($m) does not build, so it tests nothing"
		elif fxmap_run "${tmp:?}/fxmapm"; then
			bad "tests/metal/rm_fxmap_test.c passes the map-load scaler mutant ($m)"
		elif ! grep -q "^FAIL .*$want" "${tmp:?}/out"; then
			head -n 40 "${tmp:?}/out"
			bad "tests/metal/rm_fxmap_test.c refuses the map-load scaler mutant ($m), but not in $want"
		else
			fxmap_mut=$((fxmap_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  map-load scaler mutant %s: %s\n' "$m" "$(grep -m1 "^FAIL .*$want" "${tmp:?}/out")"
		fi
	done <<-'EOM'
		held~rm_fxscene.c~RM_FX_MapLoaded~(run == rmb_fx_held())~0~ test_held: prepares == 0
		heldany~rm_fxscene.c~RM_FX_MapLoaded~(run == rmb_fx_held())~rmb_fx_held()~(map change 3 to no-water)
		nobelow~rm_main.c~RM_PresFirstView~RM_PresBelow(&fd);~~ row: .*(pres 3
		halfsize~rm_main.c~RM_PresFirstView~fd.height = vid.height;~fd.height = vid.height / 2;~ row: .*(pres
		wanted~rm_fxscene.c~RM_FX_MapLoaded~rm_rtfx_will(&view)~(rt || rm_rtfx_will(&view))~effects 8 map bare
		scene~rm_fxscene.c~RM_FX_MapLoaded~RM_RT_MapLoaded() && ~~effects 1 map refused
		dynamic~rm_rtshadowscene.c~RM_RTS_Will~gl1_dynamic->value~gl1_dynamic->value + 1~(gl1_dynamic)
		aobright~rm_rtaoscene.c~RM_RTAO_Will~r_fullbright->value~0~(r_fullbright ao)
		sky~rm_rtsunscene.c~RM_RTSun_Will~RM_RTSun_SkyOk()~(RM_RTSun_SkyOk() || 1)~effects 12 map bare
		water~rm_rtwaterscene.c~RM_RTW_Will~rmb_rt_map_water()~rmb_rt_map_water() + 1~effects 8 map no-water
		norts~rm_rtshadowscene.c~RM_RTS_Will~ && !rts_refused~~(refused shadows)
		noao~rm_rtaoscene.c~RM_RTAO_Will~ && !ao_refused~~(refused ao)
		nosun~rm_rtsunscene.c~RM_RTSun_Will~ && !sun_refused~~(refused sun)
		nowater~rm_rtwaterscene.c~RM_RTW_Will~ && !rtw_refused~~(refused water)
		viewsize~rm_main.c~R_ViewSize~(int)in->w, ~(int)out->w, ~ sized_view: !strcmp(size_text, want)
	EOM
	fi
	[ "$mskip" = 1 ] || [ "$fxmap_mut" = 15 ] || bad "tests/metal/rm_fxmap_test.c refuses $fxmap_mut of its 15 mutants"
fi
seg 5.66 "; map-load scaler ${fxmap:-host test}, $fxmap_mut mutants refused"
# FIX521: a frame that the renderer skips asks the back end for no scaler and leaves the scaler's history, its jitter
# and a change of r_metalfx to the next drawn one. tests/metal/rm_fxskip_test.c runs the real text of the functions of
# fxskip_fns, copied into its fxskip_body.c by rttab_fn, over the real rm_metalfx.c.
fxskip_fns="rm_fxscene.c:RM_FX_EffectOn rm_fxscene.c:RM_FX_EffectWaits rm_fxscene.c:RM_FX_Reset rm_fxscene.c:RM_FX_Read
	rm_fxscene.c:RM_FX_WantsMotion rm_fxscene.c:RM_FX_Sizes rm_fxscene.c:RM_FX_Begin rm_fxscene.c:RM_FX_Still
	rm_fxscene.c:RM_FX_EndFrame
	rm_gbuf.c:rm_gb_on rm_gbuf.c:rm_gb_path rm_gbufscene.c:RM_GB_Choose"
fxskip_build() { # <dir> [<file>]: 0 when the test builds in <dir> from the renderer's files, <file> in the place of the one of its name
	rm -rf "${1:?}"
	mkdir -p "$1"
	for fxskip_f in $fxskip_fns; do
		fxskip_src=$rm_dir/${fxskip_f%%:*}
		[ "${2##*/}" != "${fxskip_f%%:*}" ] || fxskip_src=$2
		rttab_fn "$fxskip_src" "${fxskip_f#*:}" > "$1/fn"
		[ -s "$1/fn" ] || { echo "no ${fxskip_f#*:} in ${fxskip_f%%:*}" > "${tmp:?}/cc.out"; return 1; }
		cat "$1/fn" >> "$1/fxskip_body.c"
	done
	# shellcheck disable=SC2086 # flags and fxhost are word lists
	cco $flags $fxhost -I"$1" -o "$1/t" tests/metal/rm_fxskip_test.c "$rm_dir/rm_metalfx.c" -lm \
		> "${tmp:?}/cc.out" 2>&1
}
fxskip="" fxskip_mut=0
if ! fxskip_build "${tmp:?}/fxskip"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_fxskip_test.c does not build"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/fxskip/t" > "${tmp:?}/out" 2>&1; then
	head -n 20 "${tmp:?}/out"
	tail -n 1 "${tmp:?}/out"
	bad "tests/metal/rm_fxskip_test.c fails on the real files"
else
	fxskip=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_fxskip_test: //')
	case $fxskip in *", 0 failed") ;; *) bad "tests/metal/rm_fxskip_test.c printed no result line"; fxskip="";; esac
	if [ "$mskip" != 1 ]; then
	mkdir -p "${tmp:?}/fxskips"
	# mutants, a line each: name~file~function~from~to~what a FAIL line holds. A skipped frame takes the scaler's path;
	# its end forgets the last view; no frame's end forgets it, a drawn one's with no view neither; and a frame of an
	# open menu that shows the kept view forgets it (FIX533)
	while IFS='~' read -r m m_f m_fn m_from m_to want; do
		if [ "$(fn_sub "$rm_dir/$m_f" "$m_fn" "$m_from" "$m_to" "${tmp:?}/fxskips/$m_f")" != 1 ]; then
			bad "the skipped-frame mutant ($m)'s target is not there once: $m_from"
		elif cmp -s "$rm_dir/$m_f" "${tmp:?}/fxskips/$m_f"; then
			bad "the skipped-frame mutant ($m) changed nothing"
		elif ! fxskip_build "${tmp:?}/fxskipm" "${tmp:?}/fxskips/$m_f"; then
			cat "${tmp:?}/cc.out"
			bad "the skipped-frame mutant ($m) does not build, so it tests nothing"
		elif UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/fxskipm/t" > "${tmp:?}/out" 2>&1; then
			bad "tests/metal/rm_fxskip_test.c passes the skipped-frame mutant ($m)"
		elif ! grep -q "^FAIL .*$want" "${tmp:?}/out"; then
			head -n 20 "${tmp:?}/out"
			bad "tests/metal/rm_fxskip_test.c refuses the skipped-frame mutant ($m), but not in $want"
		else
			fxskip_mut=$((fxskip_mut + 1))
			[ -n "${RM_CHECK_VERBOSE:-}" ] && printf '  undrawn-frame mutant %s: %s\n' "$m" "$(grep -m1 "^FAIL .*$want" "${tmp:?}/out")"
		fi
	done <<-'EOM'
		path~rm_gbufscene.c~RM_GB_Choose~!rmb_frame_drawing()~0~f.makes == 0
		forget~rm_fxscene.c~RM_FX_EndFrame~if (rmb_frame_drawing())~if (1)~got\[0\].reset == 0
		keep~rm_fxscene.c~RM_FX_EndFrame~if (rmb_frame_drawing())~if (0)~ test_no_view: f\[0\].reset == 1
		still~rm_fxscene.c~RM_FX_EndFrame~if (fx_still)~if (0)~ test_still: (f.reset == 0)
	EOM
	fi
	[ "$mskip" = 1 ] || [ "$fxskip_mut" = 4 ] || bad "tests/metal/rm_fxskip_test.c refuses $fxskip_mut of its 4 mutants"
fi
seg 5.67 "; undrawn frame ${fxskip:-host test}, $fxskip_mut mutants refused"

# the size of a face's light map (FIX475): tests/metal/rm_extents_test.c runs the real text of rm_model.c's
# Mod_CalcSurfaceExtents, copied into its extents_body.c, over files/surfbounds.h and rm_pure.c
ext=""
mkdir -p "${tmp:?}/ext"
rttab_fn "$rm_dir/rm_model.c" Mod_CalcSurfaceExtents > "${tmp:?}/ext/extents_body.c"
# shellcheck disable=SC2086 # flags is a word list
if ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"${tmp:?}/ext" -o "${tmp:?}/ext/t" \
	tests/metal/rm_extents_test.c "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
	"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_extents_test.c does not compile"
elif ! UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/ext/t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_extents_test.c failed"
else
	ext=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_extents_test: //')
	case $ext in *", 0 failed") ;; *) bad "tests/metal/rm_extents_test.c printed no result line"; ext="";; esac
fi
seg 5.66 "; light map sizes ${ext:-host test}"

# (f) the colour-space probe. probe_run <dir with rmb_device.m or empty> <exe>: builds
# tests/metal/rmb_cs_probe.m, which includes rmb_device.m (found in <dir> first, else in
# $rm_dir) and runs the renderer's own rmb_attach, rmb_colorspace_set and rmb_detach on a
# standalone CAMetalLayer; its output is in $tmp/probe.out, its exit status is returned (a build
# failure is 99).
probe_run() {
	# shellcheck disable=SC2086 # flags is a word list
	# the sanitizers when (a) found the compiler has them, and the aliasing and overflow flags of the
	# script's other builds; the warnings are -Wall -Wextra -Werror, stricter than rmb_device.m's real
	# build on purpose (docs/runbook/TASK164.md, FIX99)
	if ! cco -fobjc-arc -std=gnu11 -Wall -Wextra -Werror -g -O1 -fno-strict-aliasing -fwrapv ${psan:-} -I"${1:-$rm_dir}" -I"$rm_dir" -I"$rm_dir/header" -I. \
		'-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$2" tests/metal/rmb_cs_probe.m "$rm_dir/rm_pure.c" "$rm_dir/rm_metalfx.c" \
		"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c \
		-framework Foundation -framework Metal -framework QuartzCore -framework CoreGraphics -weak_framework MetalFX -lm > "${tmp:?}/probe.out" 2>&1; then
		return 99
	fi
	rc=0
	# a mutant must fail by an exit status, not a signal (the shell prints "Abort trap" for a signal and
	# the system may write a crash report): the probe stops at its first wrong retain count, and
	# ASAN exits instead of aborting
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "$2" > "${tmp:?}/probe.out" 2>&1 || rc=$?
	return $rc
}
probe="probe skipped"
if [ "$(uname -s)" != Darwin ]; then
	[ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and the colour-space probe cannot run: not macOS"
	echo "check-ref-metal: colour-space probe skipped: not macOS"
else
	rc=0
	probe_run "" "${tmp:?}/rmb_cs_probe" || rc=$?
	if [ "$rc" = 99 ]; then
		cat "${tmp:?}/probe.out"
		bad "tests/metal/rmb_cs_probe.m does not compile"
	elif [ "$rc" != 0 ]; then
		cat "${tmp:?}/probe.out"
		bad "tests/metal/rmb_cs_probe.m failed"
	elif grep -q 'skipped: no Metal device' "${tmp:?}/probe.out"; then
		[ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and the colour-space probe found no Metal device"
		echo "check-ref-metal: colour-space probe skipped: no Metal device"
	else
		probe=$(tail -n 1 "${tmp:?}/probe.out" | sed 's/^rmb_cs_probe: //')
		case $probe in *", 0 failed") ;; *) bad "tests/metal/rmb_cs_probe.m printed no result line"; probe="probe skipped";; esac
		# the mutants of rmb_device.m and rmb_resource.m, each of which must fail the probe: 1 -> 0
		# sets NULL, 1 -> 0 leaves the colour space on the layer, detach leaves it too; FIX133: a
		# float16 variant that was not built hands back the stock pipeline (fmtstock), a drawable
		# nothing wrote is presented (unwritten), the frame of a failed variant is presented
		# (failframe), rmb_attach clears the failure while its caches stay (hdrattach), the close
		# empties the caches and keeps the failure (hdrkept); TASK196 HD4, rmb_metalfx.m: the spatial
		# scaler left linear under r_hdr 1 (fxlinear), the temporal output left BGRA8Unorm under
		# r_hdr 1 (fxtemporal8), a scaler refused in float16 tells no note (fxnonote). Each fx mutant
		# runs only when the unmutated probe ran the half of its MetalFX case it needs: fxlinear and
		# fxnonote the spatial half (the spatial scaler; fxnonote is caught by its refusal case),
		# fxtemporal8 the temporal scaler made in RGBA16Float (the build VM has the spatial scaler alone);
		# TASK334, metal_hud: the "only turn off what we turned on" guard dropped from rmb_hud_apply and
		# rmb_detach (hudguard: a HUD set elsewhere is turned off), detach leaves the HUD on (hudleft).
		# The guard dropped from rmb_detach alone is no mutant: rmb_hud_apply's own test stops it
		probe_mutants=0
		probe_skipped=0
		probe_skip_why=
		fx_spatial_ran=0
		fx_temporal16=0
		fx_spatial_why=
		fx_why16=
		fx_caps=$(sed -n 's/^rmb_cs_probe: scalers: //p' "${tmp:?}/probe.out" | head -n 1)
		[ -n "$fx_caps" ] || bad "tests/metal/rmb_cs_probe.m printed no 'scalers:' capability line"
		# the line is read as two flags, each exactly 0 or 1, with nothing around them: anything else
		# (spatial=yes, a trailing space or junk, 'none') is a probe that cannot be trusted
		fx_sp=
		fx_tp=
		case "$fx_caps" in
			"spatial="[01]" temporal="[01]) fx_sp=${fx_caps#spatial=}; fx_sp=${fx_sp%% *}; fx_tp=${fx_caps##*temporal=} ;;
			*) [ -z "$fx_caps" ] || bad "tests/metal/rmb_cs_probe.m printed a 'scalers:' line that is not 'spatial=0|1 temporal=0|1': '$fx_caps'" ;;
		esac
		if grep -q 'the MetalFX spatial half under r_hdr 0 and 1, .*: run$' "${tmp:?}/probe.out"; then
			fx_spatial_ran=1
		else
			fx_spatial_why=$(sed -n 's/^rmb_cs_probe: the MetalFX spatial half skipped: //p' "${tmp:?}/probe.out" | head -n 1)
			fx_spatial_why=${fx_spatial_why% on this GPU}
			[ -n "$fx_spatial_why" ] || bad "tests/metal/rmb_cs_probe.m printed neither a run nor a skipped line for the MetalFX spatial half"
		fi
		if grep -q 'the temporal scaler in RGBA16Float colour and output: made$' "${tmp:?}/probe.out"; then
			fx_temporal16=1
		else
			fx_why16=$(sed -n -e 's/^rmb_cs_probe: the MetalFX temporal half skipped: //p' -e 's/^rmb_cs_probe: the temporal scaler in RGBA16Float skipped: //p' "${tmp:?}/probe.out" | head -n 1)
			fx_why16=${fx_why16% on this GPU}
			[ -n "$fx_why16" ] || bad "tests/metal/rmb_cs_probe.m printed neither a run nor a skipped line for the temporal scaler in RGBA16Float"
		fi
		if [ "$mskip" != 1 ]; then
		for m in nulled kept detached unretained fmtstock unwritten failframe hdrattach hdrkept fxlinear fxtemporal8 fxnonote hudguard hudleft; do
			why=
			case $m in
				fxlinear|fxnonote) [ "$fx_spatial_ran" = 1 ] || why=${fx_spatial_why:-unexplained} ;;
				fxtemporal8) [ "$fx_temporal16" = 1 ] || why=${fx_why16:-unexplained} ;;
			esac
			if [ -n "$why" ]; then
				# a skip for a missing scaler is refused when the probe's own capability line says that
				# scaler is there, one half at a time
				case $why in
					"no spatial scaler"*) [ "$fx_sp" != 1 ] || bad "mutant $m skipped ($why) but the probe says spatial=1" ;;
					"no temporal scaler"*) [ "$fx_tp" != 1 ] || bad "mutant $m skipped ($why) but the probe says temporal=1" ;;
					"refused in float16"*) [ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and mutant $m skipped ($why)" ;;
				esac
				probe_skipped=$((probe_skipped + 1))
				case ", $probe_skip_why, " in *", $why, "*) ;; *) probe_skip_why=${probe_skip_why:+$probe_skip_why, }$why ;; esac
				continue
			fi
			rm -rf "${tmp:?}/csmut"
			mkdir "${tmp:?}/csmut"
			case $m in
				fmtstock|hdrkept) mf=rmb_resource.m ;;
				fx*) mf=rmb_metalfx.m ;;
				*) mf=rmb_device.m ;;
			esac
			case $m in
				nulled) sed 's|rmb_layer.colorspace = rmb_cs_own;|rmb_layer.colorspace = NULL;|' "$rm_dir/$mf" ;;
				kept) sed 's|rmb_layer.colorspace = rmb_cs_own;|(void)0;|' "$rm_dir/$mf" ;;
				unretained) sed 's|CGColorSpaceRetain(rmb_cs_own);|(void)0;|' "$rm_dir/$mf" ;;
				detached) sed 's|rmb_cs_release();   /\* the view|(void)0;   /* the view|' "$rm_dir/$mf" ;;
				fmtstock) sed 's|return (v == \[NSNull null\]) ? nil : v;|return (v == [NSNull null]) ? ps : v;|' "$rm_dir/$mf" ;;
				unwritten) sed 's|if (!cmd \|\| !drawable \|\| !region)|if (!cmd \|\| !drawable \|\| (region < 0))|' "$rm_dir/$mf" ;;
				failframe) sed 's|(hdr \&\& (!have_pso \|\| rmb_hdr_dead))|(hdr \&\& !have_pso)|' "$rm_dir/$mf" ;;
				hdrattach) sed 's|rmb_detach();   /\* a failed float16 path stays off|rmb_detach(); rmb_hdr_dead = 0;   /* a failed float16 path stays off|' "$rm_dir/$mf" ;;
				hdrkept) sed 's|rmb_hdr_retry();   /\* with the caches|(void)0;   /* with the caches|' "$rm_dir/$mf" ;;
				fxlinear) sed 's|MTLFXSpatialScalerColorProcessingModeHDR;|MTLFXSpatialScalerColorProcessingModeLinear;|' "$rm_dir/$mf" ;;
				fxtemporal8) sed 's|d.outputTextureFormat = f;   /\* the temporal output|d.outputTextureFormat = RMB_FX_COLOR;   /* the temporal output|' "$rm_dir/$mf" ;;
				fxnonote) sed 's|rmb_fx_tell(rm_hdr_fx_note((int)f), mode, s);|(void)0;|' "$rm_dir/$mf" ;;
				hudguard) sed -e 's/(!rmb_hud_want \&\& !rmb_hud_layer)/0/' -e 's/if (rmb_hud_layer)$/if (1)/' "$rm_dir/$mf" ;;
				hudleft) sed 's|rmb_hud_want = 0;|(void)0;|' "$rm_dir/$mf" ;;
			esac > "${tmp:?}/csmut/$mf"
			if cmp -s "$rm_dir/$mf" "${tmp:?}/csmut/$mf"; then
				bad "the colour-space mutant ($m) of $mf changed nothing"
				continue
			fi
			rc=0
			probe_run "${tmp:?}/csmut" "${tmp:?}/rmb_cs_mutant" || rc=$?
			if [ "$rc" = 99 ]; then
				cat "${tmp:?}/probe.out"
				bad "the colour-space mutant ($m) does not compile"
			elif [ "$rc" = 0 ]; then
				bad "the colour-space probe passes a mutant of $mf ($m)"
			else
				probe_mutants=$((probe_mutants + 1))
			fi
		done
		fi
		probe="$probe; $probe_mutants colour-space mutants refused"
		[ "$probe_skipped" = 0 ] || probe="$probe, $probe_skipped skipped ($probe_skip_why)"
	fi
fi
seg 21 "; colour space ${probe}"

# (f2) FIX133: the probe's cases hold for every draw and present only when each bind of a
# frame pipeline goes through rmb_fmt_bind and its result is tested (a draw is skipped when it
# binds nothing), and the frame's present goes through rmb_present_written
for f in "$rm_dir"/rmb_*.m; do
	if strip "$f" | grep -n 'setRenderPipelineState:rmb_fmt_pipe(' > "${tmp:?}/fmtbind.out"; then
		bad "$f binds rmb_fmt_pipe's pipeline itself, not through rmb_fmt_bind: $(head -n 1 "${tmp:?}/fmtbind.out")"
	fi
	[ "$f" = "$rm_dir/rmb_resource.m" ] && continue
	if strip "$f" | grep 'rmb_fmt_bind(' | grep -vE 'if \(!?rmb_fmt_bind\(' > "${tmp:?}/fmtbind.out"; then
		bad "$f calls rmb_fmt_bind without testing its result: $(head -n 1 "${tmp:?}/fmtbind.out")"
	fi
done
if strip "$rm_dir/rmb_encode.m" | grep -n 'presentDrawable' > "${tmp:?}/fmtbind.out"; then
	bad "rmb_encode.m presents a drawable itself, not through rmb_present_written: $(head -n 1 "${tmp:?}/fmtbind.out")"
fi

# (a2) FIX98: the water mark's blend factors are defined once (common/mtl_rtw_math.h:
# MTL_RTW_MARK_SRC_FACTOR and MTL_RTW_MARK_DST_FACTOR, which the host test's
# mtl_rtw_mark_blend evaluates), and the pipeline sets the normal attachment's alpha factors
# from them: a literal MTLBlendFactor there is a second definition that can drift.
blend_ok() { # <file>: 0 when the mark pipeline's two alpha factors come from the macros, none is a literal, and the factor mapping is pinned
	strip "$1" | awk '
	/^rmb_rtw_mark_pipe\(/ { on = 1 }
	on { print }
	on && /^}/ { on = 0 }' > "${tmp:?}/blend.code"
	strip "$1" | awk '
	/^rmb_rtw_factor\(/ { on = 1 }
	on { print }
	on && /^}/ { on = 0 }' > "${tmp:?}/factor.code"
	[ -s "${tmp:?}/blend.code" ] && [ -s "${tmp:?}/factor.code" ] &&
	[ "$(grep -cE 'colorAttachments\[1\]\.sourceAlphaBlendFactor = rmb_rtw_factor\(MTL_RTW_MARK_SRC_FACTOR\);' "${tmp:?}/blend.code")" = 1 ] &&
	[ "$(grep -cE 'colorAttachments\[1\]\.destinationAlphaBlendFactor = rmb_rtw_factor\(MTL_RTW_MARK_DST_FACTOR\);' "${tmp:?}/blend.code")" = 1 ] &&
	[ "$(grep -cE 'colorAttachments\[1\]\.(source|destination)AlphaBlendFactor =' "${tmp:?}/blend.code")" = 2 ] &&
	[ "$(awk '/case MTL_RTW_BF_ONE:/ { getline; print }' "${tmp:?}/factor.code" | tr -d '[:space:]')" = "returnMTLBlendFactorOne;" ] &&
	[ "$(awk '/case MTL_RTW_BF_SRC_ALPHA:/ { getline; print }' "${tmp:?}/factor.code" | tr -d '[:space:]')" = "returnMTLBlendFactorSourceAlpha;" ]
}
blend_mutants=0
if ! blend_ok "$rm_dir/rmb_rtwater.m"; then
	bad "$rm_dir/rmb_rtwater.m: the water mark's alpha blend factors do not both come from MTL_RTW_MARK_SRC_FACTOR and MTL_RTW_MARK_DST_FACTOR, or rmb_rtw_factor's mapping is not pinned"
else
	sed 's/destinationAlphaBlendFactor = rmb_rtw_factor(MTL_RTW_MARK_DST_FACTOR)/destinationAlphaBlendFactor = MTLBlendFactorSourceAlpha/' \
		"$rm_dir/rmb_rtwater.m" > "${tmp:?}/blend-mutant1.m"
	sed 's/sourceAlphaBlendFactor = rmb_rtw_factor(MTL_RTW_MARK_SRC_FACTOR)/sourceAlphaBlendFactor = rmb_rtw_factor(MTL_RTW_BF_ONE)/' \
		"$rm_dir/rmb_rtwater.m" > "${tmp:?}/blend-mutant2.m"
	sed 's/return MTLBlendFactorSourceAlpha;/return MTLBlendFactorOneMinusSourceAlpha;/' \
		"$rm_dir/rmb_rtwater.m" > "${tmp:?}/blend-mutant3.m"
	sed 's/^\(\td\.colorAttachments\[1\]\.destinationAlphaBlendFactor = rmb_rtw_factor(MTL_RTW_MARK_DST_FACTOR);\)$/\1\n\td.colorAttachments[1].destinationAlphaBlendFactor = rmb_rtw_factor(MTL_RTW_BF_ONE);/' \
		"$rm_dir/rmb_rtwater.m" > "${tmp:?}/blend-mutant4.m"
	if [ "$mskip" != 1 ]; then
	for n in 1 2 3 4; do
		if cmp -s "$rm_dir/rmb_rtwater.m" "${tmp:?}/blend-mutant$n.m"; then
			bad "the blend-factor mutant $n changed nothing"
		elif blend_ok "${tmp:?}/blend-mutant$n.m"; then
			bad "the blend-factor check passes a mutant ($n)"
		else
			blend_mutants=$((blend_mutants + 1))
		fi
	done
	fi
	# a literal on another pipeline's attachment 1 is not the mark's: it must pass
	sed 's/^\(\td\.colorAttachments\[1\]\.writeMask = MTLColorWriteMaskNone;\)$/\1\n\td.colorAttachments[1].sourceAlphaBlendFactor = MTLBlendFactorOne;/' \
		"$rm_dir/rmb_rtwater.m" > "${tmp:?}/blend-other.m"
	if cmp -s "$rm_dir/rmb_rtwater.m" "${tmp:?}/blend-other.m"; then
		bad "the other-pipeline blend case changed nothing"
	elif ! blend_ok "${tmp:?}/blend-other.m"; then
		bad "the blend-factor check refuses a literal factor on another pipeline"
	fi
fi
seg 18 "; blend factors once, $blend_mutants mutants refused"

if [ -n "$skip" ]; then
	: # the guard and the skip line are above (FIX241)
else
	mkdir "${tmp:?}/tree"
	cp -R Makefile src "${tmp:?}/tree/"
	mkdir "${tmp:?}/tree/third_party"
	cp third_party/sdl3.make "${tmp:?}/tree/third_party/"
	# the sun's per-map table, which rm_rtsunscene.c builds in (TASK56)
	mkdir "${tmp:?}/tree/scripts"
	cp -R scripts/rt "${tmp:?}/tree/scripts/"
	ln -s "$PWD/third_party/SDL3" "${tmp:?}/tree/third_party/SDL3"
	if ! (unset MAKEFLAGS GNUMAKEFLAGS MFLAGS; make -C "${tmp:?}/tree" -j"$jobs" ref_metal) > "${tmp:?}/build.out" 2>&1; then
		tail -n 30 "${tmp:?}/build.out"
		bad "make ref_metal failed"
	elif [ ! -f "${tmp:?}/tree/release/ref_metal.dylib" ]; then
		bad "make ref_metal wrote no release/ref_metal.dylib"
	elif [ ! -s "${tmp:?}/tree/release/ref_metal.metallib" ]; then
		bad "make ref_metal wrote no release/ref_metal.metallib"
	else
		libs=$(otool -L "${tmp:?}/tree/release/ref_metal.dylib" 2>&1) || bad "otool -L failed on ref_metal.dylib"
		case $libs in *Metal.framework*) ;; *) bad "ref_metal.dylib does not link Metal";; esac
		case $libs in *QuartzCore.framework*) ;; *) bad "ref_metal.dylib does not link QuartzCore";; esac
		case $libs in *OpenGL.framework*) bad "ref_metal.dylib links OpenGL";; esac
		case $libs in *libSDL3*) bad "ref_metal.dylib links an SDL of its own";; esac
		# MetalFX (decision 0011): linked, and weak, as a target OS may lack it
		weak=$(otool -l "${tmp:?}/tree/release/ref_metal.dylib" 2>&1 | awk '/cmd LC_LOAD_WEAK_DYLIB/ { w = 1 } w && / name / { print $2; w = 0 }')
		case $weak in *MetalFX.framework*) ;; *) bad "ref_metal.dylib does not weak-link MetalFX";; esac
	fi
	rc=0
	(unset MAKEFLAGS GNUMAKEFLAGS MFLAGS; make -C "${tmp:?}/tree" -s ref_metal YQ2_OSTYPE=Linux) > "${tmp:?}/other.out" 2>&1 || rc=$?
	if [ "$rc" = 0 ] || ! grep -q 'macOS' "${tmp:?}/other.out"; then
		tail -n 5 "${tmp:?}/other.out"
		bad "make ref_metal on another OS does not fail naming macOS"
	fi
	build="ref_metal built"
fi
seg 24 "; $build"

# (n) TASK261: no build of ref_metal.metallib uses fast math, so a float compare written so that a NaN fails means it,
# and a new kernel has no list or helper to keep to (docs/runbook/TASK261.md). The mode is relaxed (FIX571): as fast,
# and it keeps NaNs and infinities. Fast is what the compiler does without an option, so a command that lost its option
# is as red as one that asks for fast math; the safe mode is refused as well, since it costs up to a sixth of a frame.
mode="math mode skipped"
if [ "$(uname -s)" != Darwin ] || ! command -v make >/dev/null 2>&1; then
	echo "check-ref-metal: the shaders' math mode skipped: not macOS, or no make"
else
	# a tree of links without config.mk, whose settings are this checkout's own
	mt=${tmp:?}/mode
	mkdir "$mt" "$mt/sdk"
	: > "$mt/sdk/SDKSettings.plist"
	for f in src third_party scripts stuff; do ln -s "$PWD/$f" "$mt/$f"; done
	cp Makefile "$mt/Makefile"
	find src -name '*.metal' | sort > "$mt/files"
	mode_files=$(($(wc -l < "$mt/files")))
	mode_sdk_names() { # <Makefile>: the SDK of each "ifeq" on $(IOS_SDK), "unread" (a build that fails) for one written otherwise
		awk '/^[[:space:]]*(else[[:space:]]+)?ifeq.*IOS_SDK[)}]/ {
				s = $0
				sub(/^.*ifeq[[:space:]]*[(][$][(]IOS_SDK[)][[:space:]]*,[[:space:]]*/, "", s)
				sub(/[[:space:]]*[)][[:space:]]*(#.*)?$/, "", s)
				print (s ~ /^[A-Za-z0-9]+$/) ? s : "unread"
			}' "$1" | sort -u
	}
	mode_sdks=$(mode_sdk_names Makefile)
	mode_builds="release debug app static"
	for f in $mode_sdks; do mode_builds="$mode_builds ios-$f"; done
	# shellcheck disable=SC2086 # a word list
	set -- $mode_builds
	mode_n=$#
	[ "$mode_files" -gt 0 ] || bad "no .metal file was found under src/"
	[ "$mode_n" -ge 8 ] || bad "$mode_n builds of ref_metal.metallib were found, fewer than the 8 it should ($mode_builds)"
	mode_runs() { # <Makefile of the tree> <build>...: the dry run of each build, side by side as make's jobs, into <build>.n
		mode_mk=$1
		shift
		printf '.PHONY: all %s\nall: %s\n' "$*" "$*" > "$mt/runs.mk"
		for f in "$@"; do
			case $f in
				release) mode_goal="ref_metal" ;;
				debug) mode_goal="ref_metal DEBUG=1" ;;
				app) mode_goal="macos-app" ;;
				static) mode_goal="client STATIC_MODULES=1" ;;
				# the commands name the SDK and do not read it, so a host without it proves them too
				ios-*) mode_goal="ios IOS_SDK=${f#ios-} IOS_SDK_PATH=sdk" ;;
			esac
			: > "$mt/$f.n"
			printf '%s:\n\t@unset MAKEFLAGS GNUMAKEFLAGS MFLAGS; make -n -B -f %s MAKE="make -f %s" METAL_SHADERS=yes %s > %s.n 2> %s.err || echo "mode: %s: make -n failed" >> %s.n\n' \
				"$f" "$mode_mk" "$mode_mk" "$mode_goal" "$f" "$f" "$f" "$f" >> "$mt/runs.mk"
		done
		(unset MAKEFLAGS GNUMAKEFLAGS MFLAGS MAKEFILES; make -C "$mt" -k -j"$jobs" -f runs.mk all) > "$mt/runs.out" 2>&1 || :
	}
	# an allow list: -ffp-model=fast, -fno-signed-zeros and others flag the instructions beside the relaxed mode, and a
	# response file (@file) hides what it holds, so whatever is not known here is left over and refused
	mode_why() { # <build>...: one line per shader that a build compiles with other options, or not at all
		for f in "$@"; do
			awk -v b="$f" '
				NR == FNR { want[$0] = 1; next }
				/^mode: / { print; next }
				/(^|[ \/])metal( |$)/ {
					f = o = ""
					for (i = (($1 == "xcrun") && ($2 == "-sdk") && ($4 == "metal")) ? 5 : 1; i <= NF; i++) {
						if (($i ~ /^-(c|o|MF)$/) && ($(i + 1) ~ /^[A-Za-z0-9_.\/]/)) {
							if ($i == "-c") f = $(i + 1)
							i++
						} else if (($i != "-MMD") && ($i != "-MP") && ((b != "app") || ($i !~ /^-mmacosx-version-min=[0-9.]+$/))) {
							o = o " " $i
							if ($i ~ /[.]metal$/) f = $i
						}
					}
					if (f !~ /[.]metal$/) next
					seen[f] = 1
					if (o != " -fmetal-math-mode=relaxed")
						print "mode: " b ": " f " is compiled with" (o == "" ? " no math option, which is fast" : o)
				}
				END { for (f in want) if (!(f in seen)) print "mode: " b ": " f " is not compiled" }' "$mt/files" "$mt/$f.n" 2>&1
		done | sort
	}
	mode_recipes() { # <Makefile>: a line when it does not hold one recipe line that compiles a shader
		f=$(grep -cE '^	.*[[:space:]/]metal[[:space:]]+[-$@"]' "$1") || :
		[ "$f" = 1 ] || echo "mode: $f recipe lines compile a shader, not the 1 whose options this check reads"
	}
	mode_text() { # <directory>: a line for each line under it that holds a pragma, but a clang diagnostic's, or a float control
		(cd "$1" && find . -type f -exec grep -nE '[Pp]ragma|float_control|FP_CONTRACT' /dev/null {} +) |
			grep -vE '^[^:]*:[0-9]+:[[:space:]]*#[[:space:]]*pragma clang diagnostic (push|pop|ignored "-W[a-z-]+")[[:space:]]*$' |
			sed 's|^\./|mode: |' | sort
	}
	# shellcheck disable=SC2086 # a word list
	mode_runs Makefile $mode_builds
	# shellcheck disable=SC2086 # a word list
	{ mode_why $mode_builds; mode_recipes Makefile; } > "$mt/why"
	if [ -s "$mt/why" ]; then
		cat "$mt/why"
		tail -n 3 "$mt"/*.err
		bad "a build of ref_metal.metallib does not compile every shader with relaxed math (METAL_FAST_MATH=relaxed, the Makefile's default)"
	fi
	# a pragma may leave no trace in the library (a guard that folds to a constant), or be under an #if of a platform whose library is not read
	mode_text "$rm_dir" > "$mt/why"
	if [ -s "$mt/why" ]; then
		cat "$mt/why"
		bad "a file under $rm_dir sets how its floats are computed, or holds a pragma that is not known here"
	fi
	mode_mut=0 mode_due=14
	mode_refused() { # <mutant>: the check says of it what $mt/want holds, and nothing else
		if [ -s "$mt/want" ] && cmp -s "$mt/why" "$mt/want"; then
			mode_mut=$((mode_mut + 1))
		else
			diff "$mt/want" "$mt/why" | head -n 10
			bad "the math mode mutant ($1) is not refused by its own lines"
		fi
	}
	mode_all() { # <build> [<options>]: a line for each file
		sed "s|.*|mode: $1: & is compiled with ${2:-no math option, which is fast}|" "$mt/files"
	}
	if [ "$mskip" != 1 ]; then
		# the default put back
		sed 's/^METAL_FAST_MATH:=relaxed$/METAL_FAST_MATH:=yes/' Makefile > "$mt/Makefile.default"
		# the slow one
		sed 's/^METAL_FAST_MATH:=relaxed$/METAL_FAST_MATH:=no/' Makefile > "$mt/Makefile.safe"
		# one build: the bundle's shaders lose the mode as they get their system version
		sed 's/^REFMETAL_MATH_FLAGS += \$(MACOS_MIN_FLAGS)$/REFMETAL_MATH_FLAGS := $(MACOS_MIN_FLAGS)/' Makefile > "$mt/Makefile.app"
		# the iOS builds: flags of their own
		awk '{ print } $0 == "METAL_SDK := $(IOS_SDK)" { print "override REFMETAL_MATH_FLAGS :=" }' Makefile > "$mt/Makefile.ios"
		# one file
		{ cat Makefile; echo "\$(BUILDDIR)/ref_metal/$rm_dir/rm_rtsun.air : REFMETAL_MATH_FLAGS += -ffast-math"; } > "$mt/Makefile.file"
		# a file that no library holds
		grep -v '/rm_rtdir\.air ' Makefile > "$mt/Makefile.unlisted"
		# a recipe that no build above runs
		{ cat Makefile; printf 'other.air:\n\txcrun -sdk macosx metal -c x.metal -o $@\n'; } > "$mt/Makefile.recipe"
		{ cat Makefile; printf 'other.air:\n\txcrun metal -c x.metal -o $@\n'; } > "$mt/Makefile.bare"
		# an option beside the relaxed mode that is no math option by its name: the bundle's shaders, and the iOS builds'
		sed 's/^REFMETAL_MATH_FLAGS += \$(MACOS_MIN_FLAGS)$/& -ffp-model=fast/' Makefile > "$mt/Makefile.model-app"
		awk '{ print } $0 == "METAL_SDK := $(IOS_SDK)" { print "override REFMETAL_MATH_FLAGS := -fmetal-math-mode=relaxed -ffp-model=fast" }' \
			Makefile > "$mt/Makefile.model-ios"
		# options in a file
		{ cat Makefile; echo "REFMETAL_MATH_FLAGS += @flags"; } > "$mt/Makefile.response"
		# a fifth SDK, its condition without the space, with flags of its own
		awk '$0 == "else ifeq ($(IOS_SDK), xrsimulator)" { print "else ifeq ($(IOS_SDK),watchsimulator)\noverride REFMETAL_MATH_FLAGS :=" } { print }' \
			Makefile > "$mt/Makefile.fifth"
		for m in default safe app ios file unlisted recipe bare model-app model-ios response fifth; do
			! cmp -s Makefile "$mt/Makefile.$m" || bad "the math mode mutant ($m) changed nothing"
			case $m in
				default) set -- release; mode_all release ;;
				safe) set -- release; mode_all release "-fmetal-math-mode=safe" ;;
				app) set -- app release; mode_all app ;;
				ios) set -- ios-iphoneos release; mode_all ios-iphoneos ;;
				file) set -- static; echo "mode: static: $rm_dir/rm_rtsun.metal is compiled with -fmetal-math-mode=relaxed -ffast-math" ;;
				unlisted) set -- debug; echo "mode: debug: $rm_dir/rm_rtdir.metal is not compiled" ;;
				recipe | bare) set --; echo "mode: 2 recipe lines compile a shader, not the 1 whose options this check reads" ;;
				model-app) set -- app release; mode_all app "-fmetal-math-mode=relaxed -ffp-model=fast" ;;
				model-ios)
					set --
					for f in $mode_sdks; do set -- "$@" "ios-$f"; mode_all "ios-$f" "-fmetal-math-mode=relaxed -ffp-model=fast"; done ;;
				response) set -- release; mode_all release "-fmetal-math-mode=relaxed @flags" ;;
				fifth)
					set --
					for f in $(mode_sdk_names "$mt/Makefile.fifth"); do set -- "$@" "ios-$f"; done
					mode_all ios-watchsimulator ;;
			esac > "$mt/want"
			[ $# = 0 ] || mode_runs "Makefile.$m" "$@"
			{ mode_why "$@"; mode_recipes "$mt/Makefile.$m"; } > "$mt/why"
			mode_refused "$m"
		done
		# a NaN test that a pragma in its function lets the compiler fold away: the library holds no instruction that shows it
		mkdir "$mt/folded" "$mt/ios"
		sed 's/^#define MTL_RTAO_MATH_H$/&\
static int rtao_nan(float f) {\
#pragma METAL fp math_mode(fast)\
	return f != f; }/; s/^#define MTL_RTAO_ISNAN isnan$/#define MTL_RTAO_ISNAN rtao_nan/' "$rm_dir/common/mtl_rtao_math.h" > "$mt/folded/a.h"
		# a pragma that the macOS library does not hold
		sed '1s/^/#if __is_target_os(ios)\
#pragma METAL fp math_mode(fast)\
#endif\
/' "$rm_dir/common/mtl_rtd_math.h" > "$mt/ios/a.h"
		for m in folded ios; do
			f=$(grep -n '^#pragma METAL fp math_mode(fast)$' "$mt/$m/a.h") || bad "the math mode mutant ($m) changed nothing"
			echo "mode: a.h:$f" > "$mt/want"
			mode_text "$mt/$m" > "$mt/why"
			mode_refused "$m, by its text"
		done
	fi
	mode="no pragma sets the math mode, relaxed math in $mode_files shaders of $mode_n builds"

	lib_why() { # <library>: one line per function that holds an instruction that assumes no NaN or no infinity
		if ! xcrun -sdk macosx metal-objdump -d "$1" > "$mt/dis" 2>&1; then
			echo "mode: metal-objdump cannot read ${1##*/}"
			return
		fi
		awk '/^define / { n++; f = $0; sub(/[(].*/, "", f); sub(/.*@/, "", f); next }
			/^[[:space:]]/ && / (fast|nnan|ninf) / && !(f in hit) { hit[f] = 1; print "mode: " f " holds instructions that assume no NaN or no infinity" }
			END { if (!n) print "mode: the library holds no function" }' "$mt/dis" | sort
	}
	mode_lib=${tmp:?}/tree/release/ref_metal.metallib
	if [ ! -s "$mode_lib" ] || ! xcrun -sdk macosx -f metal-objdump >/dev/null 2>&1; then
		[ "${CHECK_REF_METAL_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_REQUIRE=1 and the built library cannot be read: no ref_metal.metallib (${skip:-the build failed}) or no metal-objdump"
		echo "check-ref-metal: the math mode of the built library skipped: no ref_metal.metallib (${skip:-the build failed}) or no metal-objdump"
	else
		lib_why "$mode_lib" > "$mt/why"
		mode="$mode and in the $(grep -c '^define ' "$mt/dis") functions of the built library"
		if [ -s "$mt/why" ]; then
			cat "$mt/why"
			bad "ref_metal.metallib, as built, holds instructions that assume no NaN or no infinity"
		fi
		clamp_why() { # <the directory that holds common/>: what mtl_clamp_range compiles to, when it is not two compares and no call
			printf '%s\n' '#include <metal_stdlib>' 'using namespace metal;' '#include "common/mtl_shader_math.h"' \
				'kernel void clamp_probe(device float *f [[buffer(0)]]) { f[0] = mtl_clamp_range(f[1], f[2], f[3]); }' > "$mt/clamp.metal"
			if ! xcrun -sdk macosx metal "$mtl_math" -S -emit-llvm -I"$1" "$mt/clamp.metal" -o "$mt/clamp.ll" > "$mt/clamp.out" 2>&1; then
				cat "$mt/clamp.out"
				echo "mode: mtl_clamp_range does not compile"
				return
			fi
			awk '/^[[:space:]].* call / { f = $0; sub(/^[^@]*@/, "", f); sub(/[(].*/, "", f); print "mode: mtl_clamp_range calls " f }
				/^[[:space:]].* fcmp / { n++ }
				END { if (n != 2) print "mode: mtl_clamp_range holds " n + 0 " float compares, not 2" }' "$mt/clamp.ll" | sort
		}
		clamp_why "$rm_dir" > "$mt/why"
		if [ -s "$mt/why" ]; then
			cat "$mt/why"
			bad "mtl_clamp_range counts on more than compares for a NaN"
		fi
		mode="$mode, mtl_clamp_range two compares"
		# FIX571: a test for a NaN or an infinity that relaxed math folds away. x - x == 0.0f is one: the compiler may take
		# x - x for 0 (reassoc, nsz), so the folded code carries no flag that lib_why looks for. Each shader is compiled to
		# LLVM text in safe math, which folds nothing, and in the build's mode, and its NaN tests are counted in both: an
		# integer test of the exponent bits (isfinite, isnan, the MTL_RTT_BITS helpers), an ordered or unordered compare,
		# a compare of a value with itself and of x - x with 0. Fewer in the build's mode is a folded guard, but for
		# guard_known: a test both of whose outcomes relaxed math made one value, so that nothing is left to guard.
		#   rm_rtwdenoise, rm_rtwater_lo: mtl_rtd_rresult asks mtl_rtd_result at the strength 1, where
		#   v + 1 * (mean - v) is the mean itself once it may be reassociated, the value that "v is not finite" returns too
		guard_known="rm_rtwater_lo.metal 3
rm_rtwdenoise.metal 3"
		guard_count() { # <LLVM text>: how many NaN tests it holds
			awk '/^define / { split("", self) }
				/ = fsub / { a = $(NF - 1); sub(/,$/, "", a); if (a == $NF) self[$1] = 1 }
				/ = icmp .* -?213909504[01]$/ { n++; next }
				/ = fcmp / { a = $(NF - 1); sub(/,$/, "", a); if (/ (ord|uno) float / || (a == $NF) || (a in self)) n++ }
				END { print n + 0 }' "$1"
		}
		guard_why() { # <the directory that holds the shaders and common/> <shader>...: a line per shader with a folded NaN test
			guard_d=$1
			shift
			rm -rf "${mt:?}/guard"
			mkdir "$mt/guard"
			for f in "$@"; do
				printf '%s\n' "safe ${f##*/}" "${mtl_math#-fmetal-math-mode=} ${f##*/}"
			done | (cd "$guard_d" && xargs -P "$jobs" -L 1 sh -c '
				xcrun -sdk macosx metal "-fmetal-math-mode=$2" -S -emit-llvm -I. "$3" -o "$1/$3.$2.ll" > "$1/$3.$2.out" 2>&1 || : > "$1/$3.$2.failed"' sh "$mt/guard") > "$mt/guard/xargs.out" 2>&1 ||
				echo "mode: the shaders were not all compiled to count their NaN tests"
			for f in "$@"; do
				f=${f##*/}
				set_m=${mtl_math#-fmetal-math-mode=}
				if [ -e "$mt/guard/$f.safe.failed" ] || [ -e "$mt/guard/$f.$set_m.failed" ] || [ ! -s "$mt/guard/$f.safe.ll" ] || [ ! -s "$mt/guard/$f.$set_m.ll" ]; then
					echo "mode: $f does not compile to LLVM text in safe and in $set_m math"
					continue
				fi
				guard_s=$(guard_count "$mt/guard/$f.safe.ll")
				guard_r=$(guard_count "$mt/guard/$f.$set_m.ll")
				guard_k=$(printf '%s\n' "$guard_known" | awk -v f="$f" '$1 == f { print $2 }')
				[ "$((guard_s - guard_r))" = "${guard_k:-0}" ] ||
					echo "mode: $f holds $guard_s NaN tests in safe math and $guard_r in $set_m, $((guard_s - guard_r)) fewer, not the ${guard_k:-0} that are known"
				guard_tests=$((guard_tests + guard_r))
			done
		}
		guard_tests=0
		# shellcheck disable=SC2046 # a word list: the shaders of the renderer
		guard_why "$rm_dir" $(find "$rm_dir" -maxdepth 1 -name '*.metal' | sort) > "$mt/why"
		if [ -s "$mt/why" ]; then
			cat "$mt/why"
			bad "a shader's test for a NaN or an infinity is folded away by the math mode: write it as mtl_rtt_finite or isfinite, not with arithmetic"
		fi
		[ "$guard_tests" -gt 0 ] || bad "the shaders hold no NaN test in the build's math mode, so the count reads nothing"
		mode="$mode, $guard_tests NaN tests as many as in safe math but $(printf '%s\n' "$guard_known" | awk '{ n += $2 } END { print n + 0 }') known"
		# the library again with one file fast: by a pragma in a header it reaches, which no command line shows, and by its option
		if [ "$mskip" != 1 ]; then
		mode_due=18
		for m in pragma option; do
			cp "$rm_dir/rm_rtwdenoise.metal" "$mt/one.metal"
			cp -R "$rm_dir/common" "$mt/"
			o=-fmetal-math-mode=fast
			if [ "$m" = pragma ]; then
				o=$mtl_math
				{ echo "#pragma METAL fp math_mode(fast)"; cat "$rm_dir/common/mtl_rtd_math.h"; } > "$mt/common/mtl_rtd_math.h"
			fi
			# shellcheck disable=SC2046 # a word list: the build's own objects
			if ! xcrun -sdk macosx metal "$o" -c -I"$rm_dir" "$mt/one.metal" -o "$mt/one.air" > "$mt/one.out" 2>&1 ||
				! xcrun -sdk macosx metallib "$mt/one.air" -o "$mt/one.metallib" >> "$mt/one.out" 2>&1 ||
				! xcrun -sdk macosx metallib $(find "${tmp:?}/tree/build/release/ref_metal" -name '*.air' ! -name rm_rtwdenoise.air) "$mt/one.air" \
					-o "$mt/all.metallib" >> "$mt/one.out" 2>&1; then
				cat "$mt/one.out"
				bad "the math mode mutant ($m) does not build, so it tests nothing"
				continue
			fi
			# what the whole library is refused for is that file's functions
			lib_why "$mt/one.metallib" > "$mt/want"
			lib_why "$mt/all.metallib" > "$mt/why"
			mode_refused "$m"
		done
		# the clamp by the library's max and min again
		sed 's/^	return (v > lo) ? ((v < hi) ? v : hi) : lo;$/	return fmin(fmax(v, lo), hi);/' \
			"$rm_dir/common/mtl_shader_math.h" > "$mt/common/mtl_shader_math.h"
		! cmp -s "$rm_dir/common/mtl_shader_math.h" "$mt/common/mtl_shader_math.h" || bad "the math mode mutant (fmax) changed nothing"
		printf 'mode: mtl_clamp_range %s\n' "calls air.fast_fmax.f32" "calls air.fast_fmin.f32" "holds 0 float compares, not 2" > "$mt/want"
		clamp_why "$mt" > "$mt/why"
		mode_refused fmax
		# the guard of the warp index written with arithmetic again (FIX571, review B1): four tests folded in the two kernels
		rm -rf "${mt:?}/selfsub"
		mkdir "$mt/selfsub"
		cp -R "$rm_dir/common" "$mt/selfsub/"
		cp "$rm_dir/rm_rtwater.metal" "$mt/selfsub/"
		sed 's/^	if (!mtl_rtt_finite(x))$/	if (!(x - x == 0.0f))/' "$rm_dir/common/mtl_rtw_math.h" > "$mt/selfsub/common/mtl_rtw_math.h"
		! cmp -s "$rm_dir/common/mtl_rtw_math.h" "$mt/selfsub/common/mtl_rtw_math.h" || bad "the math mode mutant (selfsub) changed nothing"
		guard_why "$rm_dir" "$rm_dir/rm_rtwater.metal" > "$mt/why"
		[ ! -s "$mt/why" ] || bad "the math mode mutant (selfsub) has a control that is red without it"
		guard_s=$(guard_count "$mt/guard/rm_rtwater.metal.safe.ll")
		echo "mode: rm_rtwater.metal holds $guard_s NaN tests in safe math and $((guard_s - 4)) in ${mtl_math#-fmetal-math-mode=}, 4 fewer, not the 0 that are known" > "$mt/want"
		guard_why "$mt/selfsub" "$mt/selfsub/rm_rtwater.metal" > "$mt/why"
		mode_refused selfsub
		fi
	fi
	[ "$mskip" = 1 ] || [ "$mode_mut" = "$mode_due" ] || bad "the math mode check refused $mode_mut of its $mode_due mutants by their own lines"
	mode="$mode, $mode_mut mutants refused by their own lines"
fi
seg 24.5 "; $mode"

# (f3) TASK196 HD6: the ray-traced light's limit. At r_hdr 0 it is exactly 1 and every light texture is
# RGBA16Unorm; under r_hdr 1 it is RM_HDR_LIGHT_MAX and they are RGBA16Float.
#   1. tests/metal/rm_hdrlight_test.c: the decision (rm_pure.c) and each clamp of the shared headers that takes the
#      limit, with a mutant of each channel's that it must fail.
#   2. Every place a shader or a back end hands the limit on, pinned: its line once in its function (hp_count), with a
#      mutant that hands on another value, refused by its own pin. Presence pins, as (hp_pins) above.
#   3. tests/metal/rmb_light_probe.m, on the GPU with no window: the real back ends trace and resolve a sunlit pixel
#      at r_hdr 0, 1, 0, 1, above 1 and at most 1 in turn, with every light and pipeline of the format in force;
#      with mutants of each format site, of the live switch and of the limit, which it must fail. It reads the
#      metallib section (b) built, so it is skipped where the Metal compiler is missing. FIX379: with MTL_RT_STAGE_FAIL
#      it also draws the shadows, the AO, the sun and the water behind a refused render-stage pass, equal to the
#      compute path's view to the byte; one mutant for each effect drops the dispatch that takes the pass's place.
#      TASK420: it also draws the sun over nine tiles from that library and from one built here without the tiles'
#      skips (hl_off), the same to the byte, with mutants of the back end and of the two kernels.
#      TASK435: and it counts the work that the looks leave out, which no picture shows, with the kernels' counts of
#      r_rt_stats, the threads each kernel is given and a library that counts the rest (hl_count), and draws a small
#      map by the cells' lists and by a walk over all lights, the same to the byte. docs/runbook/TASK435.md.
#      FIX582: and a wall with r_detail as Ray traced draws it, whose packed tilt the trace must read: a wall that leans
#      to the lamp is lighter than a flat one and one that leans away darker. docs/runbook/FIX582.md.
# The tables' fields are parted by "~": file, function, (the pinned line,) what the mutant takes out, what it puts in.
hl_build() { # <dir>: 0 when the test builds against the headers and rm_pure.c of <dir>
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$1/t" "$1/tests/metal/rm_hdrlight_test.c" \
		"$1/$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
		src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1
}
hl_run() { # <dir>: 0 when the test builds and passes
	hl_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
hdrlight="" hl_mutants=0 hl_rows=0 hl_pins=0 hl_pmut=0
mkdir -p "${tmp:?}/hl/$rm_dir" "${tmp:?}/hl/tests/metal"
cp -R "$rm_dir/common" "$rm_dir/header" "$rm_dir/rm_pure.c" "${tmp:?}/hl/$rm_dir/"
cp -R src/client/refresh/constants "${tmp:?}/hl/src/client/refresh/"
cp tests/metal/rm_hdrlight_test.c "${tmp:?}/hl/tests/metal/"
if ! hl_build "${tmp:?}/hl"; then
	cat "${tmp:?}/cc.out"
	bad "tests/metal/rm_hdrlight_test.c does not compile"
elif ! hl_run "${tmp:?}/hl"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_hdrlight_test.c failed"
else
	hdrlight=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_hdrlight_test: //')
	case $hdrlight in *", 0 failed") ;; *) bad "tests/metal/rm_hdrlight_test.c printed no result line"; hdrlight="";; esac
fi
cat > "${tmp:?}/hl/clamps" <<'EOF'
rm_pure.c~rm_hdr_light_max~RM_HDR_LIGHT_MAX : 1.0f~RM_HDR_LIGHT_MAX : RM_HDR_LIGHT_MAX
rm_pure.c~rm_hdr_light_max~active ? RM_HDR_LIGHT_MAX~active ? 1.0f
rm_pure.c~rm_hdr_light_format~: RM_FMT_RGBA16;~: RM_FMT_RGBA16F;
rm_pure.c~rm_hdr_light_format~active ? RM_FMT_RGBA16F~active ? RM_FMT_RGBA16
common/mtl_shader_math.h~mtl_light_clamp~((v < lim) ? v : lim)~((v < lim / lim) ? v : lim / lim)
common/mtl_shader_math.h~mtl_light_clamp~((v < lim) ? v : lim)~((v < lim) ? v : v)
common/mtl_shader_math.h~mtl_light_clamp~(v > 0.0f) ?~!(v <= 0.0f) ?
common/mtl_shader_math.h~mtl_world_lm_max~(d.r * l.r * scale, lim)~(d.r * l.r * scale, 1.0f)
common/mtl_shader_math.h~mtl_world_lm_max~(d.g * l.g * scale, lim)~(d.g * l.g * scale, 1.0f)
common/mtl_shader_math.h~mtl_world_lm_max~(d.b * l.b * scale, lim)~(d.b * l.b * scale, 1.0f)
common/mtl_gbuf_math.h~mtl_gb_resolve~env, scale, lim)~env, scale, lim / lim)
common/mtl_rtsun_math.h~mtl_rtsun_light~(base.r + sr * k, lim)~(base.r + sr * k, 1.0f)
common/mtl_rtsun_math.h~mtl_rtsun_light~(base.g + sg * k, lim)~(base.g + sg * k, 1.0f)
common/mtl_rtsun_math.h~mtl_rtsun_light~(base.b + sb * k, lim)~(base.b + sb * k, 1.0f)
common/mtl_shader_math.h~mtl_light_hold~(c.r < m) ? c.r * k : lim~lim
common/mtl_shader_math.h~mtl_light_hold~(c.g < m) ? c.g * k : lim~(c.g < lim) ? c.g : lim
common/mtl_shader_math.h~mtl_light_hold~(c.b < m) ? c.b * k : lim~c.b
common/mtl_gbuf_math.h~mtl_gb_held~material == MTL_GB_MAT_WORLD~material != MTL_GB_MAT_NONE
common/mtl_gbuf_math.h~mtl_gb_held~ && (lim > top)~ || (lim > top)
common/mtl_gbuf_math.h~mtl_gb_held~(lim > top)~(lim > 9.0f * top)
common/mtl_rtdir_math.h~mtl_rtdir_self_pack~if ((m > MTL_RTDIR_SELF_MAX)~if ((m > 1.0e29f)
common/mtl_rtdir_math.h~mtl_rtdir_light~mtl_light_hold(c, lim)~mtl_light_hold(c, lim / lim)
common/mtl_rtdir_math.h~mtl_rtdir_light~mtl_light_hold(c, lim)~mtl_light_hold(c, lim + 1.0f)
common/mtl_rtsky_math.h~mtl_rtsky_light~mtl_light_hold(c, lim)~mtl_light_hold(c, lim / lim)
common/mtl_rtsky_math.h~mtl_rtsky_light~mtl_light_hold(c, lim)~mtl_light_hold(c, lim + 1.0f)
common/mtl_rtp_math.h~mtl_rtp_light_ok~(v, lim)~(v, lim / lim)
common/mtl_rtp_math.h~mtl_rtp_clamp~MTL_RTT_BITS(lim)~MTL_RTT_BITS_1
common/mtl_rtp_math.h~mtl_rtp_clamp~? lim : v~? 1.0f : v
common/mtl_rtp_math.h~mtl_rtp_reject~(h.r, lim)~(h.r, 1.0f)
common/mtl_rtp_math.h~mtl_rtp_reject~(h.g, lim)~(h.g, 1.0f)
common/mtl_rtp_math.h~mtl_rtp_reject~(h.b, lim)~(h.b, 1.0f)
common/mtl_rtp_math.h~mtl_rtp_pixel~(cur.r, lim)~(cur.r, 1.0f)
common/mtl_rtp_math.h~mtl_rtp_pixel~(cur.g, lim)~(cur.g, 1.0f)
common/mtl_rtp_math.h~mtl_rtp_pixel~(cur.b, lim)~(cur.b, 1.0f)
common/mtl_rtpd_math.h~mtl_rtpd_result~h.r, h.a), lim)~h.r, h.a), 1.0f)
common/mtl_rtpd_math.h~mtl_rtpd_result~h.g, h.a), lim)~h.g, h.a), 1.0f)
common/mtl_rtpd_math.h~mtl_rtpd_result~h.b, h.a), lim)~h.b, h.a), 1.0f)
common/mtl_rtmt_math.h~mtl_rtmt_pixel~alpha, lim)~alpha, lim / lim)
common/mtl_rts_math.h~mtl_rts_light~if (m > 1.0f)~if (m > 16.0f)
common/mtl_rts_math.h~mtl_rts_light~(m > 1.0f) ? 1.0f : m~m
common/mtl_rts_math.h~mtl_rts_resolve~mtl_light_clamp(tr, MTL_RTS_TERM_MAX)~tr
common/mtl_rts_math.h~mtl_rts_resolve~mtl_light_clamp(tg, MTL_RTS_TERM_MAX)~tg
common/mtl_rts_math.h~mtl_rts_resolve~mtl_light_clamp(tb, MTL_RTS_TERM_MAX)~tb
common/mtl_rts_math.h~mtl_rts_resolve~if (!(top > 1.0f))~if (top < 1.0f)
common/mtl_rts_math.h~mtl_rts_resolve~if (!(top > 1.0f))~if (top > 0.0f)
common/mtl_rts_math.h~mtl_rts_resolve~t.b), material, env, scale, lim)~t.b), material, env, scale, 16.0f)
common/mtl_rts_math.h~mtl_rts_resolve~(d, l, material, env, scale, lim)~(d, l, material, env, scale, top)
common/mtl_rts_math.h~mtl_rts_resolve~(d, l, material, env, scale, lim)~(d, l, material, env, scale, (t.r > 0.0f) ? top : lim)
common/mtl_rts_math.h~mtl_rts_resolve~(d, l, material, env, scale, lim)~(d, l, material, env, scale, 1.0f)
common/mtl_rts_math.h~mtl_rts_resolve~if (material != MTL_GB_MAT_WORLD)~if (material > MTL_GB_MAT_TRANS)
common/mtl_rts_math.h~mtl_rts_resolve~t.r /= 255.0f~t.r /= 254.0f
common/mtl_rts_math.h~mtl_rts_resolve~t.g /= 255.0f~t.g /= 254.0f
common/mtl_rts_math.h~mtl_rts_resolve~t.b /= 255.0f~t.b /= 254.0f
common/mtl_rts_math.h~mtl_rts_resolve~(d, t, material, env, scale, top)~(d, t, material, env, scale, lim)
common/mtl_rts_math.h~mtl_rts_resolve~(c.r + t.r, top)~(c.r + t.r, lim)
common/mtl_rts_math.h~mtl_rts_resolve~(c.g + t.g, top)~(c.g + t.g, lim)
common/mtl_rts_math.h~mtl_rts_resolve~(c.b + t.b, top)~(c.b + t.b, lim)
EOF
if [ "$mskip" != 1 ]; then
while IFS='~' read -r h_f h_fn h_from h_to; do
	hl_rows=$((hl_rows + 1))
	h_t=$(fn_sub "$rm_dir/$h_f" "$h_fn" "$h_from" "$h_to" "${tmp:?}/hl/$rm_dir/$h_f")
	if [ "$h_t" != 1 ] || cmp -s "$rm_dir/$h_f" "${tmp:?}/hl/$rm_dir/$h_f"; then
		bad "the light's limit mutant of $h_fn changed nothing, or its target is there $h_t times: $h_from"
	elif ! hl_build "${tmp:?}/hl"; then
		cat "${tmp:?}/cc.out"
		bad "the light's limit mutant of $h_fn ($h_from -> $h_to) does not compile, so it tests nothing"
	elif hl_run "${tmp:?}/hl"; then
		bad "tests/metal/rm_hdrlight_test.c passes the light's limit mutant of $h_fn ($h_from -> $h_to)"
	else
		hl_mutants=$((hl_mutants + 1))
	fi
	cp "$rm_dir/$h_f" "${tmp:?}/hl/$rm_dir/$h_f"
done < "${tmp:?}/hl/clamps"
fi
[ "$hl_mutants" = "$hl_rows" ] || bad "tests/metal/rm_hdrlight_test.c refused $hl_mutants of its $hl_rows mutants"

cat > "${tmp:?}/hl/pins" <<'EOF'
rm_rtsun.metal~rm_rtsun_px_light~c = mtl_rtsun_light(c, s.m, s.cls, s.vis, s.nl, v.sun.x, v.sun.y, v.sun.z, v.sun.w);~v.sun.w~1.0f
rm_rtsun.metal~rm_rtsun_temporal~v.sun.z, v.sun.w);~v.sun.w~1.0f
rm_rtsun.metal~rm_rtsun_up~c = mtl_rtsun_light(c, m, cls, vis, nl, v.sun.x, v.sun.y, v.sun.z, v.sun.w);~v.sun.w~1.0f
rm_rtdenoise.metal~rm_rtsun_denoise~dv.sun[2], dv.sun[3]);~dv.sun[3]~1.0f
rm_gbuf.metal~rm_fragment_resolve~return rm_gb_f4(mtl_gb_held(mtl_gb_resolve(rm_gb_rgba(albedo.read(px)), rm_gb_rgba(light.read(px)), m, r.env, r.scale, r.lim), m, r.lim, r.top));~m, r.lim, r.top~m, r.top, r.top
rm_rtdir.metal~rm_rtdir_out~const mtl_rgba_t c = mtl_rtdir_light(raw.r, raw.g, raw.b, exposure, lim);~exposure, lim~exposure, 1.0f
rm_rtdir.metal~rm_rtdir_out_open~l = mtl_rtsky_light(l, open.r, open.g, open.b, mtl_rtsky_alone(show), lim);~(show), lim~(show), 1.0f
rm_rtdir.metal~rm_rtdir_trace~light_out.write(rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w), px);~v.exposure, v.sun.w~v.exposure, 1.0f
rm_rtmodel.metal~rm_rtm_trace~const float4 l = rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w);~v.show, v.sun.w~v.show, 1.0f
rm_rtmtemporal.metal~rm_rtm_temporal~const float4 l = rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w);~v.show, v.sun.w~v.show, 1.0f
rm_rtmtemporal.metal~rm_rtm_temporal~const uint rej = mtl_rtp_reject(tv.reset, r.ok, dist, as_type<float>(hk.x), tv.move, k, hk.y, hv, v.sun.w);~hv, v.sun.w~hv, 1.0f
rm_rtmtemporal.metal~rm_rtm_temporal~const mtl_rtp_px_t q = mtl_rtmt_pixel(rej, mtl_rtm_v3(l.r, l.g, l.b), hv, tv.alpha, v.sun.w);~tv.alpha, v.sun.w~tv.alpha, 1.0f
rm_rtptemporal.metal~rm_rtp_temporal~constant float &lim [[buffer(4)]],~buffer(4)~buffer(5)
rm_rtptemporal.metal~rm_rtp_temporal~rej = mtl_rtp_reject(t.reset, r.ok, dist, hd, t.move, m, hm, hv, lim);~hv, lim~hv, 1.0f
rm_rtptemporal.metal~rm_rtp_temporal~const mtl_rtp_px_t p = mtl_rtp_pixel(world, rej, cur, hv, t.alpha, lim);~t.alpha, lim~t.alpha, 1.0f
rm_rtpdenoise.metal~rm_rtp_denoise~constant float &lim [[buffer(4)]],~buffer(4)~buffer(5)
rm_rtpdenoise.metal~rm_rtp_denoise~const mtl_rtp_rgba_t r = mtl_rtpd_result(acc, mtl_rtpd_rgba(hc), light_in.read(px).a, lim);~.a, lim~.a, 1.0f
rm_gbuf.metal~rm_fragment_resolve~return rm_gb_f4(mtl_gb_held(mtl_gb_resolve(rm_gb_rgba(albedo.read(px)), rm_gb_rgba(light.read(px)), m, r.env, r.scale, r.lim), m, r.lim, r.top));~r.scale, r.lim~r.scale, 1.0f
rm_rtshadow.metal~rm_fragment_resolve_rts~const mtl_rgba_t c = mtl_rts_resolve(rm_rts_rgba(albedo.read(px)), rm_rts_rgba(light.read(px)), t.r, t.g, t.b,~mtl_rts_resolve~mtl_rts_resolve2
rm_rtshadow.metal~rm_fragment_resolve_rts~m, r.env, r.scale, r.lim, r.top);~r.lim~r.top
rm_rtshadow_rs.metal~rm_fragment_resolve_rts_rs~const mtl_rgba_t c = mtl_rts_resolve(rm_rts_rgba(albedo.read(px)), rm_rts_rgba(light.read(px)), t.r, t.g, t.b,~mtl_rts_resolve~mtl_rts_resolve2
rm_rtshadow_rs.metal~rm_fragment_resolve_rts_rs~m, r.env, r.scale, r.lim, r.top);~r.lim~r.top
rm_rtao_rs.metal~rm_rtao_rs_light~l.r = rm_rtao_rs_texel(l.r, lim);~lim~1.0f
rm_rtao_rs.metal~rm_rtao_rs_light~l.g = rm_rtao_rs_texel(l.g, lim);~lim~1.0f
rm_rtao_rs.metal~rm_rtao_rs_light~l.b = rm_rtao_rs_texel(l.b, lim);~lim~1.0f
rm_rtao_rs.metal~rm_rtao_rs_light~l.a = rm_rtao_rs_texel(l.a, lim);~lim~1.0f
rm_rtao_rs.metal~rm_fragment_resolve_ao_rs~l = rm_rtao_rs_light(av, px, m, rm_rts_rgba(light.read(px)), depth, normal, tile, ias, inst, tmat, tn, r.top);~r.top~1.0f
rm_rtao_rs.metal~rm_fragment_resolve_ao_rs~const mtl_rgba_t c = mtl_gb_resolve(rm_rts_rgba(albedo.read(px)), l, m, r.env, r.scale, r.top);~r.top~r.lim
rm_rtao_rs.metal~rm_fragment_resolve_rts_ao_rs~l = rm_rtao_rs_light(av, px, m, rm_rts_rgba(light.read(px)), depth, normal, tile, ias, inst, tmat, tn, r.top);~r.top~1.0f
rm_rtao_rs.metal~rm_fragment_resolve_rts_ao_rs~const mtl_rgba_t c = mtl_rts_resolve(rm_rts_rgba(albedo.read(px)), l, t.r, t.g, t.b, m, r.env, r.scale, r.top,~r.top~r.lim
rm_rtao_rs.metal~rm_fragment_resolve_rts_ao_rs~r.top);~r.top~r.lim
rm_rtwater.metal~rm_rtw_shade_face~lr = mtl_rts_light(rm_rtw_rgba(l), t.r, t.g, t.b);~mtl_rts_light(rm_rtw_rgba(l), t.r, t.g, t.b)~mtl_rts_resolve(rm_rtw_rgba(float4(1)), rm_rtw_rgba(l), t.r, t.g, t.b, 1u, 0, 1.0f, 16.0f, 16.0f)
rmb_rtao.m~rmb_rtao_prepare~rm_rtt_hist_reset(&thist);~rm_rtt_hist_reset(&thist);~(void)0;
rmb_gbuf.m~rmb_gbuf_resolve~rv.lim = (rv.lim < io.light_max) ? io.light_max : rv.lim; /* TASK433 */~? io.light_max : rv.lim~? rv.lim : rv.lim
rm_rtdirscene.c~RM_RTDir_View~int live = !dir_lent && RM_Effect(r_rt_live);~!dir_lent && ~
rm_rtdirscene.c~RM_RTDir_View~adapt = dir_lent ? 0 : RM_RTDir_Adapt();~dir_lent ? 0 : ~
rmb_rtsun.m~rmb_rtsun_set_view~view.sun[3] = rm_hdr_light_max(rmb_hdr_on()); /* HD6: the light's limit, t_light's format's */~rm_hdr_light_max(rmb_hdr_on())~1.0f
rmb_rtdir.m~rmb_rtdir_set_view~view.sun[3] = rm_hdr_light_max(rmb_hdr_on()); /* HD6: the light's limit, t_light's format's */~rm_hdr_light_max(rmb_hdr_on())~1.0f
rmb_gbuf.m~rmb_gbuf_resolve~rv.top = rm_hdr_light_max(rmb_hdr_on());~rm_hdr_light_max(rmb_hdr_on())~1.0f
rmb_gbuf.m~rmb_gbuf_resolve~rv.lim = rm_hdr_light_max(rmb_hdr_on() && (lt != t_light));~ && (lt != t_light)~
EOF
hl_rows=0
while IFS='~' read -r h_f h_fn h_line h_from h_to; do
	hl_rows=$((hl_rows + 1))
	if [ "$(hp_count "$rm_dir/$h_f" "$h_fn" "$h_line")" != 1 ]; then
		bad "the light's limit: $h_f's $h_fn does not hold this line once: $h_line"
		continue
	fi
	hl_pins=$((hl_pins + 1))
	[ "$mskip" != 1 ] || continue
	# the target is taken out of the pinned line alone: the function may hold it in another
	awk -v fn="$h_fn" -v w="$h_line" -v f="$h_from" -v t="$h_to" '
		$0 ~ "^" fn "\\(" { b = 1 }
		b { s = $0; sub(/^[ \t]+/, "", s); gsub(/[ \t]+/, " ", s); i = index($0, f)
			if ((s == w) && i) $0 = substr($0, 1, i - 1) t substr($0, i + length(f)) }
		{ print }
		b && /^}/ { b = 0 }' "$rm_dir/$h_f" > "${tmp:?}/hl/pin"
	if cmp -s "$rm_dir/$h_f" "${tmp:?}/hl/pin"; then
		bad "the light's limit: the mutant of $h_f's $h_fn changed nothing: $h_line"
	elif [ "$(hp_count "${tmp:?}/hl/pin" "$h_fn" "$h_line")" != 0 ]; then
		bad "the light's limit: the pin of $h_f's $h_fn passes its mutant: $h_line"
	else
		hl_pmut=$((hl_pmut + 1))
	fi
done < "${tmp:?}/hl/pins"
[ "$mskip" = 1 ] || [ "$hl_pmut" = "$hl_rows" ] || bad "the light's limit: $hl_pmut of $hl_rows pinned lines refuse their mutant"

# TASK435: the scene tells the water's back end that the view can show no water: without the line nothing is left out there
hl_told='rmb_rtw_set_nowater(RM_RTSun_ViewNoWater());'
grep -vF "$hl_told" "$rm_dir/rm_rtwaterscene.c" > "${tmp:?}/hl/untold.c"
[ "$(hp_count "$rm_dir/rm_rtwaterscene.c" RM_RTW_View "$hl_told")$(hp_count "${tmp:?}/hl/untold.c" RM_RTW_View "$hl_told")" = 10 ] ||
	bad "the water's search: rm_rtwaterscene.c's RM_RTW_View does not hold this line once: $hl_told"

hl_probe() { # <a directory searched first, or empty> <exe>: the probe built and run, its output in $tmp/probe.out; 99 when it does not build
	hl_src=""
	for hl_f in rmb_rt.m rmb_rtsun.m rmb_rtao.m rmb_rtdir.m rmb_rtshadow.m rmb_rtwater.m rmb_rtair.m rmb_dust.m rmb_rtcaustic.m; do
		if [ -n "$1" ] && [ -f "$1/$hl_f" ]; then hl_src="$hl_src $1/$hl_f"; else hl_src="$hl_src $rm_dir/$hl_f"; fi
	done
	# shellcheck disable=SC2086 # flags is a word list
	if ! cco -fobjc-arc -std=gnu11 -Wall -Wextra -Werror -g -O1 -fno-strict-aliasing -fwrapv ${psan:-} -I"${1:-$rm_dir}" -I"$rm_dir" -I"$rm_dir/header" -I. \
		'-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$2" tests/metal/rmb_light_probe.m $hl_src "$rm_dir/rm_pure.c" "$rm_dir/rm_gbuf.c" \
		"$rm_dir/rm_rt.c" "$rm_dir/rm_rtao.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rttemporal.c" "$rm_dir/rm_rtwater.c" \
		"$rm_dir/rm_rtgate.c" "$rm_dir/rm_rtdir.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c \
		-framework Foundation -framework Metal -framework QuartzCore -framework CoreGraphics -lm > "${tmp:?}/probe.out" 2>&1; then
		return 99
	fi
	hl_rc=0
	hl_drawn "$2" ${hl_alone:+-counts} || hl_rc=$?
	return "$hl_rc"
}
hl_drawn() { # <exe> [-counts]: the built probe run
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "$@" "$hl_lib" "${tmp:?}/hl/off/ref_metal.metallib" "$hl_clib" > "${tmp:?}/probe.out" 2>&1
}
hl_alone="" hl_clib=${tmp:?}/hl/count/ref_metal.metallib
hl_lib=${tmp:?}/tree/release/ref_metal.metallib
hl_link() { # <dir> <shader>...: <dir>/ref_metal.metallib, the built library with these shaders of <dir> in place of its own
	hl_d=$1 hl_not=""
	shift
	for hl_u in "$@"; do
		xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "$hl_d/$hl_u.metal" -o "$hl_d/$hl_u.air" || return 1
		hl_not="$hl_not ! -name $hl_u.air"
	done
	# shellcheck disable=SC2046,SC2086 # word lists; the scratch paths hold no blank
	xcrun -sdk macosx metallib $(find "${tmp:?}/tree/build/release/ref_metal" -name '*.air' $hl_not) "$hl_d"/*.air -o "$hl_d/ref_metal.metallib"
}
hl_off() { # the library without the tiles' skips: no history is left, no tile is idle and none is "the same"; and every pixel walks all lights
	mkdir -p "${tmp:?}/hl/off"
	cp -R "$rm_dir/common" "$rm_dir/rm_rtsun.metal" "$rm_dir/rm_rtdenoise.metal" "$rm_dir/rm_rtdir.metal" "${tmp:?}/hl/off/"
	hl_h=common/mtl_rtd_math.h
	[ "$(fn_sub "$rm_dir/$hl_h" mtl_rtd_tile_leave 'return (ok != 0u)' 'return (ok != ok)' "${tmp:?}/hl/off1.h")" = 1 ] &&
		[ "$(fn_sub "${tmp:?}/hl/off1.h" mtl_rtd_tile_idle 'return (own & MTL_RTD_TILE_WORK) == 0u;' 'return own != own;' "${tmp:?}/hl/off2.h")" = 1 ] &&
		[ "$(fn_sub "${tmp:?}/hl/off2.h" mtl_rtd_tile_same 'return ' 'return (u != u) && ' "${tmp:?}/hl/off/$hl_h")" = 1 ] &&
		[ "$(fn_sub "$rm_dir/common/mtl_rtdir_math.h" mtl_rtdir_grid_index 'if ((ix >= nx)' 'if ((ix == ix) || (ix >= nx)' "${tmp:?}/hl/off/common/mtl_rtdir_math.h")" = 1 ] &&
		hl_link "${tmp:?}/hl/off" rm_rtsun rm_rtdenoise rm_rtdir
}
# TASK435: the library whose kernels also count what the shipped ones do not, in counters that are bound already: the
# sun's accumulation the histories it writes (5), its denoiser the pixels whose history it reads (2) and those it
# filters (1), and the direct light each light it reads in place of those in range
hl_count() { # <dir>: its copies of the three sources (made here where a mutant made none) with their counts, built
	mkdir -p "$1"
	for hl_u in rm_rtsun rm_rtdenoise rm_rtdir; do [ -f "$1/$hl_u.metal" ] || cp "$rm_dir/$hl_u.metal" "$1/" || return 1; done
	hl_add='atomic_fetch_add_explicit(&counts'
	while IFS='~' read -r hl_u hl_fn hl_from hl_to; do
		mv "$1/$hl_u.metal" "$1/was"
		[ "$(fn_sub "$1/was" "$hl_fn" "$hl_from" "$hl_to" "$1/$hl_u.metal")" = 1 ] || { echo "no place for a count in $hl_fn: $hl_from"; return 1; }
	done <<EOF
rm_rtsun~rm_rtsun_temporal~hist_out.write(float4(acc, dist, (float)m, cnt), px);~hist_out.write(float4(acc, dist, (float)m, cnt), px); $hl_add[5], 1u, memory_order_relaxed);
rm_rtdenoise~rm_rtsun_denoise~device const uint *tiles [[buffer(11)]],~device const uint *tiles [[buffer(11)]], device atomic_uint *counts [[buffer(6)]],
rm_rtdenoise~rm_rtsun_denoise~const float4 hc = hist.read(px);~const float4 hc = hist.read(px); $hl_add[2], 1u, memory_order_relaxed);
rm_rtdenoise~rm_rtsun_denoise~const uint m = (uint)hc.z;~const uint m = (uint)hc.z; $hl_add[1], 1u, memory_order_relaxed);
rm_rtdir~rm_rtdir_direct~t.inrange++;~
rm_rtdir~rm_rtdir_direct~const rm_rtdir_light l = lights[i];~const rm_rtdir_light l = lights[i]; t.inrange++;
EOF
	hl_link "$1" rm_rtsun rm_rtdenoise rm_rtdir
}
cat > "${tmp:?}/hl/sites" <<'EOF'
rmb_rtsun.m~rmb_rtsun_prepare~d.pixelFormat = lf;~d.pixelFormat = MTLPixelFormatRGBA16Unorm;
rmb_rtsun.m~rmb_rtsun_prepare~(t_light.pixelFormat != lf)~(lf == MTLPixelFormatInvalid)
rmb_rtsun.m~rmb_rtsun_prepare~rm_rtt_hist_reset(&thist);~(void)0;
rmb_rtsun.m~rmb_rtsun_set_view~rm_hdr_light_max(rmb_hdr_on())~1.0f
rmb_rtsun.m~rmb_rtsun_trace~memcpy(dv.sun, view.sun, sizeof(dv.sun));~memcpy(dv.sun, view.sun, 3 * sizeof(float)); dv.sun[3] = 1.0f;
rmb_rtao.m~rmb_rtao_prepare~d.pixelFormat = lf;~d.pixelFormat = MTLPixelFormatRGBA16Unorm;
rmb_rtao.m~rmb_rtao_prepare~(t_light.pixelFormat != lf)~(lf == MTLPixelFormatInvalid)
rmb_rtdir.m~rmb_rtdir_prepare~d.pixelFormat = lf;~d.pixelFormat = MTLPixelFormatRGBA16Unorm;
rmb_rtdir.m~rmb_rtdir_prepare~(t_light.pixelFormat == lf)~(lf != MTLPixelFormatInvalid)
rmb_rtdir.m~rmb_rtdir_temporal~d.pixelFormat = lf;~d.pixelFormat = MTLPixelFormatRGBA16Unorm;
rmb_rtdir.m~rmb_rtdir_temporal~(t_acc.pixelFormat != lf)~(lf == MTLPixelFormatInvalid)
rmb_rtdir.m~rmb_rtdir_set_view~rm_hdr_light_max(rmb_hdr_on())~1.0f
rmb_rtdir.m~rmb_rtdir_accumulate~[ce setBytes:&view.sun[3]~[ce setBytes:&(float){ 1.0f }
rmb_gbuf.m~rmb_gbuf_resolve~rm_hdr_light_max(rmb_hdr_on());~1.0f;
rmb_gbuf.m~rmb_gbuf_resolve~rm_hdr_light_max(rmb_hdr_on() && (lt != t_light))~1.0f
rmb_gbuf.m~rmb_gbuf_resolve~rmb_hdr_on() && (lt != t_light)~rmb_hdr_on()
rmb_rtsun.m~rmb_rtsun_trace~offset:ts.was * tiles_n~offset:((ts.was + 1) % MTL_RTD_TILE_SETS) * tiles_n
rmb_rtsun.m~rmb_rtsun_trace~[ce setBytes:&ts.ok~[ce setBytes:&(uint32_t){ 1 }
rmb_rtsun.m~rmb_rtsun_encode_lo~tiles_c = 0;~
rmb_rtdir.m~rmb_rtdir_frame~!(lent || (traced && t_vis))~!(traced && t_vis)
rmb_rtdir.m~rmb_rtdir_frame~rm_rtdir_view_adapt(&f->view, MTL_RTEXP_HEAD);~;
rmb_rtdir.m~rmb_rtdir_frame~f->view.bounce[0] = live_bounce;~;
rmb_rtdir.m~rmb_rtdir_meter~meter_k = k;~meter_k = 1.0f;
rmb_rtdir.m~rmb_rtdir_meter~memset(slot_metered, 0, sizeof(slot_metered));~;
rmb_rtdir.m~rmb_rtdir_set_lights~memset(slot_metered, 0, sizeof(slot_metered));~;
rmb_rtdir.m~rmb_rtdir_accumulate~ || ((tone_contrast > 0.0f) != thead)~
rmb_rtdir.m~rmb_rtdir_fx_trace~io->light_max = toned ? MTL_RTEXP_WHITE : 0.0f;~io->light_max = 0.0f;
rmb_rtair.m~rmb_rtair_fx_trace~< 128.0f~< 1.0e9f
rmb_rtair.m~rmb_rtair_fx_trace~? RMB_RTA_KEEP : 0.0f~? 0.0f : 0.0f
rmb_rtair.m~rmb_rtair_fx_post~!did || dview.show~!did
rmb_rtair.m~rmb_rtair_fx_trace~dview = f.plain;~dview = f.view;
rmb_rtair.m~rmb_rtair_fx_trace~*= mtl_rtexp_air(f.bright)~*= 1.0f
rmb_rtair.m~rmb_rtair_fx_trace~rmb_rtdir_set_air(t_kept[kept], view.strength);~;
rmb_rtdir.m~rmb_rtdir_detail~@"rm_rtdir_trace_detail"~@"rm_rtdir_trace_detial"
rmb_rtdir.m~rmb_rtdir_trace~: MTL_DETAIL_UNTOLD;~: 0.0f;
rmb_rtair.m~rmb_rtair_sky_pipe~rgbBlendOperation = MTLBlendOperationMax;~rgbBlendOperation = MTLBlendOperationAdd;
rmb_rtair.m~rmb_rtair_fx_post~if (io->open_albedo && io->open_albedo(io))~if (io->open_albedo && (did > 1))
EOF
# TASK420: the kernels' part of the tiles: a sample's history left and the others not, the words read upside down,
# the denoiser asking the pixel's own tile alone or three of the four, a lane's bits alone in a tile's word, and the
# ray cast where none can meet the sky and nowhere else; the air's light and sun through a roof, the sky's pixels left
# to the pass that adds nothing to a bright sky, and the kept picture read half a pixel off (TASK426); and the Ray
# traced look's brightness and returned light (TASK433): what cannot show judged by the traced exposure, the head room
# left in, the pixels counted twice, and the returned light without the lamp, the lamp's style, the lightmap's share or
# the smoothing's sum, or smoothed over every second pixel, and the mirror's
# lightmap or its cap without the head room
cat > "${tmp:?}/hl/sites-tiles" <<'EOF'
rm_rtsun~rm_rtsun_temporal~left = mtl_rtd_tile_leave(~left = !mtl_rtd_tile_leave(
rm_rtsun~rm_rtsun_temporal~tiles_was[mtl_rtd_tile_at(px.x, px.y, w)]~tiles_was[mtl_rtd_tile_at(px.x, px.y, w)] ^ 3u
rm_rtdenoise~rm_rtsun_denoise~tiles[a.t[0]] | tiles[a.t[1]] | tiles[a.t[2]] | tiles[a.t[3]]~tiles[mtl_rtd_tile_at(px.x, px.y, w)] | (a.t[0] & 0u)
rm_rtdenoise~rm_rtsun_denoise~ | tiles[a.t[3]]~
rm_rtsun~rm_rtsun_tile_or~simd_or(bits)~bits
rm_rtsun~rm_rtsun_px_trace~if (!(v.dir.w > 0.0f))~if (v.dir.w > 0.0f)
rm_rtdir~rm_rtdir_direct~(v.bounce.y > 0.0f) ? v.bounce.y : v.exposure~v.exposure
rm_rtdir~rm_rtdir_mirror_walk~c += lit * atlas~c += atlas
rm_rtdir~rm_rtdir_trace~0.4f * shine * ((v.bounce.z > 0.0f) ? v.bounce.z : 1.0f)~0.4f * shine
rm_rtexp~rm_rtexp_tone~if (mat.read(px).r == MTL_GB_MAT_WORLD)~if (mat.read(px).r == MTL_GB_MAT_WATER)
rm_rtexp~rm_rtexp_meter~sums[1], n,~sums[1], 2u * n,
rm_rtexp~rm_rtexp_meter~if (strength > 0.0f)~if (strength > 1.0e9f)
rm_rtlive~rm_rtlive_light~if (pick[j].w > 0.0f)~if (pick[j].w < 0.0f)
rm_rtlive~rm_rtlive_light~float3(c.r, c.g, c.b) * float3(styles[0])~float3(c.r, c.g, c.b)
rm_rtlive~rm_rtlive_ray~l += k.lightmap~l += 1.0f
rm_rtlive~rm_rtlive_add~sum.rgb / sum.w~sum.rgb
rm_rtlive~rm_rtlive_add~int2(mtl_rtlive_tap(dx), mtl_rtlive_tap(dy))~int2(dx, dy) * 2
rm_rtair~rm_rta_trace~lit.x * part * mtl_rta_before(t)~lit.x * part
rm_rtair~rm_rta_at~tmat, ntris, 0u) > 0.5f)~tmat, ntris, 0u) > -0.5f)
rm_rtair~rm_rta_at~MTL_RTSUN_RANGE), ias, inst, tmat, ntris) > 0.5f))~MTL_RTSUN_RANGE), ias, inst, tmat, ntris) > -0.5f))
rm_rtair~rm_rta_light~((m == MTL_GB_MAT_SKY) != sky)~(mtl_rtp_below1(z) == sky)
rm_rtair~rm_rta_light~(m == MTL_GB_MAT_NONE) ||~
rm_rtair~rm_rta_gather~0.5f * float(MTL_RTA_DIV - 1u)~0.0f * float(MTL_RTA_DIV - 1u)
EOF
# TASK435: the work that is left out, done again, in cnt_take's fields: build 1 in the back ends, 2 and 3 in the kernels that count
cat > "${tmp:?}/hl/sites-counts" <<'EOF'
1~rmb_rtsun.m~rmb_rtsun_trace~else if (!acc_go)~else~the sun's one pass
1~rmb_rtwater.m~rmb_rtw_trace_ws~const int leave = nowater~const int leave = 0 && nowater~the water's search
1~rmb_rtwater.m~rmb_rtw_blur~if (refl_zero~if (0 && refl_zero~the water's blur
1~rmb_rtao.m~rmb_rtao_trace~const MTLSize los = MTLSizeMake(t_ao_lo.width, t_ao_lo.height, 1);~const MTLSize los = MTLSizeMake(w, h, 1);~the AO at its traced size
2~rm_rtdenoise.metal~rm_rtsun_denoise~if (mtl_rtd_tile_idle(~if (false && mtl_rtd_tile_idle(~the sun's tiles with nothing to filter
3~rm_rtdenoise.metal~rm_rtsun_denoise~if (mtl_rtd_tile_same(~if (false && mtl_rtd_tile_same(~the sun's tiles of one value
2~rm_rtsun.metal~rm_rtsun_temporal~left = mtl_rtd_tile_leave(~left = false && mtl_rtd_tile_leave(~the sun's tiles without a sample
3~rm_rtsun.metal~rm_rtsun_temporal~if (!left)~if (inside)~the sun's tiles without a sample
3~rm_rtsun.metal~rm_rtsun_px_trace~if (!(v.dir.w > 0.0f))~if (true)~the sun's rays
2~rm_rtdir.metal~rm_rtdir_direct~const uint cell = mtl_rtdir_grid_cell(~const uint cell = grid[4] * grid[5] * grid[6] + 0u * mtl_rtdir_grid_cell(~the lights a pixel reads
3~rm_rtdir.metal~rm_rtdir_direct~const float w = (v.show < 2u)~const float w = (v.show > 9u)~the shadow rays of light that cannot show
EOF
# those only the render stage's cases refuse: the light's format there, and FIX379's: the switch dead, and each
# effect's compute dispatch dropped where its render-stage pass is refused
cat > "${tmp:?}/hl/sites-rs" <<'EOF'
rmb_rtsun.m~rmb_rtsun_set_stage~rm_hdr_light_format(rmb_hdr_on())~rm_hdr_light_format(0)
rmb_rt.m~rmb_rt_stage_format~RMB_RT_SET(s->pipe[i], nil);~(void)i;
rmb_rt.m~rmb_rt_stage_fails~return stage_fail &&~return !s && stage_fail &&
rmb_rtshadow.m~rmb_rts_trace~if (timed)~if (asked) { return 0; } if (timed)
rmb_rtao.m~rmb_rtao_trace~if (timed)~if (asked) { return nil; } if (timed)
rmb_rtsun.m~rmb_rtsun_trace~if (timed)~if (asked) { return nil; } if (timed)
rmb_rtwater.m~rmb_rtw_trace~if ((rs < 0) ||~if ((rs < 0) || (asked && !rs) ||
EOF
# hl_note <"ran: ...", "ran ..." or "skipped: <why>">: what became of the probe, for the gate
# (scripts/test.sh, FIX438), which on a GPU that traces rays passes on a line that starts "ran:" alone
hl_note() { [ ! -f "${GATE_HDR_PROBE:-}" ] || printf '%s\n' "$1" > "$GATE_HDR_PROBE"; }
# the note's own words for a probe without its fallback cases: that path needs a broken probe to run (FIX379)
grep -qx '[[:space:]]*hl_ran="ran without its fallback cases"' tests/check-ref-metal.sh || bad "the gate's note for a probe without its fallback cases is gone (FIX379)"
hlprobe="GPU probe skipped"
wall_rt="skipped"   # the wall with detail in the Ray traced look (FIX582)
hl_without=""   # why the probe did not run, for the first words of the check's last line
if [ ! -s "${tmp:?}/tree/release/ref_metal.metallib" ]; then
	# the skip's guard in (b), or the build, may have reported the cause already: under REQUIRE=1 this one fails the check too (the guard starts its chain, FIX396)
	[ "${CHECK_REF_METAL_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_REQUIRE=1 and the light's GPU probe cannot run: no ref_metal.metallib (${skip:-the build failed})"
	echo "check-ref-metal: the light's GPU probe skipped, with the render stage's fallback (FIX379): no ref_metal.metallib (${skip:-the build failed})"
	hl_note "skipped: no ref_metal.metallib (${skip:-the build failed})"
	hl_without="no ref_metal.metallib: ${skip:-the build failed}"
else
	hl_off > "${tmp:?}/metal.out" 2>&1 || { cat "${tmp:?}/metal.out"; bad "the library without the tiles' skips is not built (TASK420)"; }
	hl_count "${tmp:?}/hl/count" > "${tmp:?}/metal.out" 2>&1 || { cat "${tmp:?}/metal.out"; bad "the library that counts is not built (TASK435)"; }
	rc=0
	hl_probe "" "${tmp:?}/rmb_light_probe" || rc=$?
	if [ "$rc" = 99 ]; then
		cat "${tmp:?}/probe.out"
		bad "tests/metal/rmb_light_probe.m does not compile"
		hl_note "skipped: tests/metal/rmb_light_probe.m does not compile"
		fail=1 # (bad set it; check-ci-parity takes a skip line for a failure only with this one after it)
	elif [ "$rc" != 0 ]; then
		cat "${tmp:?}/probe.out"
		bad "tests/metal/rmb_light_probe.m failed"
		hl_note "ran and failed (status $rc)"
	elif grep -q '^rmb_light_probe: skipped: ' "${tmp:?}/probe.out"; then
		[ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and the light's GPU probe found no Metal device with ray tracing"
		echo "check-ref-metal: the light's GPU probe skipped, with the render stage's fallback for the shadows, the AO, the sun and the water (FIX379): no Metal device with ray tracing"
		hl_note "skipped: no Metal device with ray tracing"
		hl_without="no Metal device with ray tracing"
	else
		hlprobe=$(tail -n 1 "${tmp:?}/probe.out" | sed 's/^rmb_light_probe: //')
		case $hlprobe in *", 0 failed") ;; *) bad "tests/metal/rmb_light_probe.m printed no result line"; hlprobe="";; esac
		[ "$(grep -c '^rmb_light_probe: the tiles: [0-9]* views, 0 differ from those without the skips; ' "${tmp:?}/probe.out")" = 1 ] ||
			bad "the light's GPU probe did not compare the sun's tiles with the library without skips (TASK420)"
		[ "$(grep -c '^rmb_light_probe: the detailed wall, traced: ' "${tmp:?}/probe.out")" = 1 ] || bad "the light's GPU probe traced no wall with detail (FIX582)"
		wall_rt="drawn"
		[ "$(grep -c "^rmb_light_probe: no detail, the lightmap's alpha .*: 0 values differ with r_rt_gloss" "${tmp:?}/probe.out")" = 3 ] ||
			bad "the light's GPU probe did not trace a wall without detail under r_rt_gloss (TASK430)"
		[ "$(grep -c '^rmb_light_probe: counts: ' "${tmp:?}/probe.out")" = 7 ] || bad "the light's GPU probe did not count the work that is left out (TASK435)"
		# the render stage's cases ran, or the probe said why not: their mutants need them
		# (and the gate's note starts "ran:" only where FIX379's 8 fallback cases were drawn)
		hl_ran="ran without its render stage"
		if grep -q '^rmb_light_probe: the render stage skipped, ' "${tmp:?}/probe.out"; then
			[ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and the light's GPU probe's render stage cannot run: no ray tracing from a render stage"
			echo "check-ref-metal: the light's GPU probe's render stage skipped, with its fallback for the shadows, the AO, the sun and the water (FIX379): no ray tracing from a render stage"
		else
			hl_ran="ran without its fallback cases"
			if [ "$(grep -c '^rmb_light_probe: fallback, ' "${tmp:?}/probe.out")" = 8 ]; then
				hl_ran="ran"
			else
				bad "the light's GPU probe neither drew the render stage's 8 fallback cases nor said it skipped them (FIX379)"
			fi
			[ "$(grep -c '^ref_metal: MTL_RT_STAGE_FAIL takes all, shadows, ao, sun or water; ' "${tmp:?}/probe.out")" = 1 ] || bad "the light's GPU probe's odd values of MTL_RT_STAGE_FAIL were not told of exactly once (FIX379)"
			cat "${tmp:?}/hl/sites-rs" >> "${tmp:?}/hl/sites"
		fi
		hl_note "$hl_ran: $hlprobe"
		hl_rows=0 hl_gmut=0
		if [ "$mskip" != 1 ]; then
		hl_clib=""   # (the views alone refuse these)
		while IFS='~' read -r h_f h_fn h_from h_to; do
			hl_rows=$((hl_rows + 1))
			rm -rf "${tmp:?}/hlm"
			mkdir "${tmp:?}/hlm"
			h_t=$(fn_sub "$rm_dir/$h_f" "$h_fn" "$h_from" "$h_to" "${tmp:?}/hlm/$h_f")
			if [ "$h_t" != 1 ]; then
				bad "the light's GPU mutant of $h_fn: its target is there $h_t times, not once: $h_from"
				continue
			fi
			rc=0
			hl_probe "${tmp:?}/hlm" "${tmp:?}/rmb_light_mutant" || rc=$?
			if [ "$rc" = 99 ]; then
				cat "${tmp:?}/probe.out"
				bad "the light's GPU mutant of $h_fn ($h_from -> $h_to) does not compile"
			elif [ "$rc" = 0 ]; then
				bad "tests/metal/rmb_light_probe.m passes the mutant of $h_fn ($h_from -> $h_to)"
			else
				hl_gmut=$((hl_gmut + 1))
			fi
		done < "${tmp:?}/hl/sites"
		while IFS='~' read -r h_f h_fn h_from h_to; do
			hl_rows=$((hl_rows + 1))
			rm -rf "${tmp:?}/hlm"
			mkdir "${tmp:?}/hlm"
			h_t=$(fn_sub "$rm_dir/$h_f.metal" "$h_fn" "$h_from" "$h_to" "${tmp:?}/hlm/$h_f.metal")
			if [ "$h_t" != 1 ]; then
				bad "the tiles' kernel mutant of $h_fn: its target is there $h_t times, not once: $h_from"
				continue
			fi
			# the trace with the detail (TASK430) is the same file built once more
			h_twin=""
			if [ "$h_f" = rm_rtdir ]; then
				h_twin=rm_rtdir_detail
				cp "$rm_dir/$h_twin.metal" "${tmp:?}/hlm/"
			fi
			# shellcheck disable=SC2086 # h_twin is one name or none
			if ! hl_link "${tmp:?}/hlm" "$h_f" $h_twin > "${tmp:?}/metal.out" 2>&1; then
				cat "${tmp:?}/metal.out"
				bad "the tiles' kernel mutant of $h_fn ($h_from -> $h_to) does not compile"
				continue
			fi
			hl_lib=${tmp:?}/hlm/ref_metal.metallib
			rc=0
			hl_probe "" "${tmp:?}/rmb_light_mutant" || rc=$?
			hl_lib=${tmp:?}/tree/release/ref_metal.metallib
			if [ "$rc" = 99 ]; then
				cat "${tmp:?}/probe.out"
				bad "the light's GPU probe does not compile for the tiles' kernel mutant of $h_fn"
			elif [ "$rc" = 0 ]; then
				bad "tests/metal/rmb_light_probe.m passes the tiles' kernel mutant of $h_fn ($h_from -> $h_to)"
			else
				hl_gmut=$((hl_gmut + 1))
			fi
		done < "${tmp:?}/hl/sites-tiles"
		hl_clib=${tmp:?}/hl/count/ref_metal.metallib
		# TASK435: the counts' mutants, by build; each build must fail by the names of its own and by no other
		hl_rows=$((hl_rows + $(grep -c . "${tmp:?}/hl/sites-counts")))
		for hl_b in 1 2 3; do
			rm -rf "${tmp:?}/hlm"
			mkdir "${tmp:?}/hlm"
			cnt_take "$hl_b" "${tmp:?}/hl/sites-counts" "${tmp:?}/hlm"
			rc=0
			if [ "$hl_b" = 1 ]; then
				hl_alone=1
				hl_probe "${tmp:?}/hlm" "${tmp:?}/rmb_light_mutant" || rc=$?
				hl_alone=""
			elif hl_count "${tmp:?}/hlm" > "${tmp:?}/probe.out" 2>&1; then
				hl_clib=${tmp:?}/hlm/ref_metal.metallib
				hl_drawn "${tmp:?}/rmb_light_probe" -counts || rc=$?
				hl_clib=${tmp:?}/hl/count/ref_metal.metallib
			fi
			! cnt_named "$rc" "${tmp:?}/probe.out" "${tmp:?}/hlm" || hl_gmut=$((hl_gmut + cnt_n))
		done
		fi
		[ "$hl_gmut" = "$hl_rows" ] || bad "the light's GPU probe refused $hl_gmut of its $hl_rows mutants"
		hlprobe="GPU probe $hlprobe, $hl_gmut mutants refused"
	fi
fi
seg 21.5 "; HDR light ${hdrlight:-host test}, $hl_mutants mutants refused, $hl_pins limit pins, $hl_pmut mutants refused, $hlprobe"

# a door on the host (TASK382): rm_surf.c and rm_warp.c whole, and a back end that counts the draws of a translucent
# one and sees where gl_zfix is on and whose space a wall's detail has (TASK432); six scratch mutants of rm_surf.c must fail it
door="" door_mut=0
door_test() { # <rm_surf.c>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -Wno-sign-compare '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -o "${tmp:?}/rm_door_test" tests/metal/rm_door_test.c \
		"$1" "$rm_dir/rm_warp.c" "$rm_dir/rm_light.c" "$rm_dir/rm_lightmap.c" "$rm_dir/rm_pure.c" "$rm_dir/rm_gbuf.c" \
		"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/client/refresh/files/surf.c src/common/shared/shared.c \
		-lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_door_test" > "${tmp:?}/out" 2>&1
}
if ! door_test "$rm_dir/rm_surf.c"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_door_test.c failed or does not compile"
else
	door=$(sed -n 's/^rm_door_test: //p' "${tmp:?}/out" | tail -n 1)
	case $door in *", 0 failed") ;; *) bad "tests/metal/rm_door_test.c printed no result line"; door="";; esac
	if [ "$mskip" != 1 ]; then
	for door_m in 's/!R_DrawTranslucentFace(w, /0 \&\& &/' 's/d.nowrite = !depth_write;/d.nowrite = depth_write * 0;/' \
		's/rmb_depth_offset(gl_zfix->value != 0);/;/' 's/rmb_depth_offset(0);/;/' \
		's/RM_Detail_Lights(currententity);/;/' 's/RM_Detail_Lights(NULL);/;/'; do
		sed "$door_m" "$rm_dir/rm_surf.c" > "${tmp:?}/rm_surf_door.c"
		rc=0
		door_test "${tmp:?}/rm_surf_door.c" || rc=$?
		if cmp -s "$rm_dir/rm_surf.c" "${tmp:?}/rm_surf_door.c" || [ "$rc" = 99 ]; then
			bad "the door's mutant ($door_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_door_test.c passes a mutant ($door_m)"
		else
			door_mut=$((door_mut + 1))
		fi
	done
	fi
fi
seg 21.55 "; door ${door:-host test}, $door_mut mutants refused"

# what a ray finds at a model (TASK442): the table's reader (common/mtl_rthit_math.h) and its writer (header/rm_rthit.h) on the
# host, with the lines of rm_rtdir.metal and rm_rtwater.metal that ask it; each scratch mutant of one of the four files must
# fail it, a shader's with the line that names what it broke
mir="" mir_mut=0
mirror_test() { # <tree>: builds it against the tree's two headers, runs it on the tree's two shaders; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -I"$1" -o "${tmp:?}/rm_mirror_test" tests/metal/rm_mirror_test.c -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_mirror_test" "$1" > "${tmp:?}/out" 2>&1
}
mirror_tree() { # a fresh scratch copy of the four files, laid out as the renderer's directory
	rm -rf "${tmp:?}/mir"
	mkdir -p "${tmp:?}/mir/common" "${tmp:?}/mir/header" &&
		cp "$rm_dir/common/mtl_rthit_math.h" "${tmp:?}/mir/common/mtl_rthit_math.h" &&
		cp "$rm_dir/header/rm_rthit.h" "${tmp:?}/mir/header/rm_rthit.h" &&
		cp "$rm_dir/rm_rtdir.metal" "$rm_dir/rm_rtwater.metal" "${tmp:?}/mir/"
}
if ! mirror_test "$rm_dir"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_mirror_test.c failed or does not compile"
else
	mir=$(sed -n 's/^rm_mirror_test: //p' "${tmp:?}/out" | tail -n 1)
	case $mir in *", 0 failed") ;; *) bad "tests/metal/rm_mirror_test.c printed no result line"; mir="";; esac
	if [ "$mskip" != 1 ]; then
	# file@sed script@the line a shader's mutant must print (empty: any red case)
	while IFS='@' read -r mir_f mir_m mir_w; do
		[ -n "$mir_f" ] || continue
		if ! mirror_tree; then
			bad "the mirror's scratch tree could not be made"
			break
		fi
		sed "$mir_m" "$rm_dir/$mir_f" > "${tmp:?}/mir/$mir_f"
		rc=0
		mirror_test "${tmp:?}/mir" || rc=$?
		if cmp -s "$rm_dir/$mir_f" "${tmp:?}/mir/$mir_f" || [ "$rc" = 99 ]; then
			bad "the mirror's mutant of $mir_f ($mir_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_mirror_test.c passes a mutant of $mir_f ($mir_m)"
		elif [ -n "$mir_w" ] && ! grep -qxF "mirror: $mir_w" "${tmp:?}/out"; then
			bad "the mirror's mutant of $mir_f ($mir_m) is red without the line 'mirror: $mir_w'"
		else
			mir_mut=$((mir_mut + 1))
		fi
	done <<'MIRROR_MUTANTS'
common/mtl_rthit_math.h@s/(inst >= rows))/(inst > rows))/@
common/mtl_rthit_math.h@s/(prim >= ntris) || //@
common/mtl_rthit_math.h@s/ || (skin >= MTL_RTHIT_SKINS))/)/@
common/mtl_rthit_math.h@s/(st > words) || //@
common/mtl_rthit_math.h@s/bu = mtl_rthit_01(u);/bu = mtl_rthit_01(u * 0.5f);/@
common/mtl_rthit_math.h@s/bv = mtl_rthit_01(v);/bv = v;/@
common/mtl_rthit_math.h@s/at.a = (float)(ba >> 16) \/ 65535.0f;/at.a = 1.0f;/@
common/mtl_rthit_math.h@s/at.g = (float)(rg >> 16) \/ MTL_RTHIT_LIGHT_ONE;/at.g = at.r;/@
header/rm_rthit.h@s/if ((i < 0) || (i >= num_st))/if (i < 0)/@
header/rm_rthit.h@s/(count <= (len - ofs) \/ size)/(count <= len - ofs + size)/@
header/rm_rthit.h@s/if (\*n >= (int)MTL_RTHIT_SKINS)/if (*n > (int)MTL_RTHIT_SKINS)/@
header/rm_rthit.h@s/if (idx\[i\] >= nverts)/if (idx[i] > nverts)/@
rm_rtdir.metal@s/const uint mask = (hits\[0\] != 0u) ? MTL_RTW_MASK : MTL_RTAO_MASK;/const uint mask = MTL_RTW_MASK;/@the mirror's ray does not meet what the water's meets
rm_rtdir.metal@s/if (rm_rthit_over(hits, skins, hit.instance_id, hit.primitive_id, /if (rm_rthit_over(hits, skins, hit.instance_id, 0u, /@the mirror on metal does not ask the table at a model
rm_rtdir.metal@s/return acc.rgb;/continue;/@the mirror goes on behind a solid model
rm_rtdir.metal@s/return (acc.a < 1.0f) ? acc.rgb + acc.a \* c : c;/return c;/@the mirror drops the wall behind a see-through model
rm_rtwater.metal@s/if ((from == MTL_RTW_MISS) \&\& (kind == 2) \&\& /if ((kind == 2) \&\& /@the water asks the table for a model the picture shows
rm_rtwater.metal@s/rm_rthit_over(hits, skins, hit.instance_id, hit.primitive_id, /rm_rthit_over(hits, skins, 0u, hit.primitive_id, /@the water does not ask the table at a model
rm_rtwater.metal@s/if (rm_rthit_done(acc))/if (false)/@the water goes on behind a solid model
rm_rtwater.metal@s/rc = acc.rgb + acc.a \* rc;/rc = acc.rgb;/@the water drops what is behind a see-through model
MIRROR_MUTANTS
	fi
fi
# the setting is off until the looks are switched on together, and is not saved: a configuration of an older build has none
grep -qF 'r_rt_mirror_models = ri.Cvar_Get("r_rt_mirror_models", "0", 0);' "$rm_dir/rm_rtscene.c" ||
	bad "rm_rtscene.c: r_rt_mirror_models is not 0 by default and unsaved"
seg 21.56 "; mirror ${mir:-host test}, $mir_mut mutants refused"

# what the scene gives the bloom (TASK425): rm_effects.c, rm_surf.c and rm_warp.c whole, and a back end that writes down
# the sources and the covers in their order; and r_particle_soft's particles, at the view's brightness too, and sprites (TASK428), with rm_light.c and the
# rules of rm_pure.c and common/mtl_shader_math.h; scratch mutants of the six must fail it
glow="" glow_mut=0
glow_test() { # <the directory of the six files below>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -Wno-sign-compare '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -include "$1/mtl_shader_math.h" -o "${tmp:?}/rm_glow_test" \
		tests/metal/rm_glow_test.c "$1/rm_effects.c" "$1/rm_surf.c" "$1/rm_warp.c" "$1/rm_light.c" "$1/rm_pure.c" \
		"$rm_dir/rm_lightmap.c" "$rm_dir/rm_gbuf.c" \
		"$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/client/refresh/files/surf.c src/common/shared/shared.c \
		-lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_glow_test" > "${tmp:?}/out" 2>&1
}
glow_from="rm_effects.c rm_surf.c rm_warp.c rm_light.c rm_pure.c common/mtl_shader_math.h"
mkdir "${tmp:?}/glowm"
for f in $glow_from; do cp "$rm_dir/$f" "${tmp:?}/glowm/"; done
if ! glow_test "${tmp:?}/glowm"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_glow_test.c failed or does not compile"
else
	glow=$(sed -n 's/^rm_glow_test: //p' "${tmp:?}/out" | tail -n 1)
	case $glow in *", 0 failed") ;; *) bad "tests/metal/rm_glow_test.c printed no result line"; glow="";; esac
	if [ "$mskip" != 1 ]; then
	while IFS='@' read -r glow_f glow_m; do
		for f in $glow_from; do cp "$rm_dir/$f" "${tmp:?}/glowm/"; done
		case $glow_f in mtl_*) f=common/$glow_f.h ;; *) f=$glow_f.c ;; esac
		sed "$glow_m" "$rm_dir/$f" > "${tmp:?}/glowm/${f##*/}"
		rc=0
		glow_test "${tmp:?}/glowm" || rc=$?
		if cmp -s "$rm_dir/$f" "${tmp:?}/glowm/${f##*/}" || [ "$rc" = 99 ]; then
			bad "the glow's mutant ($glow_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_glow_test.c passes a mutant ($glow_m)"
		else
			glow_mut=$((glow_mut + 1))
		fi
	done <<'EOT'
rm_surf@s/for (s = r_glow_surfaces;/for (s = NULL;/
rm_surf@s/r_glow_sky = 1;/;/
rm_surf@s/r_cover_surfaces = r_alpha_surfaces;/;/
rm_surf@s/(!(currententity->flags & RF_TRANSLUCENT) && !mtl_glow/(!mtl_glow/
rm_warp@s/RM_DrawSkyBoxOf(view, MTL_GLOW_SKY,/RM_DrawSkyBoxOf(view, 1.0f,/
rm_effects@s/RM_GB_JitterOut()/(const float[2]){ 0, 0 }/
rm_effects@s/? MTL_GLOW_COVER : MTL_GLOW_NONE;/? MTL_GLOW_NONE : MTL_GLOW_NONE;/
rm_effects@s/depth_write = pass ? depth_write : 1;/depth_write = !pass;/
rm_effects@s/if (glow && !mtl_glow_particle/if (glow > 1 \&\& !mtl_glow_particle/
rm_effects@s/glow_ready = any && /glow_ready = /
rm_effects@s/else if (lit && rm_particle_lit(p.color))/else if (lit)/
rm_effects@s/else if (lit && rm_particle_lit/else if (!lit \&\& rm_particle_lit/
rm_effects@s/R_SoftOn() && !r_fullbright->value && /R_SoftOn() \&\& /
rm_effects@s/ && !(r_newrefdef.rdflags & RDF_NOWORLDMODEL);/;/
rm_effects@s/			if (fresh)/			if (0)/
rm_effects@s/= lit ? RM_RTDir_Bright() : 0.0f;/= 0.0f;/
rm_effects@s/	if (bright > 0)$/	if (bright > 1)/
rm_effects@s/		c = mtl_light_hold(c, 1.0f);/		;/
rm_effects@s/(blend && R_SoftOn())/R_SoftOn()/
rm_effects@s/want = (e->flags & RF_TRANSLUCENT) && /want = /
rm_light@s/^	VectorCopy(p, at.origin);/	VectorCopy(vec3_origin, at.origin);/
rm_light@/^R_LightPointAt/,/^}/s/VectorCopy(spot, lightspot);//
rm_effects@s/rm_soft_on(R_BloomLook(), /rm_soft_on(RM_PresentationMode(), /
rm_pure@s/return look && (value != 0.0f) && /return (look < 2) \&\& (value != 0.0f) \&\& /
rm_pure@s/(value != 0.0f) && (value == value);/(value != 0.0f);/
rm_pure@s/(color <= 239)/(color <= 238)/
rm_pure@s/rgba\[i\] \*= (l >= 1.0f) ? 1.0f :/rgba[i] *= /
rm_pure@s/if (c->fresh >= RM_PLIGHT_MAX)/if (0)/
rm_pure@s/r : RM_SOFT_SPRITE_MAX)/r : r)/
mtl_shader_math@s/return (t < 1.0f) ? ((t > 0.0f) ? t : 0.0f) : 1.0f;/return (t < 1.0f) ? t : 1.0f;/
mtl_shader_math@s/t = (scene - frag) \/ range;/t = scene - frag;/
mtl_shader_math@s/return b \/ (2.0f \* d - 1.0f + a);/return b \/ (d + a);/
EOT
	fi
fi
seg 21.57 "; glow ${glow:-host test}, $glow_mut mutants refused"

# the shot marks (TASK427, TASK436): tests/unit/test_rm_marks.c, which `make test` runs, here with a runner of its own, so
# that a scratch mutant of rm_marks.c can be refused: a dent worn by 200 that is no dent any more
marks_mut=0
cat > "${tmp:?}/marks_main.c" <<'EOT'
#include <stdio.h>
#include <stdlib.h>
#include "tests/unit/test.h"
static t_case_t *cases;
static int failed;
void t_register(t_case_t *tc) { tc->next = cases; cases = tc; }
void t_fail(const char *file, int line, const char *fmt, ...) { (void)fmt; failed++; printf("FAIL %s:%d\n", file, line); }
void t_abort_test(void) { exit(1); }
int main(void) { int n = 0; for (; cases; cases = cases->next, n++) { cases->fn(); } printf("marks: %d tests, %d failed\n", n, failed); return failed || !n; }
EOT
marks_test() { # <rm_marks.c>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -Wno-sign-compare -Wno-missing-field-initializers -DDEDICATED_ONLY '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I. -I"$rm_dir" -I"$rm_dir/header" -o "${tmp:?}/marks_test" \
		"${tmp:?}/marks_main.c" tests/unit/test_rm_marks.c "$1" -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/marks_test" > "${tmp:?}/out" 2>&1
}
if ! marks_test "$rm_dir/rm_marks.c"; then
	cat "${tmp:?}/out"
	bad "tests/unit/test_rm_marks.c failed or does not compile"
elif [ "$mskip" != 1 ]; then
	sed 's/fmaxf(powf(RM_MARK_WORN, m->worn), RM_MARK_WORN_MIN)/powf(RM_MARK_WORN, m->worn)/' "$rm_dir/rm_marks.c" > "${tmp:?}/rm_marks.c"
	rc=0
	marks_test "${tmp:?}/rm_marks.c" || rc=$?
	if cmp -s "$rm_dir/rm_marks.c" "${tmp:?}/rm_marks.c" || [ "$rc" = 99 ]; then
		cat "${tmp:?}/out"
		bad "the marks' mutant changes nothing or does not compile"
	elif [ "$rc" = 0 ]; then
		bad "tests/unit/test_rm_marks.c passes a dent that is worn to 0"
	else
		marks_mut=1
	fi
fi
seg 21.58 "; the marks' host test, $marks_mut mutant refused"
# r_burst (TASK457): the fire and the smoke in place of an explosion's model. common/mtl_burst_math.h, which rm_burst.metal
# runs too, and the rules of rm_burstpure.c, on the host (tests/metal/rm_burst_test.c); scratch mutants of the two must
# fail it: the setting in a look without it or with no number; a lit model, the view weapon's and one of another name
# taken for a burst; a frame alone in its run given an age; a box of any size; two bursts at one place with one seed; the
# near faces drawn too; more left than the game's own burst hides; a cover past what is left; something at the rim; the
# ellipsoid for an outline; no cooling; a light that falls as the heat rises; smoke that shines in a dark room; a seed
# the noise does not read. TASK457's second round: a fade that starts at half a second; a core that is not held; smoke
# that glows when the burst is cold; a burst eaten away while the game's model is opaque; no skin, so a flat white lump;
# white after the flash; a thick young skin; a flash that never ends; full size at once; forty samples far away; no
# thinning before the level; no column, no stem and no cap; a depth that is not mtl_soft_dist's; a depth when the burst
# is no longer whole, and one wider than what is opaque; a depth behind the eye for an eye inside the burst; a depth that
# reaches to where the fire is thin; a column judged by one of its two widths. The repairs after the first review: a
# mod's file under the game's name taken for the game's; a file known by its size alone, and by its sum alone; the bursts
# of a view drawn from near to far; two at one distance swapped; a face counted as in the way with both ends on one of
# its sides, and with the way passing beside it; a burst behind a see-through face drawn after it. And read in the
# source, since no host test draws: the traced scene leaves out a model the fire stands in for (no mirror shows the ball
# under the fire), and the view draws the bursts that wait before its see-through faces and after them. Under MetalFX's
# denoiser (the page's "The scalers"): a burst behind a see-through face drawn after the scaler, and one before it drawn late
# without the denoiser; a rectangle without a height taken; the depth's scale the wrong way round; the jitter left out of the
# depth's place, and with the wrong sign; the matrix still jittered; the view weapon's range not read; a ray across the view
# with an end; a pixel's middle half a pixel off; two of the four shares wrong; the screen's blend not by the fire's alpha.
# TASK461, the light of a bolt's hit in place of its ball: a mod's file of the ball taken, and a ball with a skin of its own;
# the ball's name taken for an explosion's; the game's "no plane" taken for a direction; a room without axes for a wall that
# faces along x; the light that faces the eye as high as the one on a face; a skin the game does not give as a colour; a life
# past the game's; the fragment function not told that it is a hit, nor of which colour; a light that ends with a step, and
# one that outlives the ball; light past the room's end; tongues all around; tongues of one length; a pool that goes out at
# once and tongues that leap to their length; a middle that stays white; yellow for orange; light in the air past a face's edge; light seen from behind the face; a wall
# that hides nothing; a cover past 1; a light that hides nothing of what is behind it.
# TASK461, the end of a burst is smoke: a fire that never goes out; a burst whose heat does not go out with it; a glow in the
# smoke's middle that stays; smoke that is left after the burst's end; smoke of which less is left than of the fire; a sum that
# is cut by what is left of the fire alone; smoke as thick on a ray's way as the fire was.
# TASK461, the game's flash: its name taken for the ball of a hit; the orange of a blaster's bolt; a course that takes three
# tenths of a second in a model that lives one; another file's sum; an orange for its yellow white.
burst="" burst_mut=0
burst_from="rm_burstpure.c common/mtl_shader_math.h common/mtl_burst_math.h"
burst_copy() { for f in $burst_from; do cp "$rm_dir/$f" "${tmp:?}/burstm/$f" || return 1; done; }
burst_test() { # <the directory of rm_burstpure.c and common/>: builds and runs it; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -I"$1/common" -I"$rm_dir" -o "${tmp:?}/rm_burst_test" tests/metal/rm_burst_test.c "$1/rm_burstpure.c" \
		-lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rm_burst_test" > "${tmp:?}/out" 2>&1
}
mkdir -p "${tmp:?}/burstm/common"
if ! burst_copy || ! burst_test "${tmp:?}/burstm"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_burst_test.c failed or does not compile"
else
	burst=$(sed -n 's/^rm_burst_test: //p' "${tmp:?}/out" | tail -n 1)
	case $burst in *", 0 failed") ;; *) bad "tests/metal/rm_burst_test.c printed no result line"; burst="";; esac
	if [ "$mskip" != 1 ]; then
	while IFS='@' read -r burst_f burst_m; do
		burst_copy || bad "the burst's files could not be copied"
		case $burst_f in mtl_*) f=common/$burst_f.h ;; *) f=$burst_f.c ;; esac
		sed "$burst_m" "$rm_dir/$f" > "${tmp:?}/burstm/$f"
		rc=0
		burst_test "${tmp:?}/burstm" || rc=$?
		if cmp -s "$rm_dir/$f" "${tmp:?}/burstm/$f" || [ "$rc" = 99 ]; then
			bad "the burst's mutant ($burst_m) changes nothing or does not compile"
		elif [ "$rc" = 0 ]; then
			bad "tests/metal/rm_burst_test.c passes a mutant ($burst_m)"
		else
			burst_mut=$((burst_mut + 1))
		fi
	done <<'EOT'
rm_burstpure@s/return look && (value != 0.0f) && (value == value);/return (look || 1) \&\& (value != 0.0f) \&\& (value == value);/
rm_burstpure@s/return look && (value != 0.0f) && (value == value);/return look \&\& (value != 0.0f);/
rm_burstpure@s/if (!(flags & RM_RF_FULLBRIGHT) || has_skin ||/if (has_skin ||/
rm_burstpure@s/(flags & (RM_RF_WEAPONMODEL | RM_RF_DEPTHHACK/(flags \& (RM_RF_DEPTHHACK/
rm_burstpure@s/return own && rm_burst_model(name);/return own \&\& (name != NULL);/
rm_burstpure@s/return own && rm_burst_model(name);/return (own >= 0) \&\& rm_burst_model(name);/
rm_burstpure@s/if ((f->size == size) && (f->sum == sum) && !strcmp(f->name, name))/if ((f->size == size) \&\& (sum || f->sum) \&\& !strcmp(f->name, name))/
rm_burstpure@s/if ((f->size == size) && (f->sum == sum) && !strcmp(f->name, name))/if ((f->sum == sum) \&\& !strcmp(f->name, name))/
rm_burstpure@s/if (before >= d)/if (before <= d)/
rm_burstpure@s/if (before >= d)/if (before > d)/
rm_burstpure@s/if (!(((d0 > 0.0) && (d1 < 0.0)) || ((d0 < 0.0) && (d1 > 0.0))))/if (d0 == d1)/
rm_burstpure@s/(e\[0\] \* w\[1\] - e\[1\] \* w\[0\]) \* nrm\[2\] < 0.0)/(e[0] * w[1] - e[1] * w[0]) * nrm[2] < -1.0e30)/
rm_burstpure@s/return (crossed > 0) ? RM_BURST_BEHIND : RM_BURST_BEFORE;/return (crossed > 0) ? RM_BURST_BEFORE : RM_BURST_BEHIND;/
rm_burstpure@s/return \*count > 1;/return 1;/
rm_burstpure@s/return (n > 0) && (n == rm_burst_stem(b))/return (n == rm_burst_stem(b))/
rm_burstpure@s/(half > RM_BURST_MAX_HALF) || (fabsf/(fabsf/
rm_burstpure@s/|| !(half >= 0.0f) ||$/||/
rm_burstpure@s/const float half = h + (oh - h) \* backlerp;/const float half = h + (oh - h) * backlerp * 0.0f;/
rm_burstpure@s/f\[3\] = yaw;/f[3] = yaw * 0.0f;/
rm_burstpure@s/if (!((float)s \* d - b->half\[i\] < 0.0f))/if (d != d)/
rm_burstpure@s/rows\[i\]\[k\] = b->axis\[i\]\[k\] \/ b->half\[i\];/rows[i][k] = b->axis[i][k];/
rm_burstpure@s/u->light\[k\] = mtl_clamp01(light\[k\]);/u->light[k] = light[k];/
mtl_burst_math@s/return 0.34f \* t \* (0.4f + 0.6f \* t);/return 0.5f * t * (0.4f + 0.6f * t);/
mtl_burst_math@s/(age - 0.87f) \/ (MTL_BURST_OPAQUE - 0.87f)/(age - 0.5f) \/ (MTL_BURST_OPAQUE - 0.5f)/
mtl_burst_math@s/return 1.0f - 0.66f \* mtl_burst_ease(/return 1.0f - 0.2f * mtl_burst_ease(/
mtl_burst_math@s/return (a > left) ? ((a > 0.0f) ? (left \/ a) : 0.0f) : 1.0f;/return (a > left + 1.0f) ? ((a > 0.0f) ? (left \/ a) : 0.0f) : 1.0f;/
mtl_burst_math@s/return body \* holes \* mtl_clamp01((1.0f - r) \* 6.0f);/return body * holes * mtl_clamp01((1.0f - r) * 6000.0f);/
mtl_burst_math@s/return (MTL_BURST_EDGE + MTL_BURST_LOBE \* (lobe - 0.5f)) \* mtl_burst_young(age);/return (1.0f + 0.0f * lobe) * mtl_burst_young(age);/
mtl_burst_math@s/const float c = 1.7f \* MTL_BURST_EXP(-0.75f \* a);/const float c = 1.7f;/
mtl_burst_math@s/return 1.45f - 1.0f \* mtl_burst_ease(mtl_clamp01((age - 0.7f) \/ 0.8f));/return 1.45f - 1.0f * mtl_burst_ease((age - 0.7f) \/ 0.8f);/
mtl_burst_math@s/c.g = mtl_clamp01(1.5f \* t \* t - 0.03f);/c.g = mtl_clamp01(3.0f * t * (1.0f - t));/
mtl_burst_math@s/o.r = 0.20f \* (k \* light.r + 0.5f \* c.r + g);/o.r = 0.20f * (k + 0.0f * light.r + 0.5f * c.r + g);/
mtl_burst_math@s/const float g = 0.55f \* mtl_clamp01((mtl_burst_cool(age) - 0.3f) \* 1.43f)/const float g = 0.55f * mtl_clamp01((mtl_burst_cool(age) + 1.0f) * 1.43f)/
mtl_burst_math@s/((unsigned int)z \* 0xcb1ab31fu) ^ (seed \* 0x9e3779b9u);/((unsigned int)z * 0xcb1ab31fu) ^ (seed * 0u);/
mtl_burst_math@s/const float holes = mtl_clamp01((n - mtl_burst_eaten(u)) \* 4.0f);/const float holes = 1.0f + 0.0f * u;/
mtl_burst_math@s/return 2.8f \* (u - 0.6f) - 0.25f;/return 2.8f * (u - 0.2f) - 0.25f;/
mtl_burst_math@s/const float face = 0.5f + 0.5f \* mtl_clamp01(inside \/ mtl_burst_skin(a));/const float face = 1.0f + 0.0f * inside;/
mtl_burst_math@s/const float cap = 1.0f - 0.2f \* mtl_clamp01((a - 0.1f) \/ 0.25f);/const float cap = 1.0f + 0.0f * a;/
mtl_burst_math@s/return 1.0f - 0.85f \* young \* (/return 1.0f - 0.0f * young * (/
mtl_burst_math@s/return 1.0f + 0.8f \* mtl_clamp01(1.0f - ((age > 0.0f) ? age : 0.0f) \/ 0.1f);/return 1.8f + 0.0f * age;/
mtl_burst_math@s/return 0.72f + 0.28f \* mtl_burst_ease(/return 1.0f + 0.0f * mtl_burst_ease(/
mtl_burst_math@s/#define MTL_BURST_STEPS_FAR 16/#define MTL_BURST_STEPS_FAR 40/
mtl_burst_math@s/return mtl_clamp01(gap \/ MTL_BURST_SOFT);/return 1.0f + 0.0f * gap;/
mtl_burst_math@s/return mtl_clamp01((tall \/ wide - 1.05f) \* 3.0f);/return 0.0f * tall * wide;/
mtl_burst_math@s/const float stem = 1.0f + col \* (1.2f + 2.2f \* u) \* mtl_clamp01((0.25f - ez) \* 1.4f);/const float stem = 1.0f + 0.0f * col * u * ez;/
mtl_burst_math@s/const float cap = 1.0f - 0.35f \* col \* mtl_clamp01((ez - 0.1f) \* 2.5f);/const float cap = 1.0f + 0.0f * col * ez;/
mtl_burst_math@s/return 0.5f \* (b \/ dist - a) + 0.5f;/return 0.5f * (b \/ dist - a);/
mtl_burst_math@s/return (enter > 0.0f) ? enter : solid;/return enter + 0.0f * solid;/
mtl_burst_math@s/#define MTL_BURST_SOLID 0.14f/#define MTL_BURST_SOLID 0.04f/
mtl_burst_math@s/return ((age >= 0.0f) && (age < 0.87f) && (rho > 0.0f)) ? rho : 0.0f;/return ((age >= 0.0f) \&\& (rho > 0.0f)) ? rho : 0.0f;/
mtl_burst_math@s/const float rho = mtl_burst_end(lobe, age) - MTL_BURST_SOLID - eaten;/const float rho = mtl_burst_end(lobe, age) + MTL_BURST_SOLID - eaten;/
rm_burstpure@s/u->col = mtl_burst_column((b->half\[0\] > b->half\[1\]) ? b->half\[0\] : b->half\[1\], b->half\[2\]);/u->col = mtl_burst_column(b->half[0], b->half[2]);/
rm_burstpure@s/return (denoised && (side == RM_BURST_BEFORE)) ? RM_BURST_LATE : side;/return denoised ? RM_BURST_LATE : side;/
rm_burstpure@s/return (denoised && (side == RM_BURST_BEFORE)) ? RM_BURST_LATE : side;/return ((denoised || 1) \&\& (side == RM_BURST_BEFORE)) ? RM_BURST_LATE : side;/
mtl_burst_math@s/if (!(vp\[2\] > 0.0f) || !(vp\[3\] > 0.0f) || !(rect\[2\] > 0.0f) || !(rect\[3\] > 0.0f))/if (!(rect[2] > 0.0f))/
mtl_burst_math@s/out->deep = vp\[3\] \/ rect\[3\];/out->deep = rect[3] \/ vp[3];/
mtl_burst_math@s/out->from\[0\] = vp\[0\] + jx;/out->from[0] = vp[0];/
mtl_burst_math@s/out->from\[1\] = vp\[1\] + jy;/out->from[1] = vp[1] - jy;/
mtl_burst_math@s/out->at\[1\] = rect\[1\];/out->at[1] = rect[0];/
mtl_burst_math@s/ox = -2.0f \* jx \/ vp\[2\];/ox = 2.0f * jx \/ vp[2];/
mtl_burst_math@s/oy = 2.0f \* jy \/ vp\[3\];/oy = 2.0f * jy \/ vp[2];/
mtl_burst_math@s/return (d < MTL_BURST_NEAR) ? 0.0f : mtl_burst_level(d, a, b, along);/return (d < 0.0f) ? 0.0f : mtl_burst_level(d, a, b, along);/
mtl_burst_math@s/return ((level > 0.0f) && (along > 1.0e-4f)) ? level \/ along : 1.0e30f;/return (level > 0.0f) ? level \/ along : 1.0e30f;/
mtl_burst_math@s/return from + (f - at) \* deep - 0.5f;/return from + (f - at) * deep;/
mtl_burst_math@s/const float x = ((k == 1) || (k == 3)) ? px : 1.0f - px;/const float x = (k == 1) ? px : 1.0f - px;/
mtl_burst_math@s/const float y = (k >= 2) ? py : 1.0f - py;/const float y = (k >= 1) ? py : 1.0f - py;/
mtl_burst_math@s/return (1.0f - b) \* c + a \* b \* tint;/return (1.0f - b) * c + (a * 0.0f + 1.0f) * b * tint;/
mtl_burst_math@s/return (1.0f - b) \* c + a \* b \* tint;/return c + a * b * tint;/
rm_burstpure@s/return (own && !has_skin && !(flags/return (!has_skin \&\& !(flags/
rm_burstpure@s/return (own && !has_skin && !(flags/return (own \&\& !(flags/
rm_burstpure@s/return RM_BURST_HIT;$/return RM_BURST_FIRE;/
rm_burstpure@s/if ((fabsf(d\[0\] - none\[0\]) < 1.0e-3f)/if ((fabsf(d[0] - none[0]) < -1.0f)/
rm_burstpure@s/t\[least\] = 1.0f;/t[0] = 1.0f;/
rm_burstpure@s/out->half\[2\] = MTL_HIT_HIGH \* (free_ ? MTL_HIT_FREE_HIGH : 1.0f);/out->half[2] = MTL_HIT_HIGH;/
rm_burstpure@s/out->tint = ((skin == 1) || (skin == 2)) ? skin : 0;/out->tint = skin;/
rm_burstpure@s/out->life = MTL_HIT_LIFE;/out->life = 1.0f;/
rm_burstpure@s/u->m0\[3\] = (float)b->hit;/u->m0[3] = 0.0f;/
rm_burstpure@s/u->m1\[3\] = (float)b->tint;/u->m1[3] = 0.0f;/
mtl_burst_math@s/return (age >= 0.0f) ? t \* t : 0.0f;/return (age >= 0.0f) ? ((t > 0.0f) ? 1.0f : 0.0f) : 0.0f;/
mtl_burst_math@s/const float t = mtl_clamp01(1.0f - age \/ MTL_HIT_LIFE);/const float t = mtl_clamp01(1.0f - age \/ 0.5f);/
mtl_burst_math@s/if (!(r < 1.0f) || !(h < 1.0f) || !(left > 0.0f))/if (!(left > 0.0f))/
mtl_burst_math@s/mtl_clamp01(1.0f - ((off < 0.0f) ? -off : off) \/ (0.16f + 0.3f \* thin)) : 0.0f;/mtl_clamp01(1.0f + 0.0f * off * thin) : 0.0f;/
mtl_burst_math@s/t.len = 0.35f + 0.65f \* shrt \* shrt;/t.len = 0.8f + 0.0f * shrt;/
mtl_burst_math@s/return mtl_clamp01((0.18f - age) \/ 0.13f);/return (age < 0.1f) ? 1.0f : 0.0f;/
mtl_burst_math@s/return 0.5f + 0.5f \* (1.0f - t \* t);/return (age < 0.05f) ? 0.5f : 1.0f + 0.0f * t;/
mtl_burst_math@s/return mtl_clamp01((0.12f - age) \/ 0.06f);/return mtl_clamp01(1.0f + age);/
mtl_burst_math@s/c.g = 0.44f + 0.56f \* w;/c.g = 1.0f;/
mtl_burst_math@s/return mtl_clamp01(1.0f - (under - 1.5f) \/ 3.0f);/return mtl_clamp01(1.0f + under * 0.0f);/
mtl_burst_math@s/if (!(oz >= low))/if (0)/
mtl_burst_math@s/float t0 = 0.0f, t1 = end, a, b;/float t0 = 0.0f, t1 = end + 1.0e30f, a, b;/
mtl_burst_math@s/return (sum > 0.0f) ? (1.0f - MTL_BURST_EXP(-sum)) : 0.0f;/return (sum > 0.0f) ? sum : 0.0f;/
mtl_burst_math@s/#define MTL_HIT_HIDES 0.7f/#define MTL_HIT_HIDES 0.0f/
mtl_burst_math@s/return mtl_burst_ease(mtl_clamp01((age - 0.8f) \/ 0.4f));/return 0.0f * age;/
mtl_burst_math@s/o.heat \*= 1.0f - mtl_burst_out(age);/o.heat *= 1.0f;/
mtl_burst_math@s/g \*= 1.0f - mtl_burst_out(age);/g *= 1.0f;/
mtl_burst_math@s/if (!(age < end) || !(age >= 0.0f))/if (!(age >= 0.0f))/
mtl_burst_math@s/return t \* (2.0f - t);/return 0.3f * t;/
mtl_burst_math@s/return smoke + (left - smoke) \* mtl_clamp01(fire);/return left + 0.0f * (smoke + fire);/
mtl_burst_math@s/return mtl_burst_smoke_left(age, life) \* (1.0f - 0.5f \* mtl_burst_out(age));/return mtl_burst_smoke_left(age, life);/
rm_burstpure@s/return RM_BURST_FLASH;$/return RM_BURST_HIT;/
rm_burstpure@s/out->tint = 3;/out->tint = 0;/
rm_burstpure@s/frames \* 3.0f, out)/frames, out)/
rm_burstpure@s/0xdd4b7fa7f750b354ull/0xdd4b7fa7f750b355ull/
mtl_burst_math@s/c.g = 0.82f + 0.18f \* w;/c.g = 0.44f + 0.18f * w;/
EOT
	fi
fi
grep -q 'if (R_BurstTakes(e))' "$rm_dir/rm_rtscene.c" ||
	bad "rm_rtscene.c keeps a model that r_burst takes in the traced scene: a mirror shows the ball under the fire"
awk '/R_BurstFlush\(&r_view, 0\);/ { a = NR } /R_DrawAlphaSurfaces\(&r_view\);/ { s = NR } /R_BurstFlush\(&r_view, 1\);/ { b = NR }
	END { exit !(a && b && (a < s) && (s < b)) }' "$rm_dir/rm_main.c" ||
	bad "rm_main.c does not draw the bursts that wait before the see-through faces of a G-buffer view and after them"
# Under MetalFX's denoiser the fire is drawn after the scaler (TASK457, "The scalers"). No host test draws, so it is read in
# the source: the turn of a burst that waited is rm_burst_when's, by the scaler that TASK443's specks ask for, and the glow's
# burst is never handed on; a view begins with no burst left for a scaler; the scaler draws them once its output is in the
# frame, under the denoiser alone, over the specks; the fire in the view reads one place of the depth, the late one four.
grep -q 'const int denoised = rmb_fx_ready() && (rmb_fx_held() == RM_FX_DENOISED);' "$rm_dir/rm_burst.c" &&
	grep -q 'R_BurstPaint(&h->b, h->e, view, rm_burst_when(h->side, denoised) == RM_BURST_LATE)' "$rm_dir/rm_burst.c" &&
	grep -q 'return R_BurstPaint(&b, currententity, view, 0);' "$rm_dir/rm_burst.c" ||
	bad "rm_burst.c does not hand a burst on for after the scaler by rm_burst_when and MetalFX's denoiser alone, or hands the glow's on"
awk '/^R_BurstView\(/ { v = NR } /rmb_burst_late_drop\(\);/ { d = NR } /if \(!R_BurstOn\(\)\)/ { if (v && !o) { o = NR } }
	END { exit !(v && d && o && (v < d) && (d < o)) }' "$rm_dir/rm_burst.c" ||
	bad "rm_burst.c's R_BurstView does not first forget the bursts that waited for a scaler: a later view's scaler could draw one"
awk '/copyFromTexture:fx_out/ { c = NR } /if \(fx_denoised\)/ { if (c) { f = NR } }
	/rmb_dust_fx_late\(frame, depth, rect, fx_jx, fx_jy\);/ { a = NR } /rmb_burst_fx_late\(frame, depth, rect, fx_jx, fx_jy\);/ { b = NR }
	END { exit !(c && f && a && b && (c < f) && (f < a) && (a < b)) }' "$rm_dir/rmb_metalfx.m" ||
	bad "rmb_metalfx.m does not draw the bursts that waited once the scaler's output is in the frame, under the denoiser, over the specks"
# TASK461: read in the source, since no host test draws: both fragment functions of the fire march a hit's light where the
# burst's values say so, the mirrors' list takes no hit for a fire, and a hit writes no depth.
[ "$(grep -c 'rm_rtw_fire_rich(f.rgb) \* (mtl_rtw_fire_share(' "$rm_dir/rm_rtwater.metal")" = 2 ] ||
	bad "rm_rtwater.metal: the fire's image in moving water and in a still pool does not take the image's colour (rm_rtw_fire_rich)"
grep -q 'return rm_hit_walk(in.from, in.position.xy, u, float4(wall), float4(1.0f, 0.0f, 0.0f, 0.0f), 1);' "$rm_dir/rm_burst.metal" &&
	grep -q 'out = rm_hit_walk(in.from, in.position.xy, u, walls, shares, 4);' "$rm_dir/rm_burst.metal" &&
	[ "$(grep -c 'if (u.m0.w != 0.0f)' "$rm_dir/rm_burst.metal")" = 2 ] ||
	bad "rm_burst.metal: a bolt's hit is not marched by rm_hit_walk in the view and after the scaler"
grep -q 'const float cover = mtl_burst_cover(dens, l.fire, dt, mtl_burst_left_of(l.fire, left, wisp));' "$rm_dir/rm_burst.metal" &&
	grep -q 'const float wisp = mtl_burst_wisp(age, life);' "$rm_dir/rm_burst.metal" &&
	grep -q 'burn\[k\] += trans\[k\] \* cover \* l.fire;' "$rm_dir/rm_burst.metal" &&
	grep -q 'mtl_burst_keep(1.0f - trans\[k\], mtl_burst_left_of(burn\[k\] / max(1.0f - trans\[k\], 1.0e-6f), left, thick)));' "$rm_dir/rm_burst.metal" &&
	grep -q 'const float thick = mtl_burst_smoke_left(age, life);' "$rm_dir/rm_burst.metal" ||
	bad "rm_burst.metal's rm_burst_walk does not leave the smoke of a burst's end by mtl_burst_smoke_left"
grep -q 'return R_BurstFlash(&e, (float)index - e.backlerp, out);' "$rm_dir/rm_burst.c" &&
	grep -q 'if (!rm_burst_flash(e->origin, normal, frames, out))' "$rm_dir/rm_burst.c" ||
	bad "rm_burst.c: the game's flash is not drawn as a hit's light without a face (R_BurstFlash)"
grep -q 'if (!R_BurstTakes(&e) || !R_BurstOf(&e, e.model, &b) || b.hit)' "$rm_dir/rm_burst.c" ||
	bad "rm_burst.c's R_BurstMirror hands a bolt's hit to the mirrors as a fire"
awk '/b_cannot = 0;/ { if (!c) { c = NR } } /if \(b->hit\)/ { if (c && !h) { h = NR } } /d.burst = RM_BURST_DRAW_DEPTH;/ { if (!z) { z = NR } }
	END { exit !(c && h && z && (c < h) && (h < z)) }' "$rm_dir/rm_burst.c" ||
	bad "rm_burst.c's R_BurstPaint gives a bolt's hit a depth: the light would hide the sparks behind it"
grep -q 'return rm_burst_walk(in.from, in.position.xy, u, float4(wall), float4(1.0f, 0.0f, 0.0f, 0.0f), 1);' "$rm_dir/rm_burst.metal" &&
	grep -q 'out = rm_burst_walk(in.from, in.position.xy, u, walls, shares, 4);' "$rm_dir/rm_burst.metal" ||
	bad "rm_burst.metal: the fire in the view reads one place of the depth, and the fire after the scaler the four around its pixel"
# I2 of TASK457's last review: where the scaler gives nothing after a view's fire was handed on to it, the fire is drawn
# over the stretched view all the same (rmb_fx_unscaled): rmb_gbuf.m calls it once, after the scaler's answer and after the
# stretch's draw, and it draws the specks and then the fire with no jitter taken out (the host test has that arithmetic).
# Four mutants, each of which compiles: the call gone; the call before the stretch, the fire under the view; the fire's
# draw gone; the scaler's jitter taken out of a view that still has it.
late_gbuf() { # <rmb_gbuf.m>: 0 when it draws what waited after the stretch
	awk 'index($0, "upscaled = rmb_fx_upscale(t_rcolor, t_depth, t_motion, color);") { u = NR }
		index($0, "[enc setFragmentTexture:t_rcolor atIndex:0];") { if (u) { s = NR } }
		index($0, "rmb_fx_unscaled(color, t_depth, (const float[4]){ (float)dst->x, (float)dst->y, (float)dst->w, (float)dst->h });") { n++; b = NR }
		END { exit !(u && s && (n == 1) && (u < s) && (s < b)) }' "$1"
}
late_fx() { # <rmb_metalfx.m>: 0 when rmb_fx_unscaled draws the specks and then the fire, with a jitter of 0
	awk '/^rmb_fx_unscaled\(/ { if (!f) { f = NR } } index($0, "rmb_dust_fx_late(frame, depth, rect, 0.0f, 0.0f);") { if (f) { a = NR } }
		index($0, "rmb_burst_fx_late(frame, depth, rect, 0.0f, 0.0f);") { if (f) { b = NR } } END { exit !(f && a && b && (a < b)) }' "$1"
}
late_gbuf "$rm_dir/rmb_gbuf.m" && late_fx "$rm_dir/rmb_metalfx.m" ||
	bad "a view whose scaler gives nothing is stretched without the fire that was handed on to the scaler: an explosion is not drawn at all in that frame"
# I1 of TASK429's last review: the walls' detail is made when the level is loaded, before RI_EndRegistration can return
walls_loaded() { # <rm_model.c>
	awk '/^RI_EndRegistration\(void\)/ { r = NR } index($0, "RM_Detail_MapLoaded();") { if (r && !m) { m = NR } }
		index($0, "if (Mod_HasFreeSpace() && R_ImageHasFreeSpace())") { if (r && !e) { e = NR } } END { exit !(r && m && e && (r < m) && (m < e)) }' "$1"
}
walls_loaded "$rm_dir/rm_model.c" || bad "rm_model.c does not make the walls' detail when the level is loaded: the first view makes it, and the game stands still"
if [ "$mskip" != 1 ]; then
	while IFS='@' read -r late_f late_m; do
		sed "$late_m" "$rm_dir/$late_f" > "${tmp:?}/late.src"
		rc=0
		case $late_f in rmb_gbuf.m) late_gbuf "${tmp:?}/late.src" ;; rm_model.c) walls_loaded "${tmp:?}/late.src" ;; *) late_fx "${tmp:?}/late.src" ;; esac || rc=$?
		if cmp -s "$rm_dir/$late_f" "${tmp:?}/late.src"; then
			bad "the mutant ($late_m) of $late_f changes nothing"
		elif [ "$rc" = 0 ]; then
			bad "the source check passes a mutant ($late_m) of $late_f"
		else
			burst_mut=$((burst_mut + 1))
		fi
	done <<'EOT'
rmb_gbuf.m@/rmb_fx_unscaled(color, t_depth,/d
rmb_metalfx.m@/rmb_burst_fx_late(frame, depth, rect, 0\.0f, 0\.0f);/d
rmb_metalfx.m@s/rmb_burst_fx_late(frame, depth, rect, 0\.0f, 0\.0f);/rmb_burst_fx_late(frame, depth, rect, fx_jx, fx_jy);/
rm_model.c@/RM_Detail_MapLoaded();/d
EOT
	late_line=$(grep -F 'rmb_fx_unscaled(color, t_depth,' "$rm_dir/rmb_gbuf.m" || true)
	awk -v l="$late_line" 'index($0, "rmb_fx_unscaled(color, t_depth,") { next } { print } index($0, "rmb_fx_set_gbuffer(nil, nil);") { print l }' \
		"$rm_dir/rmb_gbuf.m" > "${tmp:?}/late.src"
	if cmp -s "$rm_dir/rmb_gbuf.m" "${tmp:?}/late.src" || late_gbuf "${tmp:?}/late.src"; then
		bad "the source check passes the fire drawn before the stretch, under the stretched view"
	else
		burst_mut=$((burst_mut + 1))
	fi
fi
seg 21.58 "; burst ${burst:-host test}, $burst_mut mutants refused"

# what the settings from the OpenGL 3.2 renderer draw (TASK382): tests/metal/rmb_look_probe.m, on the GPU with no window
# and no ray tracing: the real back ends, and rm_rtfx.c with the host's stubs in place of the effects' scenes
look_mut=0
look_build() { # <a file in place of the renderer's own of its name, or empty> <out>: the probe built
	look_ms=$1
	for f in "$rm_dir"/rmb_*.m; do
		[ "${f##*/}" = "${1##*/}" ] || look_ms="$look_ms $f"
	done
	# shellcheck disable=SC2086 # look_ms is a word list
	cco -fobjc-arc -std=gnu11 -Wall -Wextra -Werror -g -O1 -fno-strict-aliasing -fwrapv ${psan:-} -I"$rm_dir" -I"$rm_dir/header" -I. \
	'-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$2" tests/metal/rmb_look_probe.m "${tmp:?}/look_rtfx.o" \
	$look_ms "$rm_dir/rm_pure.c" "$rm_dir/rm_gbuf.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_rtao.c" "$rm_dir/rm_rtdir.c" \
	"$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rttemporal.c" "$rm_dir/rm_rtwater.c" "$rm_dir/rm_rtgate.c" "$rm_dir/rm_metalfx.c" \
	"$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtmodel.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c \
	-framework Foundation -framework Metal -framework QuartzCore -framework CoreGraphics -weak_framework MetalFX -lm > "${tmp:?}/probe.out" 2>&1
}
look="GPU probe skipped" wall_look="skipped"
if [ ! -s "${tmp:?}/tree/release/ref_metal.metallib" ]; then
	[ "${CHECK_REF_METAL_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_REQUIRE=1 and the look probe cannot run: no ref_metal.metallib (${skip:-the build failed})"
	echo "check-ref-metal: the look probe skipped: no ref_metal.metallib (${skip:-the build failed})"
elif ! $cc -c -std=gnu11 -g -O1 ${psan:-} -DRM_RTFX_HOST -I"$rm_dir" -I"$rm_dir/header" -I. -Itests/metal '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' \
	-o "${tmp:?}/look_rtfx.o" "$rm_dir/rm_rtfx.c" > "${tmp:?}/probe.out" 2>&1 ||
	! look_build "" "${tmp:?}/rmb_look_probe"; then
	cat "${tmp:?}/probe.out"
	bad "tests/metal/rmb_look_probe.m does not compile"
elif ! ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rmb_look_probe" "${tmp:?}/tree/release" > "${tmp:?}/probe.out" 2>&1; then
	cat "${tmp:?}/probe.out"
	bad "tests/metal/rmb_look_probe.m failed"
elif grep -q '^rmb_look_probe: skipped: ' "${tmp:?}/probe.out"; then
	[ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and the look probe found no Metal device"
	echo "check-ref-metal: the look probe skipped: no Metal device"
elif ! grep -q '^ref_metal: bloom: .* through a copy$' "${tmp:?}/probe.out"; then
	bad "the look probe drew no bloom through a copy of the frame"
else
	look=$(sed -n 's/^rmb_look_probe: //p' "${tmp:?}/probe.out" | tail -n 1)
	case $look in *", 0 failed") ;; *) bad "tests/metal/rmb_look_probe.m printed no result line"; look="";; esac
	[ "$(grep -c '^rmb_look_probe: the detailed wall: ' "${tmp:?}/probe.out")$(grep -c '^rmb_look_probe: the glow, path [012]: ' "${tmp:?}/probe.out")" = 13 ] ||
		bad "the look probe did not draw the wall with detail and the glow of a model in its three views (FIX582)"
	wall_look="drawn"
	# TASK428: a back end that hears of no fading sprite, and one that reads the depth wrong. FIX582: the shapes and the plain
	# picture of a wall with detail exchanged, and a glow that replaces the model's light, in the view with the motion and in
	# the stock one. Each in a program of its own: <file>~<the probe's case>~<what fails>~<sed>
	if [ "$mskip" != 1 ]; then
	mkdir "${tmp:?}/lookm"
	while IFS='~' read -r look_f look_c look_w look_m; do
		sed "$look_m" "$rm_dir/$look_f" > "${tmp:?}/lookm/$look_f"
		if cmp -s "$rm_dir/$look_f" "${tmp:?}/lookm/$look_f" || ! look_build "${tmp:?}/lookm/$look_f" "${tmp:?}/rmb_look_mutant"; then
			bad "the look probe's mutant ($look_m) changes nothing or does not compile"
		elif ASAN_OPTIONS=symbolize=0:abort_on_error=0 "${tmp:?}/rmb_look_mutant" "${tmp:?}/tree/release" "$look_c" > "${tmp:?}/probe.out" 2>&1 ||
			! grep -q "^FAIL .*$look_w" "${tmp:?}/probe.out"; then
			cat "${tmp:?}/probe.out"
			bad "tests/metal/rmb_look_probe.m passes a mutant ($look_m), or fails for another reason"
		else
			look_mut=$((look_mut + 1))
		fi
	done <<'EOF'
rmb_gbuf.m~soft~soft_at~s/soft_want = want != 0;/soft_want = want < 0;/
rmb_gbuf.m~soft~soft_at~s/soft_u.b = b;/soft_u.b = 2.0f * b;/
rmb_gbuf.m~detail~red > SIDE~s/setFragmentTexture:st atIndex:3/setFragmentTexture:st atIndex:5/; s/setFragmentTexture:wt atIndex:5/setFragmentTexture:wt atIndex:3/
rmb_gbuf.m~detail~darker == 0~/which == RM_PIPE_ALIAS_GLOW)$/,/^	}/s/destinationRGBBlendFactor = MTLBlendFactorOne;/destinationRGBBlendFactor = MTLBlendFactorZero;/
rmb_resource.m~detail~darker == 0~/which == RM_PIPE_ALIAS_GLOW)$/,/^	}/s/destinationRGBBlendFactor = MTLBlendFactorOne;/destinationRGBBlendFactor = MTLBlendFactorZero;/
EOF
	[ "$look_mut" = 5 ] || bad "the look probe refused $look_mut of its 5 mutants"
	fi
fi
seg 21.6 "; look probe $look, $look_mut mutants refused; a wall with detail: the raster look and the glow $wall_look, the traced look $wall_rt"

# multisampling (r_msaa_samples, TASK360): tests/metal/rm_msaa_test.c, the whole rule and the renderer's rm_msaa.c on the
# host; where rm_main.c asks it; and tests/metal/rmb_msaa_probe.m, the real back ends on the GPU under Metal's
# validation, with no window. Each mutant of a line is refused by the test that is for it
msaa="" msaa_mut=0 msaa_rows=0 msaa_gpu="GPU probe skipped"
msaa_host() { # <rm_msaa.c> <program>: builds and runs the host test; 99 when it does not compile
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -Wno-sign-compare '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -I"$rm_dir" -o "$2" tests/metal/rm_msaa_test.c "$1" \
		src/common/shared/shared.c -lm > "${tmp:?}/out" 2>&1 || return 99
	ASAN_OPTIONS=symbolize=0:abort_on_error=0 "$2" > "${tmp:?}/out" 2>&1
}
msaa_probe() { # <dir of mutated back ends, or nothing> <program>: builds and runs the probe; 99 when it does not compile
	msaa_src=""
	for f in "$rm_dir"/rmb_*.m; do
		[ -z "$1" ] || [ ! -f "$1/${f##*/}" ] || f=$1/${f##*/}
		msaa_src="$msaa_src $f"
	done
	# shellcheck disable=SC2086 # psan and msaa_src are word lists
	cco -fobjc-arc -std=gnu11 -Wall -Wextra -Werror -g -O1 -fno-strict-aliasing -fwrapv ${psan:-} -I"$rm_dir" -I"$rm_dir/header" -I. \
		'-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$2" tests/metal/rmb_msaa_probe.m "${tmp:?}/look_rtfx.o" $msaa_src \
		"$rm_dir/rm_pure.c" "$rm_dir/rm_gbuf.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_rtao.c" "$rm_dir/rm_rtdir.c" \
		"$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rttemporal.c" "$rm_dir/rm_rtwater.c" "$rm_dir/rm_rtgate.c" "$rm_dir/rm_metalfx.c" \
		"$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtmodel.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" src/common/shared/shared.c \
		-framework Foundation -framework Metal -framework QuartzCore -framework CoreGraphics -weak_framework MetalFX -lm > "${tmp:?}/probe.out" 2>&1 || return 99
	MTL_DEBUG_LAYER=1 ASAN_OPTIONS=symbolize=0:abort_on_error=0 "$2" "${tmp:?}/tree/release" > "${tmp:?}/probe.out" 2>&1
}
msaa_mutants() { # <the function that builds and runs>: rows of <file>~<function>~<from>~<to> on the standard input
	while IFS='~' read -r m_f m_fn m_from m_to; do
		msaa_rows=$((msaa_rows + 1)) rc=0
		rm -rf "${tmp:?}/msaam"
		mkdir "${tmp:?}/msaam"
		if [ "$(fn_sub "$rm_dir/$m_f" "$m_fn" "$m_from" "$m_to" "${tmp:?}/msaam/$m_f")" != 1 ]; then
			bad "the multisampling mutant of $m_fn: its target is not there once: $m_from"
			continue
		fi
		if [ "$1" = msaa_host ]; then
			msaa_host "${tmp:?}/msaam/$m_f" "${tmp:?}/msaam/t" || rc=$?
		else
			msaa_probe "${tmp:?}/msaam" "${tmp:?}/msaam/t" || rc=$?
		fi
		case $rc in
			0) bad "the multisampling tests pass the mutant of $m_fn ($m_from -> $m_to)" ;;
			99) cat "${tmp:?}/out" "${tmp:?}/probe.out"; bad "the multisampling mutant of $m_fn ($m_from -> $m_to) does not compile" ;;
			*) msaa_mut=$((msaa_mut + 1)) ;;
		esac
	done
}
msaa_wired() { # <rm_main.c>: the count is read with the window there, and each view's is set before its pass opens
	awk '/^RI_Init\(void\)/ { f = 1 } /^RI_RenderFrame\(/ { f = 2 } /^}/ { f = 0 }
		f == 1 && /R_SetMode\(\)\)/ { w = 1 }
		f == 1 && /^\tRM_MSAA_Init\(\);/ { n += w }
		f == 2 && /^\tpath = RM_GB_Choose\(fd\);/ { p = 1 }
		f == 2 && /^\trmb_msaa_next\(RM_MSAA_View\(fd, path\)\);/ { n += p && !o }
		f == 2 && /R_RenderViewGB\(|rmb_pass_3d\(/ { o = 1 }
		END { exit n != 2 }' "$1"
}
if ! msaa_host "$rm_dir/rm_msaa.c" "${tmp:?}/rm_msaa_test"; then
	cat "${tmp:?}/out"
	bad "tests/metal/rm_msaa_test.c failed or does not compile"
else
	msaa=$(sed -n 's/^rm_msaa_test: //p' "${tmp:?}/out" | tail -n 1)
	case $msaa in *", 0 failed") ;; *) bad "tests/metal/rm_msaa_test.c printed no result line"; msaa="";; esac
	[ "$mskip" = 1 ] || msaa_mutants msaa_host <<'EOT'
rm_msaa.c~rm_msaa_samples~if (!(asked >= 2.0f))~if (asked < 2.0f)
rm_msaa.c~rm_msaa_samples~(asked < 31.0f) ? (int)asked : 31~(asked < 1e6f) ? (int)asked : 2
rm_msaa.c~rm_msaa_samples~? 0 : RM_MSAA_LOWER;~? 0 : 0;
rm_msaa.c~rm_msaa_samples~*why = RM_MSAA_ABSENT;~;
rm_msaa.c~rm_msaa_samples~view &= RM_MSAA_VIEW;~view \&= ~RM_MSAA_RT;
rm_msaa.c~RM_MSAA_Init~msaa_told = 0;~;
rm_msaa.c~RM_MSAA_Init~if (msaa_samples)~if (1)
rm_msaa.c~RM_MSAA_View~(fd->rdflags & RDF_NOWORLDMODEL) ?~0 ?
rm_msaa.c~RM_MSAA_View~rmb_msaa_failed() ?~0 ?
rm_msaa.c~RM_MSAA_View~(RM_PresentationMode() == RM_PRES_RTPRIMARY) ?~0 ?
rm_msaa.c~RM_MSAA_View~(RM_PresentationMode() == RM_PRES_RETRO) ?~0 ?
rm_msaa.c~RM_MSAA_View~rm_rtfx_wanted() ?~0 ?
rm_msaa.c~RM_MSAA_View~(path == RM_GB_PATH_GBUFFER) ?~0 ?
rm_msaa.c~RM_MSAA_View~(path == RM_GB_PATH_MOTION) ?~0 ?
rm_msaa.c~RM_MSAA_View~(R_BloomStrength(fd) > 0.0f) ?~0 ?
rm_msaa.c~RM_MSAA_View~rmb_hdr_on() ?~0 ?
rm_msaa.c~RM_MSAA_View~&& !(msaa_told & why)~
rm_msaa.c~RM_MSAA_View~rmb_msaa_drop();~;
rm_msaa.c~RM_MSAA_View~&& !(view & RM_MSAA_MENU)~
EOT
fi
msaa_wired "$rm_dir/rm_main.c" || bad "rm_main.c: RI_Init calls RM_MSAA_Init after R_SetMode, and RI_RenderFrame rmb_msaa_next(RM_MSAA_View(fd, path)) between RM_GB_Choose and the view's pass"
for m_to in '/^	RM_MSAA_Init();/d' '/^	rmb_msaa_next(/d'; do
	sed "$m_to" "$rm_dir/rm_main.c" > "${tmp:?}/msaa_main.c"
	! msaa_wired "${tmp:?}/msaa_main.c" || bad "rm_main.c without its call ($m_to) is not refused"
done
if [ ! -s "${tmp:?}/tree/release/ref_metal.metallib" ] || [ ! -s "${tmp:?}/look_rtfx.o" ]; then
	# where the build is required this fails, as the look probe above does, whose file of rm_rtfx.c this one links too
	[ "${CHECK_REF_METAL_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_REQUIRE=1 and the multisampling probe cannot run: no ref_metal.metallib (${skip:-the build failed})"
	echo "check-ref-metal: the multisampling probe skipped: no ref_metal.metallib (${skip:-the build failed})"
else
	rc=0
	msaa_probe "" "${tmp:?}/rmb_msaa_probe" || rc=$?
	if [ "$rc" != 0 ]; then
		cat "${tmp:?}/probe.out"
		bad "tests/metal/rmb_msaa_probe.m failed or does not compile"
	elif grep -q '^rmb_msaa_probe: skipped: ' "${tmp:?}/probe.out"; then
		[ "${CHECK_REF_METAL_DEVICE_REQUIRE:-0}" != 1 ] || bad "CHECK_REF_METAL_DEVICE_REQUIRE=1 and the multisampling probe found no Metal device"
		echo "check-ref-metal: the multisampling probe skipped: no Metal device"
	else
		msaa_gpu=$(sed -n 's/^rmb_msaa_probe: \([0-9]* checks\)/\1/p' "${tmp:?}/probe.out" | tail -n 1)
		case $msaa_gpu in *", 0 failed") ;; *) bad "tests/metal/rmb_msaa_probe.m printed no result line";; esac
		grep -q '^rmb_msaa_probe: 4 samples drawn$' "${tmp:?}/probe.out" || bad "the multisampling probe drew nothing with 4 samples, which every GPU has"
		grep -q 'Metal API Validation Enabled' "${tmp:?}/probe.out" || bad "the multisampling probe ran without Metal's validation"
		[ "$mskip" = 1 ] || msaa_mutants msaa_probe <<'EOT'
rmb_msaa.m~rmb_msaa_open~ok && (i < RM_PIPE_3D_COUNT)~ok && (i < RM_PIPE_ALIAS_GLOW)
rmb_msaa.m~rmb_msaa_attach~ms_next = 0;~;
rmb_msaa.m~rmb_msaa_attach~: *cleared;~: MTLClearColorMake(0, 0, 0, 1);
rmb_msaa.m~rmb_msaa_attach~ms_failed = 1;~;
rmb_msaa.m~rmb_msaa_attach~(samples != ms_count) ||~
rmb_msaa.m~rmb_msaa_begun~if (ms_samples && ms_bring)~if (0)
rmb_msaa.m~rmb_msaa_target~((*slot).width == frame.width) &&~
rmb_msaa.m~rmb_msaa_target~((*slot).height == frame.height) &&~1 &&
rmb_msaa.m~rmb_msaa_target~(rmb_msaa_refuse != RMB_MSAA_REFUSE_ALL)~1
rmb_msaa.m~rmb_msaa_drop~rmb_msaa_texture(&ms_under, nil);~;
rmb_resource.m~rmb_texture_upload~if (rmb_msaa_pass())~if (0)
rmb_resource.m~rmb_texture_region~if (!rmb_msaa_pass())~if (1)
rmb_resource.m~rmb_texture_again~[blit copyFromTexture:old toTexture:t];~;
rmb_resource.m~rmb_resources_close~rmb_msaa_close();~;
rmb_encode.m~rmb_pass~(clear_draws == rmb_counts.draws)~1
rmb_encode.m~rmb_end_encoder_keep~rmb_msaa_ended();~;
rmb_encode.m~rmb_draw_alias~setDepthBias:RMB_GLOW_DEPTH_BIAS~setDepthBias:-RMB_GLOW_DEPTH_BIAS
EOT
	fi
fi
[ "$msaa_mut" = "$msaa_rows" ] || bad "the multisampling tests refused $msaa_mut of their $msaa_rows mutants"
seg 21.65 "; multisampling ${msaa:-host test}, $msaa_gpu, $msaa_mut mutants refused"

# metal_rate_start is read once, in RI_Init (TASK161): the cvar's value is used nowhere else in
# rm_main.c, so a per-frame read, which a mid-run set would move, cannot come back. Scratch mutants:
# a read in RI_EndFrame, and one at close.
rate_main=src/client/refresh/metal/rm_main.c
rate_reads() { # <file>: how many lines of <file> read the cvar's value
	grep -c 'metal_rate_start->value' "$1"
}
if [ "$(rate_reads "$rate_main")" != 1 ] || ! grep -q 'rm_rate_start = metal_rate_start->value;' "$rate_main"; then
	bad "$rate_main reads metal_rate_start->value other than once, in RI_Init"
fi
rate_mutants=0
if [ "$mskip" != 1 ]; then
for rate_mut in 's/rm_rate_start);/metal_rate_start->value);/' 's/&rm_rate, rm_rate_start,/\&rm_rate, metal_rate_start->value,/'; do
	sed "$rate_mut" "$rate_main" > "${tmp:?}/rm_main_rate.c"
	if [ "$(rate_reads "${tmp:?}/rm_main_rate.c")" = 1 ]; then
		bad "the rate-start check passes a mutant ($rate_mut)"
	else
		rate_mutants=$((rate_mutants + 1))
	fi
done
fi
seg 22 "; metal_rate_start read once, $rate_mutants mutants refused"

# (h) FIX119: one internal header for ref_metal's backend files. A function one rmb_*.m file
# defines and another calls is declared once, in header/rmb_internal.h, and the file that
# defines it includes that header; a hand-written prototype in a .m file (copies drift: the
# five rmb_watch ones, and a rmb_frame_ring_take that lost its __strong) is refused. protos
# <file>: prints "file:line: text" for each non-static file-scope function prototype in the
# file's code (comments and literals stripped): a statement ending in ";" at brace depth 0
# whose text, after dropping __attribute__((...)) and any trailing identifier words after the
# last ")" (NS_RETURNS_RETAINED, __dead2, several in a row, a blank or a line break before the
# ";"), has the shape name(...) with no "=" before its first "(". It catches a prototype over
# several lines, one with extern, one with an attribute or a trailing macro, one whose parameter
# list holds an #if 0 (the statement goes on across it), one returning a pointer to a function,
# (*name(args))(args), also with qualifiers before the name ((* _Nullable name(...)),
# (*const name(...))), and a parenthesised name, (name)(...). It skips preprocessor lines,
# Objective-C @ lines and + / - method lines, anything between #if 0 and its #else, #elif or
# #endif (nested #if counted), a statement starting with static, typedef, _Static_assert or
# static_assert, a function pointer or block variable ((*fp)(int), (^blk)(int),
# (* _Nonnull fpvar)(int), (* const fp2)(int)), and a definition (it ends in a brace, not in
# ";"). An #if 0 that never closes is reported as "unterminated #if 0", so the check fails closed.
protos() {
	strip "$1" | awk -v f="$1" '
	function flush(   s, p, q) {
		s = stmt; stmt = ""
		if (s == "") return
		while (match(s, /__attribute__[ \t]*\(\(([^()]|\([^()]*\))*\)\)/)) s = substr(s, 1, RSTART - 1) " " substr(s, RSTART + RLENGTH)
		sub(/^[ \t]+/, "", s); gsub(/[ \t]+/, " ", s)
		if (s ~ /^(static|typedef|_Static_assert|static_assert)[ (]/ || s ~ /^[-+@]/) return
		sub(/ +$/, "", s)
		sub(/\) *[A-Za-z_][A-Za-z0-9_]*( +[A-Za-z_][A-Za-z0-9_]*)*$/, ")", s)
		p = index(s, "(")
		if (p == 0) return
		q = substr(s, 1, p - 1)
		if (q ~ /=/) return
		r = substr(s, p)
		fpr = (r ~ /^\( ?[*^][ *^A-Za-z_0-9]*[A-Za-z_0-9] ?\(/)
		if (!fpr && r ~ /^\( ?[*^]/) return
		par = (r ~ /^\( ?[A-Za-z_][A-Za-z0-9_]* ?\) ?\(/ && q ~ /[A-Za-z_0-9>*] ?$/)
		if (fpr && q ~ /^ *$/) return
		if (!fpr && !par && q !~ /[A-Za-z_0-9] ?$/) return
		if (s !~ /\) ?$/) return
		print f ":" first ": " s
	}
	{
		line = $0
		if (cont) { cont = (line ~ /\\[ \t\r]*$/); next }
		if (line ~ /^[ \t]*#/) {
			cont = (line ~ /\\[ \t\r]*$/)
			if (skip == 0 && line ~ /^[ \t]*#[ \t]*if[ \t]+0[ \t]*$/) { skip = 1; nest = 1; skipline = NR }
			else if (skip) {
				if (line ~ /^[ \t]*#[ \t]*if/) nest++
				else if (line ~ /^[ \t]*#[ \t]*endif/) { if (--nest == 0) skip = 0 }
				else if (nest == 1 && line ~ /^[ \t]*#[ \t]*(else|elif)/) skip = 0
			}
			next
		}
		if (skip) next
		if (depth == 0 && line ~ /^[ \t]*@[A-Za-z]/) { stmt = ""; next }
		n = length(line)
		for (i = 1; i <= n; i++) {
			c = substr(line, i, 1)
			if (c == "{") { depth++; continue }
			if (c == "}") { if (depth > 0) depth--; if (depth == 0) stmt = ""; continue }
			if (depth > 0) continue
			if (c == ";") { flush(); continue }
			if (stmt == "" && c ~ /[ \t]/) continue
			if (stmt == "") first = NR
			stmt = stmt c
		}
		if (stmt != "") stmt = stmt " "
	}
	END { if (skip) print f ":" skipline ": unterminated #if 0 (the rest of the file is not checked)" }'
}
proto_mutants=0
mkdir -p "${tmp:?}/pm"
printf '%s\n' 'static void s(void);' 'static void t(int a,' '	int b);' 'void f(void)' '{' '	int x = g(1);' '	h(2);' '}' 'typedef void (*cb)(int);' 'int v = g(3);' '_Static_assert(sizeof(int) == 4, "x");' 'extern int e;' '#define M(a) \' '	void m(a);' '// void c(void);' > "${tmp:?}/pm/ok.m"
if [ -n "$(protos "${tmp:?}/pm/ok.m")" ]; then
	protos "${tmp:?}/pm/ok.m"
	bad "the prototype check flags a static prototype, a definition, a typedef, a macro or a comment"
fi
if [ "$mskip" != 1 ]; then
for proto_mut in 'void f(void);' 'extern void f(void);' 'id<MTLDevice> f(int a,' '__attribute__((unused)) void f(void);' 'void *f(size_t n, __strong id<MTLBuffer> *buf);' 'void f(void) NS_RETURNS_RETAINED;' 'void *(*getf(void))(int);' 'id<MTLBuffer> (f)(void);' 'void (* _Nullable getf(void))(int);' 'void (^ _Nonnull getb(void))(int);' 'int (*const getf(void))(int);' 'void f(void) __dead2;' 'void f(void) NS_A NS_b;' 'void f(void) NS_A ;'; do
	case $proto_mut in *,) printf '%s\n' "$proto_mut" '	int b);' > "${tmp:?}/pm/mut.m";; *) printf '%s\n' "$proto_mut" > "${tmp:?}/pm/mut.m";; esac
	if [ -z "$(protos "${tmp:?}/pm/mut.m")" ]; then
		bad "the prototype check passes a mutant ($proto_mut)"
	else
		proto_mutants=$((proto_mutants + 1))
	fi
done
fi
proto_multi() { # <name> <line>...: a mutant over several lines, which the check must refuse
	[ "$mskip" != 1 ] || return 0
	proto_name=$1; shift
	printf '%s\n' "$@" > "${tmp:?}/pm/mut.m"
	if [ -z "$(protos "${tmp:?}/pm/mut.m")" ]; then
		bad "the prototype check passes a mutant ($proto_name)"
	else
		proto_mutants=$((proto_mutants + 1))
	fi
}
proto_multi 'an #if 0 inside a parameter list' 'void f(int a,' '#if 0' 'int b,' '#endif' 'int c);'
proto_multi 'an #if 0 / #else inside a parameter list' 'void f(int a,' '#if 0' 'int b,' '#else' 'int d,' '#endif' 'int c);'
proto_multi 'a macro with the ; on the next line' 'void f(void) NS_x' ';'
proto_multi 'an #if 0 never closed' 'void ok(void) {}' '#if 0' 'void dead(void);'
proto_ok=0
for proto_fix in 'void (*fp)(int);' 'void (^blk)(int);' '(* _Nonnull fpvar)(int);' 'void (* const fp2)(int);' 'static_assert(sizeof(int) == 4, "x");'; do
	printf '%s\n' "$proto_fix" > "${tmp:?}/pm/fix.m"
	if [ -n "$(protos "${tmp:?}/pm/fix.m")" ]; then
		bad "the prototype check flags a function pointer, a block variable or a static_assert ($proto_fix)"
	else
		proto_ok=$((proto_ok + 1))
	fi
done
printf '%s\n' '#if 0' 'void dead(void);' '#if defined(X)' 'void nested(void);' '#endif' 'void dead2(void);' '#endif' > "${tmp:?}/pm/fix.m"
if [ -n "$(protos "${tmp:?}/pm/fix.m")" ]; then
	bad "the prototype check flags a prototype inside #if 0 (a nested #if included)"
else
	proto_ok=$((proto_ok + 1))
fi
printf '%s\n' '#if 0' 'void dead(void);' '#else' 'void live(void);' '#endif' > "${tmp:?}/pm/fix.m"
if [ -z "$(protos "${tmp:?}/pm/fix.m")" ]; then
	bad "the prototype check skips a prototype in the #else of an #if 0"
else
	proto_ok=$((proto_ok + 1))
fi
for pf in "$rm_dir"/*.m; do
	pout=$(protos "$pf")
	if [ -n "$pout" ]; then
		printf '%s\n' "$pout"
		bad "$pf declares a function by hand: put it in $rm_dir/header/rmb_internal.h"
	fi
done
seg 23 "; no hand prototype in a .m file, $proto_mutants mutants refused, $proto_ok shapes passed"

# (i) TASK179: rm_main.c and rmb_gbuf.m reach the ray-traced effects only through the effect table's walks
# (rm_rtfx.c). fx_vocab <table>: the effects' prefixes, from the identifiers the table's rows name in FX(...),
# each cut after its second underscore (RM_RTS_Init: RM_RTS_, rmb_rtw_fx_mark: rmb_rtw_), with the pure
# part's rm_ form of each (RM_RTSun_: rm_rtsun_): a row added for a new effect adds its prefixes. fx_named
# <file> <vocabulary>: "file:line: name" for each identifier of the file's code (comments and literals
# stripped) that starts with one of them.
fx_vocab() {
	strip "$1" | grep -oE 'FX\([A-Za-z_][A-Za-z0-9_]*\)' | sed -E 's/^FX\(//; s/\)$//' |
		sed -nE 's/^([A-Za-z]+_[A-Za-z]+_).*/\1/p' |
		awk '{ print; p = $0; sub(/^[A-Za-z]+_/, "", p); print "rm_" tolower(p) }' | sort -u
}
fx_named() {
	strip "$1" | awk -v f="$1" '
		NR == FNR { pre[++n] = $0; next }
		{
			line = $0
			while (match(line, /[A-Za-z_][A-Za-z0-9_]*/)) {
				id = substr(line, RSTART, RLENGTH); line = substr(line, RSTART + RLENGTH)
				for (i = 1; i <= n; i++) if (index(id, pre[i]) == 1) { print f ":" FNR ": " id; break }
			}
		}' "$2" -
}
fx_mutants=0
fx_vocab "$rm_dir/rm_rtfx.c" > "${tmp:?}/fx.vocab"
if ! grep -qx 'RM_RTS_' "${tmp:?}/fx.vocab" || ! grep -qx 'rmb_rtw_' "${tmp:?}/fx.vocab"; then
	cat "${tmp:?}/fx.vocab"
	bad "the effect vocabulary of $rm_dir/rm_rtfx.c lacks RM_RTS_ or rmb_rtw_: its rows are not FX(...) entries"
else
	for fxf in rm_main.c rmb_gbuf.m; do
		fout=$(fx_named "$rm_dir/$fxf" "${tmp:?}/fx.vocab")
		if [ -n "$fout" ]; then
			printf '%s\n' "$fout"
			bad "$rm_dir/$fxf names a ray-traced effect outside the effect table: walk it with rm_rtfx_* (rm_rtfx.c)"
		fi
	done
	# Mutants: an effect called directly from rm_main.c, and from rmb_gbuf.m, must be named; one named in a
	# comment only must not; a new row's effect (RM_RTGI_) called from rm_main.c must be named through the
	# vocabulary of the table that has the row
	mkdir "${tmp:?}/fxc"
	if [ "$mskip" != 1 ]; then
	for fxm in main gbuf comment newrow; do
		cp "$rm_dir/rm_main.c" "$rm_dir/rmb_gbuf.m" "$rm_dir/rm_rtfx.c" "${tmp:?}/fxc/"
		want=""
		case $fxm in
			main) awk '{ print } /^[ \t]*rm_rtfx_frame\(fd, RM_RT_SceneReady\(\)\);/ { print "\tRM_RTW_Frame(fd, RM_RT_SceneReady());" }' \
				"$rm_dir/rm_main.c" > "${tmp:?}/fxc/rm_main.c"; want=RM_RTW_Frame ;;
			gbuf) awk '{ print } /^[ \t]*rm_rtfx_post\(&io\);/ { print "\t\trmb_rtw_blend(io.enc, t_material);" }' \
				"$rm_dir/rmb_gbuf.m" > "${tmp:?}/fxc/rmb_gbuf.m"; want=rmb_rtw_blend ;;
			comment) awk '{ print } /^[ \t]*rm_rtfx_frame\(fd, RM_RT_SceneReady\(\)\);/ { print "\t/* RM_RTW_Frame(fd, 0); */" }' \
				"$rm_dir/rm_main.c" > "${tmp:?}/fxc/rm_main.c" ;;
			newrow) awk '{ print } /^static const rm_rtfx_t rm_rtfx\[/ { print "\t[RM_RTFX_COUNT - 1] = { \"gi\", \"r_rt_gi\", FX(RM_RTGI_Init) }," }' \
				"$rm_dir/rm_rtfx.c" > "${tmp:?}/fxc/rm_rtfx.c"
				awk '{ print } /^[ \t]*rm_rtfx_frame\(fd, RM_RT_SceneReady\(\)\);/ { print "\tRM_RTGI_Frame(fd, RM_RT_SceneReady());" }' \
				"$rm_dir/rm_main.c" > "${tmp:?}/fxc/rm_main.c"; want=RM_RTGI_Frame ;;
		esac
		fx_vocab "${tmp:?}/fxc/rm_rtfx.c" > "${tmp:?}/fxc.vocab"
		got=$( { fx_named "${tmp:?}/fxc/rm_main.c" "${tmp:?}/fxc.vocab"; fx_named "${tmp:?}/fxc/rmb_gbuf.m" "${tmp:?}/fxc.vocab"; } |
			sed 's/.*: //' | tr '\n' ' ' | sed 's/ $//')
		if cmp -s "$rm_dir/rm_main.c" "${tmp:?}/fxc/rm_main.c" && cmp -s "$rm_dir/rmb_gbuf.m" "${tmp:?}/fxc/rmb_gbuf.m"; then
			bad "the effect-call mutant ($fxm) changed nothing"
		elif [ "$got" != "$want" ]; then
			bad "the effect-call check names \"$got\", not \"$want\", for a mutant ($fxm)"
		else
			fx_mutants=$((fx_mutants + 1))
		fi
	done
	fi
fi
seg 13 ", $fx_mutants call mutants refused"

# (j) TASK199: the HDR tone map runs once per pixel per frame because the menu's RDF_NOWORLDMODEL view starts
# with R_ClearNoWorld, an opaque quad over r_view.vp, the rectangle R_HdrToneMap maps (R_SetupGL and
# R_HdrToneMap build theirs with rm_view_rect from the same refdef fields). The host test cannot see rm_main.c,
# so the order is held here, by source: hdr_body <file> <function> prints the function's body (comments and
# literals stripped, up to the "}" in column 0); hdr_order <file> prints one line per rule the file breaks.
hdr_body() {
	strip "$1" | awk -v fn="$2" '
		!b && !p && $0 ~ "^" fn "\\(" { p = 1 }
		p && /;/ { p = 0; next }
		p && /^{/ { b = 1; p = 0; next }
		b && /^}/ { exit }
		b { print }'
}
hdr_fields() {
	hdr_body "$1" "$2" | tr '\n' ' ' | sed -n 's/.*rm_view_rect(\([^;]*\));.*/\1/p' |
		grep -oE '(r_newrefdef\.|fd->)[a-z_]+' | sed -E 's/^(r_newrefdef\.|fd->)//' | tr '\n' ' ' | sed 's/ $//'
}
# hdr_args <file> <function>: the whole argument list of the function's rm_view_rect call, blanks and the
# refdef prefix removed, without its last argument (the rectangle it fills); "N calls" when it is not one call
hdr_args() {
	calls=$(hdr_body "$1" "$2" | tr -d ' \t\n' | grep -oE 'rm_view_rect\([^;]*\);')
	nc=$(printf '%s\n' "$calls" | grep -c rm_view_rect)
	if [ "$nc" != 1 ]; then
		echo "$nc calls"
		return 0
	fi
	printf '%s\n' "$calls" | sed -E 's/^rm_view_rect\((.*)\);$/\1/; s/(r_newrefdef\.|fd->)//g; s/,&[A-Za-z_.]*$//'
}
# hdr_flat <file> <function>: the function's body with every blank removed
hdr_flat() {
	hdr_body "$1" "$2" | tr -d ' \t\n'
}
hdr_order() { # <rm_main.c> <rm_sdl.c>
	first=$(hdr_body "$1" R_RenderViewDraw | grep -v '^[[:space:]]*$' | sed -n '1p' | awk '{ gsub(/^[ \t]+|[ \t]+$/, ""); print }')
	[ "$first" = "R_ClearNoWorld();" ] || echo "R_RenderViewDraw does not start with R_ClearNoWorld(); (its first statement is \"$first\")"
	hdr_body "$1" R_ClearNoWorld | tr '\n' ' ' | grep -qE 'rmb_draw_color\([^;]*&r_view\.vp[^;]*;' ||
		echo "R_ClearNoWorld does not draw over &r_view.vp"
	cnw=$(hdr_flat "$1" R_ClearNoWorld)
	printf '%s\n' "$cnw" | grep -qF 'if(!(r_newrefdef.rdflags&RDF_NOWORLDMODEL)){return;}' ||
		echo "R_ClearNoWorld does not begin with the !(r_newrefdef.rdflags & RDF_NOWORLDMODEL) guard that returns"
	[ "$(printf '%s\n' "$cnw" | grep -o 'return' | wc -l | tr -d ' ')" = 1 ] ||
		echo "R_ClearNoWorld returns anywhere but in its RDF_NOWORLDMODEL guard, so its draw may not run"
	for hf in R_SetupGL R_HdrToneMap; do
		got=$(hdr_fields "$1" "$hf")
		[ "$got" = "x y width height rdflags" ] || echo "$hf builds its rectangle from \"$got\", not \"x y width height rdflags\", of one refdef"
	done
	sga=$(hdr_args "$1" R_SetupGL)
	hga=$(hdr_args "$1" R_HdrToneMap)
	[ "$sga" = "$hga" ] || echo "R_HdrToneMap's rm_view_rect arguments (\"$hga\") differ from R_SetupGL's (\"$sga\")"
	hdr_flat "$1" R_HdrToneMap | grep -qF 'rmb_tonemap_pass((int)vp.x,(int)vp.y,(int)vp.w,(int)vp.h);' ||
		echo "R_HdrToneMap's tone-map pass is not over the (int)vp.x, vp.y, vp.w, vp.h of its rm_view_rect"
	hdr_flat "$2" RI_ShutdownContext | grep -qF 'RM_HdrProbeCancel();rmb_detach();' ||
		echo "RI_ShutdownContext does not call RM_HdrProbeCancel(); before rmb_detach();"
	hdr_flat "$1" RM_HdrProbeCancel | grep -qF 'rm_hdr_probe_cancel(&rm_hdr_probe_wait)' ||
		echo "RM_HdrProbeCancel does not call rm_hdr_probe_cancel(&rm_hdr_probe_wait)"
	return 0
}
hdr_mutants=0
hout=$(hdr_order "$rm_dir/rm_main.c" "$rm_dir/rm_sdl.c")
if [ -n "$hout" ]; then
	printf '%s\n' "$hout"
	bad "$rm_dir/rm_main.c or rm_sdl.c breaks the single tone-map order or the probe cancel (docs/plans/hdr-output.md, HD3)"
fi
if [ "$mskip" != 1 ]; then
for hm in noclear othervp fieldsw fieldss tmfull thtw retclear guardinv nocancel nobody; do
	cp "$rm_dir/rm_main.c" "${tmp:?}/hdr-mutant.c"
	cp "$rm_dir/rm_sdl.c" "${tmp:?}/hdr-mutant-sdl.c"
	case $hm in
		noclear) awk '/^R_RenderViewDraw\(/ { b = 1 } b && !d && /^[ \t]*R_ClearNoWorld\(\);/ { d = 1; next } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="does not start with R_ClearNoWorld" ;;
		othervp) awk '/^R_ClearNoWorld\(/ { b = 1 } /^}/ { b = 0 } b { sub(/&r_view\.vp/, "\\&r_view.proj") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="R_ClearNoWorld does not draw over" ;;
		fieldsw) awk '/^R_HdrToneMap\(/ { b = 1 } /^}/ { b = 0 } b { sub(/fd->height/, "fd->width") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="R_HdrToneMap builds its rectangle" ;;
		fieldss) awk '/^R_SetupGL\(/ { b = 1 } /^}/ { b = 0 } b { sub(/r_newrefdef\.y,/, "r_newrefdef.x,") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="R_SetupGL builds its rectangle" ;;
		tmfull) awk '/^R_HdrToneMap\(/ { b = 1 } /^}/ { b = 0 } b { sub(/rmb_tonemap_pass\(.*\);/, "rmb_tonemap_pass(0, 0, tw, th);") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="tone-map pass is not over" ;;
		thtw) awk '/^R_HdrToneMap\(/ { b = 1 } /^}/ { b = 0 } b { sub(/th, &vp/, "tw, \\&vp") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="rm_view_rect arguments" ;;
		retclear) awk '/^R_ClearNoWorld\(/ { b = 1 } /^}/ { b = 0 } b && /rmb_draw_color/ && !d { d = 1; print "\treturn;" } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="returns anywhere but in its RDF_NOWORLDMODEL guard" ;;
		guardinv) awk '/^R_ClearNoWorld\(/ { b = 1 } /^}/ { b = 0 } b { sub(/!\(r_newrefdef/, "(r_newrefdef") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="does not begin with the !(r_newrefdef.rdflags" ;;
		nocancel) awk '/^RI_ShutdownContext\(/ { b = 1 } /^}/ { b = 0 } b && /^[ \t]*RM_HdrProbeCancel\(\);/ { next } { print }' \
			"$rm_dir/rm_sdl.c" > "${tmp:?}/hdr-mutant-sdl.c"; want="RI_ShutdownContext does not call RM_HdrProbeCancel" ;;
		nobody) awk '/^RM_HdrProbeCancel\(/ { b = 1 } /^}/ { b = 0 } b { sub(/rm_hdr_probe_cancel\(&rm_hdr_probe_wait\)/, "0") } { print }' \
			"$rm_dir/rm_main.c" > "${tmp:?}/hdr-mutant.c"; want="RM_HdrProbeCancel does not call rm_hdr_probe_cancel" ;;
	esac
	mout=$(hdr_order "${tmp:?}/hdr-mutant.c" "${tmp:?}/hdr-mutant-sdl.c")
	if cmp -s "$rm_dir/rm_main.c" "${tmp:?}/hdr-mutant.c" && cmp -s "$rm_dir/rm_sdl.c" "${tmp:?}/hdr-mutant-sdl.c"; then
		bad "the tone-map order mutant ($hm) changed nothing"
	elif ! printf '%s\n' "$mout" | grep -qF "$want"; then
		bad "the tone-map order check does not refuse the mutant ($hm): \"$mout\""
	else
		hdr_mutants=$((hdr_mutants + 1))
		[ -z "${HDR_MUTANT_SHOW:-}" ] || printf 'mutant %s: %s\n' "$hm" "$mout"
	fi
done
fi
seg 14 ", tone-map order and probe cancel held, $hdr_mutants order mutants refused"

# FIX421: the four places that put the view and the 2D layer of TASK352 where they go. The host tests hold the
# pure functions, and a dropped call would show only in a picture, so the calls are held here by source, as
# hdr_order's are: ext_order <dir> prints one line per call that is gone or out of its place.
ext_order() { # <directory of rm_main.c, rm_mesh.c and rm_draw.c>
	hdr_flat "$1/rm_main.c" R_RenderViewSetup | grep -qE 'R_SetFrustum\([^;]*\);R_SetupGL\(\);R_ExtendFrustum\(\);$' ||
		echo "R_RenderViewSetup does not end with R_ExtendFrustum(); after R_SetFrustum and R_SetupGL"
	hdr_flat "$1/rm_mesh.c" R_DrawAliasModel |
		grep -qE 'rm_weapon_projection\(wproj,[^;]*\);rm_proj_extend\(wproj,[^;]*,&view->ext\);RM_GB_JitterProj\(wproj,' ||
		echo "R_DrawAliasModel does not go the weapon's projection on by view->ext before the jitter"
	hdr_flat "$1/rm_draw.c" RDraw_FadeScreen |
		grep -qE 'rmb_2d_place_set\(NULL\);rmb_draw_2d\([^;]*\);rmb_2d_place_set\(&rm_place\);$' ||
		echo "RDraw_FadeScreen does not draw over the whole frame and set viddef's place back"
	hdr_flat "$1/rm_main.c" RI_BeginFrame |
		grep -qE 'rm_frame_layout\([^;]*,&l\);rm_place=l\.place;rmb_present_inset_set\(&l\.present\);rmb_2d_place_set\(&l\.place\);\}rmb_frame_begin\(' ||
		echo "RI_BeginFrame does not set viddef's place from rm_frame_layout before the frame begins"
	return 0
}
ext_mutants=0
eout=$(ext_order "$rm_dir")
if [ -n "$eout" ]; then
	printf '%s\n' "$eout"
	bad "ref_metal no longer puts the view or the 2D layer where the runbook of TASK352 says"
fi
if [ "$mskip" != 1 ]; then
for em in frustum weapon fadeset fadeback begin; do
	mkdir -p "${tmp:?}/extm"
	cp "$rm_dir/rm_main.c" "$rm_dir/rm_mesh.c" "$rm_dir/rm_draw.c" "${tmp:?}/extm/"
	case $em in
		frustum) ef=rm_main.c ee='/^	R_ExtendFrustum();$/d'; want="R_RenderViewSetup does not" ;;
		weapon) ef=rm_mesh.c ee='/^		rm_proj_extend(wproj,/d'; want="R_DrawAliasModel does not" ;;
		fadeset) ef=rm_draw.c ee='/^	rmb_2d_place_set(NULL);$/d'; want="RDraw_FadeScreen does not" ;;
		fadeback) ef=rm_draw.c ee='/^	rmb_2d_place_set(&rm_place);$/d'; want="RDraw_FadeScreen does not" ;;
		begin) ef=rm_main.c ee='/^		rmb_2d_place_set(&l\.place);$/d'; want="RI_BeginFrame does not" ;;
	esac
	sed "$ee" "$rm_dir/$ef" > "${tmp:?}/extm/$ef"
	mout=$(ext_order "${tmp:?}/extm")
	if cmp -s "$rm_dir/$ef" "${tmp:?}/extm/$ef"; then
		bad "the view and 2D place mutant ($em) changed nothing"
	elif [ "$(printf '%s\n' "$mout" | wc -l | tr -d ' ')" != 1 ] || ! printf '%s\n' "$mout" | grep -qF "$want"; then
		bad "the view and 2D place check does not refuse the mutant ($em) by its own line: \"$mout\""
	else
		ext_mutants=$((ext_mutants + 1))
	fi
done
fi

# FIX421: the frame, the touch controls and the record of the screen use one safe rectangle (rm_safe_window), and
# iPhone and iPad look at it every frame. The host tests call the pure rule, so which rectangle a reader takes is
# held here by source: safe_order <src> prints one line per reader or call that is gone or out of its place.
safe_order() { # <src, or a directory with the same four files in it>
	sof=$(grep -rlF 'SDL_GetWindowSafeArea(' "$1" | sed "s|^$1/||" | sort | tr '\n' ' ')
	[ "$sof" = "client/refresh/metal/common/rm_safe_window.h " ] ||
		echo "SDL_GetWindowSafeArea( is not in rm_safe_window.h alone, but in: $sof"
	for so in client/refresh/metal/rm_sdl.c:RI_GetSafeInsets client/input/sdl3.c:IN_TouchSync client/vid/glimp_sdl3.c:MeasureScreen \
		client/vid/glimp_sdl3.c:GLimp_TopInset; do
		hdr_flat "$1/${so%%:*}" "${so#*:}" | grep -qE '(&&rm_safe_window\(window|if\(!rm_safe_window\(win),&r\)' ||
			echo "${so#*:} does not take the window's rectangle from rm_safe_window"
	done
	# what follows the event loop, whose closing brace is the first one a tab in
	hdr_body "$1/client/input/sdl3.c" IN_Update |
		awk '/^\twhile \(SDL_PollEvent\(/ { w = 1 } w == 2 { print } w == 1 && /^\t}$/ { w = 2 }' | tr -d ' \t\n' |
		grep -qF 'if(IN_InputOpen()){GLimp_ScreenEvent();}' ||
		echo "IN_Update does not call GLimp_ScreenEvent behind IN_InputOpen after its event loop"
	return 0
}
safe_mutants=0
sout=$(safe_order src)
if [ -n "$sout" ]; then
	printf '%s\n' "$sout"
	bad "the readers of the safe area no longer agree as the runbook of FIX421 says"
fi
if [ "$mskip" != 1 ]; then
for sm in direct insets touch measure camera nocall nogate inloop; do
	for so in client/refresh/metal/common/rm_safe_window.h client/refresh/metal/rm_sdl.c client/input/sdl3.c client/vid/glimp_sdl3.c; do
		mkdir -p "${tmp:?}/safem/${so%/*}"
		cp "src/$so" "${tmp:?}/safem/$so"
	done
	case $sm in
		direct) sf=client/vid/glimp_sdl3.c se='/^LogScreenAs(/,/^}/s/rm_safe_window(/SDL_GetWindowSafeArea(/'; want="SDL_GetWindowSafeArea( is not" ;;
		insets) sf=client/refresh/metal/rm_sdl.c se='/^RI_GetSafeInsets(/,/^}/s/rm_safe_window(/SDL_GetWindowRect(/'; want="RI_GetSafeInsets does not" ;;
		touch) sf=client/input/sdl3.c se='/^IN_TouchSync(/,/^}/s/rm_safe_window(/SDL_GetWindowRect(/'; want="IN_TouchSync does not" ;;
		measure) sf=client/vid/glimp_sdl3.c se='/^MeasureScreen(/,/^}/s/rm_safe_window(/SDL_GetWindowRect(/'; want="MeasureScreen does not" ;;
		camera) sf=client/vid/glimp_sdl3.c se='/^GLimp_TopInset(/,/^}/s/rm_safe_window(/SDL_GetWindowRect(/'; want="GLimp_TopInset does not" ;;
		nocall) sf=client/input/sdl3.c se='/^		GLimp_ScreenEvent();$/d'; want="IN_Update does not" ;;
		nogate) sf=client/input/sdl3.c se='/^	if (IN_InputOpen())$/s/IN_InputOpen()/true/'; want="IN_Update does not" ;;
		inloop) sf=client/input/sdl3.c se=''; want="IN_Update does not" ;;
	esac
	if [ "$sm" = inloop ]; then
		awk '/^\t\tGLimp_ScreenEvent\(\);$/ { next } { print }
			/^\twhile \(SDL_PollEvent\(/ { getline; print; print "\t\tif (IN_InputOpen())\n\t\t{\n\t\t\tGLimp_ScreenEvent();\n\t\t}" }' \
			"src/$sf" > "${tmp:?}/safem/$sf"
	else
		sed "$se" "src/$sf" > "${tmp:?}/safem/$sf"
	fi
	mout=$(safe_order "${tmp:?}/safem")
	if cmp -s "src/$sf" "${tmp:?}/safem/$sf"; then
		bad "the safe-area reader mutant ($sm) changed nothing"
	elif [ "$(printf '%s\n' "$mout" | wc -l | tr -d ' ')" != 1 ] || ! printf '%s\n' "$mout" | grep -qF "$want"; then
		bad "the safe-area reader check does not refuse the mutant ($sm) by its own line: \"$mout\""
	else
		safe_mutants=$((safe_mutants + 1))
	fi
done
fi
seg 14.1 ", the view's and the 2D layer's 4 places held, $ext_mutants call mutants refused, one reader of the safe area held, $safe_mutants reader mutants refused"

# RT-primary's temporal accumulation (TASK190 slice 1, PM8): tests/metal/rm_rtptemporal_test.c holds
# common/mtl_rtp_math.h's rule (the blend of each channel with its own history, the reset, off, depth
# and material rejects, a history that is not a light, the count's saturation, NaN in and in the
# history, the pass-through of every pixel that is not a traced world pixel); then the same test
# against mutants of the header, each of which must compile and fail it: the reset ignored, the count
# frozen, green blended with red's history, the bad history kept, a non-world pixel not passed through.
rtp=""
rtp_tree() { # <dir>: a copy of the test and the headers, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal/common" "$1/tests/metal"
	cp "$rm_dir/common/mtl_rtp_math.h" "$rm_dir/common/mtl_rtt_math.h" "$rm_dir/common/mtl_shader_math.h" \
		"$rm_dir/common/mtl_gbuf_math.h" "$1/src/client/refresh/metal/common/"
	cp tests/metal/rm_gbuf_edges.h tests/metal/rm_rtptemporal_test.c "$1/tests/metal/"
}
rtp_build() { # <tree>: 0 when the tree's test builds
	# shellcheck disable=SC2086 # flags is a word list
	$cc $flags -o "$1/t" "$1/tests/metal/rm_rtptemporal_test.c" -lm > "${tmp:?}/cc.out" 2>&1
}
rtp_run() { # <tree>: 0 when the tree's test builds and passes
	rtp_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
rtp_tree "${tmp:?}/rtp"
if ! rtp_run "${tmp:?}/rtp"; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rtptemporal_test.c fails on the real files"
else
	rtp=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtptemporal_test: //')
	case $rtp in *", 0 failed") ;; *) bad "tests/metal/rm_rtptemporal_test.c printed no result line"; rtp="";; esac
fi
rtp_mutants=0
rtp_h=$rm_dir/common/mtl_rtp_math.h
if [ "$mskip" != 1 ]; then
for m in reset count mix bad pass; do
	rtp_tree "${tmp:?}/rtpm"
	h=${tmp:?}/rtpm/src/client/refresh/metal/common/mtl_rtp_math.h
	case $m in
		reset) sed 's/mtl_rtt_reject(reset, ok,/mtl_rtt_reject(reset \& 0u, ok,/' ;;
		count) sed 's/p\.hist\.a = mtl_rtt_count(rej, h\.a);/p.hist.a = h.a;/' ;;
		mix) sed 's/mtl_rtp_clamp(cur\.g, lim), h\.g,/mtl_rtp_clamp(cur.g, lim), h.r,/' ;;
		bad) sed 's/r |= MTL_RTP_REJ_BAD;/r |= 0u;/' ;;
		pass) sed 's/		p\.out = cur;/		p.out = h;/' ;;
	esac < "$rtp_h" > "$h"
	if cmp -s "$rtp_h" "$h"; then
		bad "the RT-primary temporal mutant ($m) changed nothing"
	elif ! rtp_build "${tmp:?}/rtpm"; then
		cat "${tmp:?}/cc.out"
		bad "the RT-primary temporal mutant ($m) does not compile, so it tests nothing"
	elif rtp_run "${tmp:?}/rtpm"; then
		bad "tests/metal/rm_rtptemporal_test.c passes the RT-primary temporal mutant ($m)"
	else
		rtp_mutants=$((rtp_mutants + 1))
	fi
done
fi
[ "$mskip" = 1 ] || [ "$rtp_mutants" = 5 ] || bad "the RT-primary temporal test refused $rtp_mutants of its 5 header mutants"
# The bit pattern under Metal (TASK191 slice 2, FIX212): the guards of the history and the colour index of a
# model's light read a float's bits through a macro, which is as_type under Metal and a union in C. The host
# tests run the guards whole, but in the C branch, so the Metal branch is pinned as text: as_type, not a
# conversion, which compiles too. No math mode makes up for a wrong one. A mutant of each header.
bits_ok() { # <header> <macro>: 0 when the macro is as_type, and is that under Metal
	[ "$(grep -cxF "#define $2(f) as_type<uint>(f)" "$1")" = 1 ] &&
		awk -v d="#define $2(f)" '/^#ifdef __METAL_VERSION__$/ { m = 1; next } m && index($0, d) == 1 { print; exit }' "$1" |
		grep -qF 'as_type<uint>(f)'
}
bits_mut=0
for m in mtl_rtt_math.h:MTL_RTT_BITS mtl_rtm_math.h:MTL_RTM_BITS; do
	if ! bits_ok "$rm_dir/common/${m%:*}" "${m#*:}"; then
		bad "common/${m%:*}: ${m#*:} under Metal is not the float's bit pattern (as_type<uint>)"
	elif [ "$mskip" != 1 ]; then
		sed "s/^#define ${m#*:}(f) as_type<uint>(f)\$/#define ${m#*:}(f) ((uint)(f))/" "$rm_dir/common/${m%:*}" > "${tmp:?}/bits.h"
		if cmp -s "$rm_dir/common/${m%:*}" "${tmp:?}/bits.h" || bits_ok "${tmp:?}/bits.h" "${m#*:}"; then
			bad "the pin of ${m#*:} passes its mutant (a conversion in place of as_type)"
		else
			bits_mut=$((bits_mut + 1))
		fi
	fi
done
# The kernel, rm_rtptemporal.metal, pinned as text: the reprojection with the motion vector as the
# G-buffer wrote it (mutants: its sign flipped, no motion read), the view's reset and the material
# reaching the rule (mutants: the reset not passed, a material compared with itself), no lightmap
# read (mutant: lm read into the output), and the kernel writing only the light, the history and its
# key, each once (mutants: a fourth output written, the history not written). Where the Metal
# compiler is there, the kernel and every mutant must compile with it (a mutant it refuses tests
# nothing). The back end takes the view into the history only where it dispatches (rtt_place, as RT7's
# back ends), the effect row reads the accumulated light where there is one, and the scene steps the
# shared reset state with r_rt_temporal as the user set it.
rtp_metal=""
if [ "$(uname -s)" = Darwin ] && command -v xcrun >/dev/null 2>&1 && xcrun -f metal >/dev/null 2>&1; then
	rtp_metal=1
fi
rtp_compile() { # <file.metal>: 0 when it compiles as the Makefile compiles rm_rtptemporal.metal
	xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "$1" -o "${tmp:?}/rtp.air" > "${tmp:?}/metal.out" 2>&1
}
rtp_body() { # <file>: rm_rtp_temporal's code, comments and literals blanked, whitespace squeezed
	strip "$1" | awk '/^rm_rtp_temporal\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' | tr -s ' \t' '  '
}
rtp_pin() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		motion) rtp_body "$1" | grep -qF 'const float2 mv = motion.read(px).xy;' &&
			rtp_body "$1" | grep -qF 'mtl_rtt_reproject(px.x, px.y, mv.x, mv.y, w, hh)' ;;
		reset) rtp_body "$1" | grep -qF 'rej = mtl_rtp_reject(t.reset, r.ok, dist, hd, t.move, m, hm, hv, lim);' ;;
		nolm) ! strip "$1" | grep -qwE 'lm|lightmap' ;;
		writes)
			# exactly three writes, one of each output, and no other texture it can write
			[ "$(strip "$1" | grep -oE '[A-Za-z_][A-Za-z0-9_]*\.write\(' | sort | tr -d '\n')" = \
				'hist_out.write(key_out.write(light_out.write(' ] &&
				! strip "$1" | grep -E 'access::(read_)?write>' | grep -vqE ' (light_out|hist_out|key_out) \[\[texture' ;;
	esac
}
rtp_kpins=0 rtp_kmut=0
rtp_k=$rm_dir/rm_rtptemporal.metal
if [ -n "$rtp_metal" ] && ! rtp_compile "$rtp_k"; then
	cat "${tmp:?}/metal.out"
	bad "rm_rtptemporal.metal does not compile"
fi
for p in motion reset nolm writes; do
	if ! rtp_pin "$rtp_k" "$p"; then
		bad "rm_rtptemporal.metal does not hold the accumulation's $p pin"
		continue
	fi
	rtp_kpins=$((rtp_kpins + 1))
	case $p in
		motion) kms="sign nomotion" ;;
		reset) kms="noreset samemat" ;;
		nolm) kms="lmread" ;;
		*) kms="extra nohist" ;;
	esac
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			sign) sed 's/mtl_rtt_reproject(px\.x, px\.y, mv\.x, mv\.y,/mtl_rtt_reproject(px.x, px.y, -mv.x, mv.y,/' ;;
			nomotion) sed 's/const float2 mv = motion\.read(px)\.xy;/const float2 mv = float2(0.0f);/' ;;
			noreset) sed 's/rej = mtl_rtp_reject(t\.reset,/rej = mtl_rtp_reject(0u,/' ;;
			samemat) sed 's/t\.move, m, hm, hv, lim);/t.move, m, m, hv, lim);/' ;;
			lmread) awk '/texture\(9\)/ { print; print "\t\ttexture2d<float, access::read> lm [[texture(10)]],"; next }
				/light_out\.write\(/ { sub(/p\.out\.a\)/, "p.out.a) + lm.read(px)") } { print }' ;;
			extra) awk '/texture\(9\)/ { print; print "\t\ttexture2d<float, access::write> vis_out [[texture(10)]],"; next }
				/key_out\.write\(/ { print; print "\t\tvis_out.write(float4(1.0f), px);"; next } { print }' ;;
			nohist) sed '/hist_out\.write(/d' ;;
		esac < "$rtp_k" > "${tmp:?}/rtp-kernel.metal"
		if cmp -s "$rtp_k" "${tmp:?}/rtp-kernel.metal"; then
			bad "the RT-primary temporal kernel mutant ($m) changed nothing"
		elif rtp_pin "${tmp:?}/rtp-kernel.metal" "$p"; then
			bad "the accumulation's $p pin passes its mutant ($m)"
		else
			mtl_later "$rtp_metal" "the RT-primary temporal kernel mutant ($m) does not compile, so it tests nothing" rtp_compile "${tmp:?}/rtp-kernel.metal"
		fi
	done
	fi
done
mtl_wait
rtp_kmut=$((rtp_kmut + ml_ok))
[ "$rtp_kpins" = 4 ] && { [ "$mskip" = 1 ] || [ "$rtp_kmut" = 7 ]; } ||
	bad "rm_rtptemporal.metal holds $rtp_kpins of its 4 pins and refuses $rtp_kmut of its 7 mutants"
# the back end, the effect row and the scene
if [ "$(grep -cF "$rtt_take" "$rm_dir/rmb_rtdir.m")" != 1 ] || ! rtt_place "$rm_dir/rmb_rtdir.m" rmb_rtdir_accumulate; then
	bad "rmb_rtdir.m: rmb_rtdir_accumulate does not take the view through $rtt_take after every early return and before its dispatch"
fi
if ! awk '/^rmb_rtdir_fx_trace\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$rm_dir/rmb_rtdir.m" |
	grep -qF 'id<MTLTexture> acc = rmb_rtdir_accumulate(io->depth, io->normal, io->material, dl);' ||
	! awk '/^rmb_rtdir_fx_trace\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$rm_dir/rmb_rtdir.m" |
	grep -qF 'io->light = acc ? acc : dl;'; then
	bad "rmb_rtdir.m: rmb_rtdir_fx_trace does not read the accumulated light after the trace"
fi
if [ "$(grep -cF 'rmb_rtdir_temporal(RM_RTT_ViewFor(view), (unsigned long)w, (unsigned long)h);' "$rm_dir/rm_rtdirscene.c")" != 1 ] ||
	! grep -qF 'src/client/refresh/metal/rm_rtptemporal.air' Makefile; then
	bad "the RT-primary accumulation is not stepped by rm_rtdirscene.c or not linked into ref_metal.metallib"
fi
seg 7.7 "; RT-primary temporal ${rtp:-host test}, $rtp_mutants rule mutants, the bit pattern under Metal in 2 headers with $bits_mut mutants refused, $rtp_kpins kernel pins with $rtp_kmut kernel mutants refused${rtp_metal:+ and compiled}"

# RT-primary's light on rastered alias models (TASK191 slice 2): rm_rtmodel.metal pinned as text, each
# pin with its mutants, each of which must compile with the Metal compiler where it is there and be refused.
# The file includes rm_rtdir.metal for its helpers with exactly its two entry points renamed (rename-extra:
# a third #define); the kernel lights material-2 pixels with a normal only (model-writes-world: world
# pixels; no-normal-traced: the normal's test dropped); the light attachment gives the tag alone
# (model-from-base: its colour added to the light); no lightmap (model-reads-lm); no fit sum
# (model-fit-leak); the traced light in place of the shadedot (shadedot-back: a shadedot-like factor); the
# tag decoded at material 2 only (tag-no-material). Slice 3: a weapon pixel's point is its own view's at the
# depth hack's depth, the world's unprojection called once, for the other models (weapon-world-view: the
# view's inverse; weapon-depth-raw: the stored depth read as the clip depth; weapon-world-point: the trace
# shades every model at the world's unprojection), pulled back before the first wall, a model no wall
# (no-pullback: the hit distance not used; wall-models: a model read as a wall), a ray that meets no wall
# past the weapon's distance, finite (miss-len: the distance itself, which fast math may put an ulp short). The back end binds the view with no own-light table
# (model-own-ray: nself left as the trace's) and exactly its seven textures (bind-extra), each mutant
# compiled where the compiler is there; slice 4's five more for rm_rtm_temporal, behind the accumulation
# alone (segment 7.96 pins them).
rtk_metal=""
if [ "$(uname -s)" = Darwin ] && command -v xcrun >/dev/null 2>&1 && xcrun -f metal >/dev/null 2>&1; then
	rtk_metal=1
fi
rtk_compile() { # <file.metal>: 0 when it compiles as the Makefile compiles rm_rtmodel.metal
	xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "$1" -o "${tmp:?}/rtk.air" > "${tmp:?}/metal.out" 2>&1
}
rtk_body() { # <file>: rm_rtm_trace's code, comments and literals blanked, whitespace squeezed
	strip "$1" | awk '/^rm_rtm_trace\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' | tr -s ' \t' '  '
}
rtk_pin() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		rename) [ "$(grep -cE '^[[:space:]]*#[[:space:]]*define' "$1")" = 2 ] &&
			grep -qxF '#define rm_rtdir_trace rm_rtm_unused_trace' "$1" &&
			grep -qxF '#define rm_fragment_rtdir_show rm_rtm_unused_show' "$1" && grep -qxF '#include "rm_rtdir.metal"' "$1" ;;
		gate) rtk_body "$1" | grep -qF 'if (inside && (m == MTL_GB_MAT_ALIAS))' &&
			rtk_body "$1" | grep -qF 'model = (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a)) ? 1u : 0u;' &&
			[ "$(strip "$1" | grep -oE '[A-Za-z_][A-Za-z0-9_]*\.write\(' | sort | tr -d '\n')" = 'light_out.write(vis_out.write(' ] &&
			[ "$(rtk_body "$1" | awk '/^ if \(model\)$/ { b = 1 } b && /^ }$/ { b = 0 } b' | grep -cE '(light_out|vis_out)\.write\(')" = 2 ] ;;
		base) [ "$(strip "$1" | grep -oF 'gbl.' | wc -l | tr -d ' ')" = 1 ] &&
			rtk_body "$1" | grep -qF 'const uint f = rm_rtm_px_flags(m, gbl.read(px));' ;;
		nolm) ! strip "$1" | grep -qwE 'lm|lightmap|lms' ;;
		fit) ! strip "$1" | grep -qE 'RM_RTDIR_C_|rm_rtdir_fit_|rm_rtdir_add64' ;;
		dot) [ "$(strip "$1" | grep -oF 'mtl_rtm_color(' | wc -l | tr -d ' ')" = 1 ] &&
			strip "$1" | grep -qF 'mtl_rtm_color(mtl_rtm_v3(l.r, l.g, l.b), MTL_RTM_DOT_TRACED, f, p.glow, p.overbright);' ;;
		tagmat) strip "$1" | grep -qF 'return (m == MTL_GB_MAT_ALIAS) ? mtl_rtm_tag_flags(t) : 0u;' ;;
		weapon) rtk_body "$1" | grep -qF 'const float3 pt = rm_rtm_point(v, p, px, d, f, ias, inst, tmat, ntris);' &&
			[ "$(strip "$1" | grep -oF 'rm_rtdir_position(' | wc -l | tr -d ' ')" = 1 ] &&
			strip "$1" | grep -qF 'const float4 h = p.winv * float4(cx, cy, mtl_rtm_weapon_ndc(d), 1.0f);' ;;
		pullback) strip "$1" | grep -qF 'const float t = rm_rtm_wall_t(v.eye.xyz, w, ias, inst, tmat, ntris);' &&
			strip "$1" | grep -qF 'mtl_rtm_v3(w.x, w.y, w.z), t);' &&
			strip "$1" | grep -qF 'if (mtl_rtm_wall(m, (b == 0xffffffffu) ? 1 : 0))' &&
			strip "$1" | grep -qF 'const float none = 2.0f * len + 1.0f;' &&
			[ "$(strip "$1" | grep -cxF '			return none;')" = 2 ] && [ "$(strip "$1" | grep -cxF '	return none;')" = 1 ] &&
			[ "$(strip "$1" | grep -cxF '		return len;')" = 1 ] ;;
	esac
}
rtk_kpins=0 rtk_kmut=0
rtk_k=$rm_dir/rm_rtmodel.metal
if [ -n "$rtk_metal" ] && ! rtk_compile "$rtk_k"; then
	cat "${tmp:?}/metal.out"
	bad "rm_rtmodel.metal does not compile"
fi
for p in rename gate base nolm fit dot tagmat weapon pullback; do
	if ! rtk_pin "$rtk_k" "$p"; then
		bad "rm_rtmodel.metal does not hold the model pass's $p pin"
		continue
	fi
	rtk_kpins=$((rtk_kpins + 1))
	case $p in
		rename) kms="rename-extra" ;;
		gate) kms="model-writes-world no-normal-traced" ;;
		base) kms="model-from-base" ;;
		nolm) kms="model-reads-lm" ;;
		fit) kms="model-fit-leak" ;;
		dot) kms="shadedot-back" ;;
		tagmat) kms="tag-no-material" ;;
		weapon) kms="weapon-world-view weapon-depth-raw weapon-world-point" ;;
		*) kms="no-pullback wall-models miss-len" ;;
	esac
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			rename-extra) awk '{ print } /^#define rm_fragment_rtdir_show / { print "#define rm_rtdir_own rm_rtm_own" }' ;;
			model-writes-world) sed 's/if (inside && (m == MTL_GB_MAT_ALIAS))/if (inside \&\& (m == MTL_GB_MAT_WORLD))/' ;;
			no-normal-traced) sed 's/model = (mtl_rtp_below1(d) \&\& mtl_rtp_above_half(nn\.a)) ? 1u : 0u;/model = mtl_rtp_below1(d) ? 1u : 0u;/' ;;
			model-from-base) sed 's/light_out.write(rm_rtm_out(l.rgb, f, p, tabs), px);/light_out.write(rm_rtm_out(l.rgb + gbl.read(px).rgb, f, p, tabs), px);/' ;;
			model-reads-lm) awk '/texture\(3\)\]\],$/ { print; print "\t\ttexture2d<float, access::read> lm [[texture(4)]],"; next }
				/light_out\.write\(rm_rtm_out\(/ { sub(/l\.rgb,/, "l.rgb + lm.read(px).rgb,") } { print }' ;;
			model-fit-leak) awk '{ print } /counts\[RM_RTM_C_OPEN\], c_o,/ { print "\t\t\tatomic_fetch_add_explicit(&counts[RM_RTDIR_C_FIT_N], c_m, memory_order_relaxed);" }' ;;
			shadedot-back) sed 's/MTL_RTM_DOT_TRACED, f, p.glow/max(l.r, 0.5f), f, p.glow/' ;;
			tag-no-material) sed 's/return (m == MTL_GB_MAT_ALIAS) ? mtl_rtm_tag_flags(t) : 0u;/return mtl_rtm_tag_flags(t);/' ;;
			weapon-world-view) sed 's/const float4 h = p.winv \* float4(/const float4 h = v.inv * float4(/' ;;
			weapon-depth-raw) sed 's/float4(cx, cy, mtl_rtm_weapon_ndc(d), 1.0f)/float4(cx, cy, d * 2.0f - 1.0f, 1.0f)/' ;;
			weapon-world-point) sed 's/const float3 pt = rm_rtm_point(v, p, px, d, f, ias, inst, tmat, ntris);/const float3 pt = rm_rtdir_position(v, px, d);/' ;;
			no-pullback) sed 's/mtl_rtm_v3(w.x, w.y, w.z), t);/mtl_rtm_v3(w.x, w.y, w.z), INFINITY);/' ;;
			wall-models) sed 's/if (mtl_rtm_wall(m, (b == 0xffffffffu) ? 1 : 0))/if (mtl_rtm_wall(m, 0))/' ;;
			miss-len) sed 's/^			return none;$/			return len;/' ;;
		esac < "$rtk_k" > "${tmp:?}/rtk-kernel.metal"
		if cmp -s "$rtk_k" "${tmp:?}/rtk-kernel.metal"; then
			bad "the model pass's kernel mutant ($m) changed nothing"
		elif rtk_pin "${tmp:?}/rtk-kernel.metal" "$p"; then
			bad "the model pass's $p pin passes its mutant ($m)"
		else
			mtl_later "$rtk_metal" "the model pass's kernel mutant ($m) does not compile, so it tests nothing" rtk_compile "${tmp:?}/rtk-kernel.metal"
		fi
	done
	fi
done
mtl_wait
rtk_kmut=$((rtk_kmut + ml_ok))
[ "$rtk_kpins" = 9 ] && { [ "$mskip" = 1 ] || [ "$rtk_kmut" = 14 ]; } ||
	bad "rm_rtmodel.metal holds $rtk_kpins of its 9 pins and refuses $rtk_kmut of its 14 mutants"
# the back end: the view bound with no own-light table (model-own-ray), and exactly the kernel's seven textures
rtk_bpins=0 rtk_bmut=0
rtk_b=$rm_dir/rmb_rtmodel.m
rtk_bind() { # <file> <pin>: 0 when the file (rmb_rtmodel.m) holds the pin
	case $2 in
		own) awk '/^\t\tmv\.nself = 0u;$/ { s = NR } /^\t\t\[ce setBytes:&mv length:sizeof\(mv\) atIndex:0\];$/ { b = NR; c++ }
			END { exit !(s && b && (s < b) && (c == 1)) }' "$1" ;;
		bind) [ "$(grep -c 'setTexture' "$1")" = 12 ] &&
			grep -qxF '		[ce setTexture:depth atIndex:0];' "$1" && grep -qxF '		[ce setTexture:normal atIndex:1];' "$1" &&
			grep -qxF '		[ce setTexture:material atIndex:2];' "$1" && grep -qxF '		[ce setTexture:gbl atIndex:3];' "$1" &&
			grep -qxF '		[ce setTexture:f.vis atIndex:5];' "$1" && grep -qxF '		[ce setTexture:light atIndex:6];' "$1" &&
			grep -qxF '		[ce setTexture:f.atlas atIndex:7];' "$1" &&
			[ "$(awk '/^\t\tif \(acc\)$/ { b = 1 } b && /^\t\t}$/ { b = 0 } b' "$1" | grep -c 'setTexture')" = 5 ] ;;
	esac
}
for p in own bind; do
	if ! rtk_bind "$rtk_b" "$p"; then
		bad "rmb_rtmodel.m does not hold the model pass's $p pin"
		continue
	fi
	rtk_bpins=$((rtk_bpins + 1))
	case $p in
		own) sed '/^		mv\.nself = 0u;$/d' ;;
		*) awk '{ print } /^\t\t\[ce setTexture:gbl atIndex:3\];$/ { print "\t\t[ce setTexture:gbl atIndex:4];" }' ;;
	esac < "$rtk_b" > "${tmp:?}/rtk-back.m"
	if cmp -s "$rtk_b" "${tmp:?}/rtk-back.m"; then
		bad "the model pass's back-end mutant ($p) changed nothing"
	elif [ -n "$rtk_metal" ] && ! $cc -fsyntax-only -fobjc-arc -I"$rm_dir" -Ithird_party/SDL3/include '-DYQ2OSTYPE="Darwin"' \
		'-DYQ2ARCH="arm64"' "${tmp:?}/rtk-back.m" > "${tmp:?}/cc.out" 2>&1; then
		cat "${tmp:?}/cc.out"
		bad "the model pass's back-end mutant ($p) does not compile, so it tests nothing"
	elif rtk_bind "${tmp:?}/rtk-back.m" "$p"; then
		bad "the model pass's back-end $p pin passes its mutant"
	else
		rtk_bmut=$((rtk_bmut + 1))
	fi
done
[ "$rtk_bpins" = 2 ] && { [ "$mskip" = 1 ] || [ "$rtk_bmut" = 2 ]; } ||
	bad "rmb_rtmodel.m holds $rtk_bpins of its 2 pins and refuses $rtk_bmut of its 2 mutants"
# the wiring: the kernel linked into ref_metal.metallib, the back end and the scene built
if ! grep -qF 'src/client/refresh/metal/rm_rtmodel.air' Makefile || ! grep -qF 'src/client/refresh/metal/rmb_rtmodel.o' Makefile ||
	! grep -qF 'src/client/refresh/metal/rm_rtmodelscene.o' Makefile || ! grep -qF 'src/client/refresh/metal/rm_rtmodel.o' Makefile; then
	bad "the model pass is not linked into ref_metal.metallib or ref_metal"
fi
# slice 3's review: the scene's wiring, which no recorded frame of the default tells apart (r_rt_gunshadow
# defaults to 0): the view weapon left out of the ray-traced scene while the models are traced
# (rm_rtscene.c's rm_rtm_gunshadow; its mutant is main's form, r_rt_gunshadow alone), and the models wanted
# traced by what this frame's passes will decide (rm_rtmodelscene.c's rm_rtm_wants with the model pass's
# refusal and RM_RTDir_Will; its mutant: the direct light only wanted, RM_RTDir_Wanted)
rtk_wpins=0 rtk_wmut=0
rtk_wire() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		gun) [ "$(grep -cE '^[[:space:]]*gun = ' "$1")" = 1 ] &&
			grep -qxF '	gun = rm_rtm_gunshadow(RM_Effect(r_rt_gunshadow) != 0, RM_RTModel_Wants(fd));' "$1" ;;
		wants) awk '/^RM_RTModel_Wants\(const refdef_t \*fd\)$/ { b = 1 } b && /^}/ { b = 0 } b' "$1" | tr -d '\n\t' |
			grep -qF 'return rm_rtm_wants(rtm_device, rtm_refused, r_rt_direct_models ? RM_Effect(r_rt_direct_models) : 0.0f,RM_RTDir_Will(fd));' ;;
	esac
}
for p in gun wants; do
	case $p in
		gun) rtk_s=$rm_dir/rm_rtscene.c ;;
		*) rtk_s=$rm_dir/rm_rtmodelscene.c ;;
	esac
	if ! rtk_wire "$rtk_s" "$p"; then
		bad "${rtk_s##*/} does not hold the model pass's $p wiring pin"
		continue
	fi
	rtk_wpins=$((rtk_wpins + 1))
	case $p in
		gun) sed 's/^	gun = rm_rtm_gunshadow(RM_Effect(r_rt_gunshadow) != 0, RM_RTModel_Wants(fd));$/	gun = RM_Effect(r_rt_gunshadow) != 0;/' ;;
		*) sed 's/^		RM_RTDir_Will(fd));$/		RM_RTDir_Wanted());/' ;;
	esac < "$rtk_s" > "${tmp:?}/rtk-scene.c"
	if cmp -s "$rtk_s" "${tmp:?}/rtk-scene.c"; then
		bad "the model pass's wiring mutant ($p) changed nothing"
	elif rtk_wire "${tmp:?}/rtk-scene.c" "$p"; then
		bad "the model pass's $p wiring pin passes its mutant"
	else
		rtk_wmut=$((rtk_wmut + 1))
	fi
done
[ "$rtk_wpins" = 2 ] && { [ "$mskip" = 1 ] || [ "$rtk_wmut" = 2 ]; } ||
	bad "the scene holds $rtk_wpins of the model pass's 2 wiring pins and refuses $rtk_wmut of their 2 mutants"
seg 7.95 "; model pass $rtk_kpins kernel pins with $rtk_kmut kernel mutants${rtk_metal:+ compiled and} refused, $rtk_bpins back-end pins with $rtk_bmut mutants refused, $rtk_wpins wiring pins with $rtk_wmut mutants refused"

# The model pixels' accumulation under RT-primary (TASK191 slice 4): tests/metal/rm_rtmtemporal_test.c holds
# common/mtl_rtmt_math.h (the model pass's pixels and never a world one, the key that keeps model and world
# history apart and the weapon's apart from every other model's, TASK190's blend with an opaque alpha, and the
# model colour of the blend keeping the glow pulse and the minlight floor); then the same test against mutants
# of the header, each of which must compile and fail it: the key without the flags (key-flags), the flags not
# above the G-buffer's ids (key-low), a world pixel taken as a model one (model-world), the history's count
# kept as the alpha (alpha-kept), the pixel passed through unblended (pass).
rmt=""
rmt_tree() { # <dir>: a copy of the test and the headers, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal/common" "$1/tests/metal"
	cp "$rm_dir/common/mtl_rtmt_math.h" "$rm_dir/common/mtl_rtp_math.h" "$rm_dir/common/mtl_rtt_math.h" \
		"$rm_dir/common/mtl_rtm_math.h" "$rm_dir/common/mtl_shader_math.h" "$rm_dir/common/mtl_gbuf_math.h" \
		"$1/src/client/refresh/metal/common/"
	cp tests/metal/rm_gbuf_edges.h tests/metal/rm_rtmtemporal_test.c "$1/tests/metal/"
}
rmt_build() { # <tree>: 0 when the tree's test builds
	# shellcheck disable=SC2086 # flags is a word list
	$cc $flags -o "$1/t" "$1/tests/metal/rm_rtmtemporal_test.c" -lm > "${tmp:?}/cc.out" 2>&1
}
rmt_run() { # <tree>: 0 when the tree's test builds and passes
	rmt_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
rmt_tree "${tmp:?}/rmt"
if ! rmt_run "${tmp:?}/rmt"; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rtmtemporal_test.c fails on the real files"
else
	rmt=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtmtemporal_test: //')
	case $rmt in *", 0 failed") ;; *) bad "tests/metal/rm_rtmtemporal_test.c printed no result line"; rmt="";; esac
fi
rmt_mutants=0
rmt_h=$rm_dir/common/mtl_rtmt_math.h
if [ "$mskip" != 1 ]; then
for m in key-flags key-low model-world alpha-kept pass; do
	rmt_tree "${tmp:?}/rmtm"
	h=${tmp:?}/rmtm/src/client/refresh/metal/common/mtl_rtmt_math.h
	case $m in
		key-flags) sed 's/return MTL_GB_MAT_ALIAS + ((f & MTL_RTM_FLAGS) << MTL_RTMT_KEY_SHIFT);/return MTL_GB_MAT_ALIAS + ((f \& 0u) << MTL_RTMT_KEY_SHIFT);/' ;;
		key-low) sed 's/^#define MTL_RTMT_KEY_SHIFT 8$/#define MTL_RTMT_KEY_SHIFT 0/' ;;
		model-world) sed 's/return (mat == MTL_GB_MAT_ALIAS) && mtl_rtp_below1(depth)/return (mat != MTL_GB_MAT_NONE) \&\& mtl_rtp_below1(depth)/' ;;
		alpha-kept) sed 's/	cur\.a = 1\.0f;/	cur.a = h.a;/' ;;
		pass) sed 's/return mtl_rtp_pixel(1, rej,/return mtl_rtp_pixel(0, rej,/' ;;
	esac < "$rmt_h" > "$h"
	if cmp -s "$rmt_h" "$h"; then
		bad "the model accumulation mutant ($m) changed nothing"
	elif ! rmt_build "${tmp:?}/rmtm"; then
		cat "${tmp:?}/cc.out"
		bad "the model accumulation mutant ($m) does not compile, so it tests nothing"
	elif rmt_run "${tmp:?}/rmtm"; then
		bad "tests/metal/rm_rtmtemporal_test.c passes the model accumulation mutant ($m)"
	elif ! grep -q '^FAIL ' "${tmp:?}/out"; then
		bad "the model accumulation mutant ($m) failed without a FAIL line"
	else
		rmt_mutants=$((rmt_mutants + 1))
	fi
done
fi
[ "$mskip" = 1 ] || [ "$rmt_mutants" = 5 ] || bad "the model accumulation test refused $rmt_mutants of its 5 header mutants"
# The kernel, rm_rtmtemporal.metal, pinned as text, each pin with its mutants, each of which must compile with
# the Metal compiler where it is there and be refused: it includes rm_rtmodel.metal with exactly its three
# entry points renamed (rename-extra: a fourth #define); its light is rm_rtm_trace's, line for line, at the
# weapon's own point (own-point: the world's unprojection for every model); it writes the light, the
# visibility, the history and the key of model pixels only, each once (writes-world: world pixels;
# hist-everywhere: the history written for every pixel); the key is the model's, at the shading point's
# distance (key-material: the bare material compared; dist-world: the distance of the world's unprojection);
# the history is read where the motion vector says (no-motion) after the view's reset (no-reset); the
# resolve's light is the model colour of the blend and the history the blended light (color-unblended: the
# colour of this frame's sample; hist-raw: this frame's sample kept); no lightmap (reads-lm). The back end
# runs it only on a view whose light the world's accumulation wrote (acc-any-light: any view), binds its five
# textures and the temporal view only then (bind-always), and the direct pass hands over the history it read
# and the one it wrote, after its swap (hist-swapped: the two exchanged).
rmt_body() { # <file>: rm_rtm_temporal's code, comments and literals blanked, whitespace squeezed
	strip "$1" | awk '/^rm_rtm_temporal\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' | tr -s ' \t' '  '
}
rmt_lines='const uint f = rm_rtm_px_flags(m, gbl.read(px));
const float3 pt = rm_rtm_point(v, p, px, d, f, ias, inst, tmat, ntris);
const float3 n = normalize(nn.xyz * 2.0f - 1.0f);
const float3 raw = rm_rtdir_direct(v, pt, n, styles, ias, inst, tmat, ntris, lights, grid, dl, self, t);
const float3 open = rm_rtdir_open(v, px, pt, n, ias, inst, tmat, ntris, tile, t);
const float3 bounce = rm_rtdir_bounce(v, px, pt, n, ias, inst, tmat, ntris, tile, atlas, verts, idx, g, brec, t);
const float4 l = rm_rtdir_out_open(rm_rtdir_out(raw, v.exposure, v.sun.w), open + bounce, v.show, v.sun.w);'
rmt_pin() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		rename) [ "$(grep -cE '^[[:space:]]*#[[:space:]]*define' "$1")" = 3 ] &&
			grep -qxF '#define rm_rtm_unused_trace rm_rtmt_unused_trace' "$1" &&
			grep -qxF '#define rm_rtm_unused_show rm_rtmt_unused_show' "$1" &&
			grep -qxF '#define rm_rtm_trace rm_rtmt_unused_model' "$1" && grep -qxF '#include "rm_rtmodel.metal"' "$1" ;;
		same) printf '%s\n' "$rmt_lines" | while IFS= read -r line; do
				rmt_body "$1" | grep -qF " $line" && rtk_body "$rtk_k" | grep -qF " $line" || exit 1
			done ;;
		gate) rmt_body "$1" | grep -qF 'if (inside && (m == MTL_GB_MAT_ALIAS))' &&
			rmt_body "$1" | grep -qF 'model = mtl_rtmt_model(m, d, nn.a) ? 1u : 0u;' &&
			[ "$(strip "$1" | grep -oE '[A-Za-z_][A-Za-z0-9_]*\.write\(' | sort | tr -d '\n')" = 'hist_out.write(key_out.write(light_out.write(vis_out.write(' ] &&
			[ "$(rmt_body "$1" | awk '/^ if \(model\)$/ { b = 1 } b && /^ }$/ { b = 0 } b' | grep -cE '(light_out|vis_out|hist_out|key_out)\.write\(')" = 4 ] ;;
		key) rmt_body "$1" | grep -qF 'const uint k = mtl_rtmt_key(f);' &&
			rmt_body "$1" | grep -qF 'const float dist = distance(pt, v.eye.xyz);' &&
			rmt_body "$1" | grep -qF 'tv.move, k, hk.y, hv, v.sun.w);' &&
			rmt_body "$1" | grep -qF 'key_out.write(uint4(as_type<uint>(dist), k, 0u, 0u), px);' ;;
		motion) rmt_body "$1" | grep -qF 'const float2 mv = motion.read(px).xy;' &&
			rmt_body "$1" | grep -qF 'mtl_rtt_reproject(px.x, px.y, mv.x, mv.y, w, hh);' &&
			rmt_body "$1" | grep -qF 'const uint rej = mtl_rtp_reject(tv.reset, r.ok, dist, as_type<float>(hk.x),' ;;
		blend) rmt_body "$1" | grep -qF 'const mtl_rtp_px_t q = mtl_rtmt_pixel(rej, mtl_rtm_v3(l.r, l.g, l.b), hv, tv.alpha, v.sun.w);' &&
			rmt_body "$1" | grep -qF 'light_out.write(rm_rtm_out(float3(q.out.r, q.out.g, q.out.b), f, p, tabs), px);' &&
			rmt_body "$1" | grep -qF 'hist_out.write(float4(q.hist.r, q.hist.g, q.hist.b, q.hist.a), px);' &&
			[ "$(strip "$1" | grep -oF 'rm_rtm_out(' | wc -l | tr -d ' ')" = 1 ] ;;
		nolm) ! strip "$1" | grep -qwE 'lm|lightmap|lms' ;;
	esac
}
rmt_kpins=0 rmt_kmut=0
rmt_k=$rm_dir/rm_rtmtemporal.metal
if [ -n "$rtk_metal" ] && ! rtk_compile "$rmt_k"; then
	cat "${tmp:?}/metal.out"
	bad "rm_rtmtemporal.metal does not compile"
fi
for p in rename same gate key motion blend nolm; do
	if ! rmt_pin "$rmt_k" "$p"; then
		bad "rm_rtmtemporal.metal does not hold the model accumulation's $p pin"
		continue
	fi
	rmt_kpins=$((rmt_kpins + 1))
	case $p in
		rename) kms="rename-extra" ;;
		same) kms="own-point" ;;
		gate) kms="writes-world hist-everywhere" ;;
		key) kms="key-material dist-world" ;;
		motion) kms="no-motion no-reset" ;;
		blend) kms="color-unblended hist-raw" ;;
		*) kms="reads-lm" ;;
	esac
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			rename-extra) awk '{ print } /^#define rm_rtm_trace / { print "#define rm_rtm_out rm_rtmt_out" }' ;;
			own-point) sed 's/const float3 pt = rm_rtm_point(v, p, px, d, f, ias, inst, tmat, ntris);/const float3 pt = rm_rtdir_position(v, px, d);/' ;;
			writes-world) sed 's/if (inside && (m == MTL_GB_MAT_ALIAS))/if (inside \&\& (m == MTL_GB_MAT_WORLD))/' ;;
			hist-everywhere) awk '/^	\/\* the frame.s counts, one atomic/ { print "\tif (inside)"; print "\t{"; print "\t\thist_out.write(float4(0.0f), px);"; print "\t}"; print "" } { print }' ;;
			key-material) sed 's/tv\.move, k, hk\.y, hv, /tv.move, m, hk.y, hv, /' ;;
			dist-world) sed 's/const float dist = distance(pt, v\.eye\.xyz);/const float dist = distance(rm_rtdir_position(v, px, d), v.eye.xyz);/' ;;
			no-motion) sed 's/mtl_rtt_reproject(px\.x, px\.y, mv\.x, mv\.y, w, hh);/mtl_rtt_reproject(px.x, px.y, 0.0f * mv.x, 0.0f * mv.y, w, hh);/' ;;
			no-reset) sed 's/mtl_rtp_reject(tv\.reset, r\.ok,/mtl_rtp_reject(0u * tv.reset, r.ok,/' ;;
			color-unblended) sed 's/light_out\.write(rm_rtm_out(float3(q\.out\.r, q\.out\.g, q\.out\.b), f, p, tabs), px);/light_out.write(rm_rtm_out(l.rgb, f, p, tabs), px);/' ;;
			hist-raw) sed 's/hist_out\.write(float4(q\.hist\.r, q\.hist\.g, q\.hist\.b, q\.hist\.a), px);/hist_out.write(float4(l.r, l.g, l.b, q.hist.a), px);/' ;;
			reads-lm) awk '/texture\(12\)\]\],$/ { print; print "\t\ttexture2d<float, access::read> lm [[texture(4)]],"; next }
				/^		light_out\.write\(rm_rtm_out\(/ { sub(/q\.out\.r,/, "q.out.r + lm.read(px).r,") } { print }' ;;
		esac < "$rmt_k" > "${tmp:?}/rmt-kernel.metal"
		if cmp -s "$rmt_k" "${tmp:?}/rmt-kernel.metal"; then
			bad "the model accumulation's kernel mutant ($m) changed nothing"
		elif rmt_pin "${tmp:?}/rmt-kernel.metal" "$p"; then
			bad "the model accumulation's $p pin passes its mutant ($m)"
		else
			mtl_later "$rtk_metal" "the model accumulation's kernel mutant ($m) does not compile, so it tests nothing" rtk_compile "${tmp:?}/rmt-kernel.metal"
		fi
	done
	fi
done
mtl_wait
rmt_kmut=$((rmt_kmut + ml_ok))
[ "$rmt_kpins" = 7 ] && { [ "$mskip" = 1 ] || [ "$rmt_kmut" = 11 ]; } ||
	bad "rm_rtmtemporal.metal holds $rmt_kpins of its 7 pins and refuses $rmt_kmut of its 11 mutants"
# the back ends: rmb_rtmodel.m runs rm_rtm_temporal on the accumulated light alone and binds its inputs only
# then; rmb_rtdir.m hands over the history read (1 - hist_cur after the swap) and the one written (hist_cur)
rmt_bpins=0 rmt_bmut=0
rmt_back() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		accpipe) grep -qxF '		[ce setComputePipelineState:(acc ? rtm_tpipe : rtm_pipe)];' "$1" &&
			grep -qF 'acc = rtm_tpipe && f.acc && (light == f.acc) && f.hist_in && f.key_in && f.hist_out && f.key_out && mvt &&' "$1" &&
			[ "$(grep -cE '^[[:space:]]+acc = ' "$1")" = 1 ] ;;
		accbind) awk '/^\t\tif \(acc\)$/ { b = 1; n++ } b && /setTexture|setBytes:&f\.tview/ { c++ } b && /^\t\t}$/ { b = 0 }
			END { exit !((n == 1) && (c == 6)) }' "$1" &&
			[ "$(grep -c 'setBytes:&f.tview length:sizeof(f.tview) atIndex:19' "$1")" = 1 ] ;;
		swap) grep -qxF '		f->hist_in = acc ? t_hist[1 - hist_cur] : nil;' "$1" &&
			grep -qxF '		f->key_in = acc ? t_key[1 - hist_cur] : nil;' "$1" &&
			grep -qxF '		f->hist_out = acc ? t_hist[hist_cur] : nil;' "$1" &&
			grep -qxF '		f->key_out = acc ? t_key[hist_cur] : nil;' "$1" &&
			awk '/^\t\thist_cur = 1 - hist_cur;$/ { h = NR } /^\t\ttbound = tv;$/ { t = NR } END { exit !(h && t && (t == h + 1)) }' "$1" ;;
	esac
}
for p in accpipe accbind swap; do
	case $p in
		swap) rmt_b=$rm_dir/rmb_rtdir.m ;;
		*) rmt_b=$rm_dir/rmb_rtmodel.m ;;
	esac
	if ! rmt_back "$rmt_b" "$p"; then
		bad "${rmt_b##*/} does not hold the model accumulation's $p pin"
		continue
	fi
	rmt_bpins=$((rmt_bpins + 1))
	case $p in
		accpipe) sed 's/acc = rtm_tpipe \&\& f\.acc \&\& (light == f\.acc) \&\& /acc = rtm_tpipe \&\& f.acc \&\& /' ;;
		accbind) sed 's/^		if (acc)$/		if (acc || !acc)/' ;;
		*) sed 's/^		f->hist_in = acc ? t_hist\[1 - hist_cur\] : nil;$/		f->hist_in = acc ? t_hist[hist_cur] : nil;/' ;;
	esac < "$rmt_b" > "${tmp:?}/rmt-back.m"
	if cmp -s "$rmt_b" "${tmp:?}/rmt-back.m"; then
		bad "the model accumulation's back-end mutant ($p) changed nothing"
	elif [ -n "$rtk_metal" ] && ! $cc -fsyntax-only -fobjc-arc -I"$rm_dir" -Ithird_party/SDL3/include '-DYQ2OSTYPE="Darwin"' \
		'-DYQ2ARCH="arm64"' "${tmp:?}/rmt-back.m" > "${tmp:?}/cc.out" 2>&1; then
		cat "${tmp:?}/cc.out"
		bad "the model accumulation's back-end mutant ($p) does not compile, so it tests nothing"
	elif rmt_back "${tmp:?}/rmt-back.m" "$p"; then
		bad "the model accumulation's back-end $p pin passes its mutant"
	else
		rmt_bmut=$((rmt_bmut + 1))
	fi
done
[ "$rmt_bpins" = 3 ] && { [ "$mskip" = 1 ] || [ "$rmt_bmut" = 3 ]; } ||
	bad "the back ends hold $rmt_bpins of the model accumulation's 3 pins and refuse $rmt_bmut of their 3 mutants"
if ! grep -qF 'src/client/refresh/metal/rm_rtmtemporal.air' Makefile ||
	[ "$(grep -cF '@"rm_rtm_temporal"' "$rm_dir/rmb_rtmodel.m")" != 1 ]; then
	bad "the model accumulation is not linked into ref_metal.metallib or its pipeline is not made by rmb_rtmodel.m"
fi
seg 7.96 "; model accumulation ${rmt:-host test}, $rmt_mutants rule mutants, $rmt_kpins kernel pins with $rmt_kmut kernel mutants${rtk_metal:+ compiled and} refused, $rmt_bpins back-end pins with $rmt_bmut mutants refused"

# RT-primary's 5 x 5 filter of its accumulated light (TASK190 slice 2, PM8): tests/metal/rm_rtpdenoise_test.c
# holds common/mtl_rtpd_math.h over RT7's weights (mtl_rtd_math.h): the pixels it writes, a neighbour's
# weight, each channel with its own neighbours, the strength by the count, the trace's alpha, the clamp,
# and an image across a material and a depth edge. Header mutants, each of which must compile and fail it:
# green summed from red, the count ignored, a neighbour without a normal weighed, the history's count
# kept as the alpha, the clamp dropped.
rtpd=""
rtpd_tree() { # <dir>: a copy of the test and the headers, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal/common" "$1/tests/metal"
	cp "$rm_dir/common/mtl_rtpd_math.h" "$rm_dir/common/mtl_rtp_math.h" "$rm_dir/common/mtl_rtd_math.h" \
		"$rm_dir/common/mtl_rtao_math.h" "$rm_dir/common/mtl_rtt_math.h" "$rm_dir/common/mtl_shader_math.h" \
		"$rm_dir/common/mtl_gbuf_math.h" "$1/src/client/refresh/metal/common/"
	cp tests/metal/rm_gbuf_edges.h tests/metal/rm_rtpdenoise_test.c "$1/tests/metal/"
}
rtpd_build() { # <tree>: 0 when the tree's test builds
	# shellcheck disable=SC2086 # flags is a word list
	$cc $flags -o "$1/t" "$1/tests/metal/rm_rtpdenoise_test.c" -lm > "${tmp:?}/cc.out" 2>&1
}
rtpd_run() { # <tree>: 0 when the tree's test builds and passes
	rtpd_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
rtpd_tree "${tmp:?}/rtpd"
if ! rtpd_run "${tmp:?}/rtpd"; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rtpdenoise_test.c fails on the real files"
else
	rtpd=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtpdenoise_test: //')
	case $rtpd in *", 0 failed") ;; *) bad "tests/metal/rm_rtpdenoise_test.c printed no result line"; rtpd="";; esac
fi
rtpd_mutants=0
rtpd_h=$rm_dir/common/mtl_rtpd_math.h
if [ "$mskip" != 1 ]; then
for m in mix count nonormal alpha clamp; do
	rtpd_tree "${tmp:?}/rtpdm"
	h=${tmp:?}/rtpdm/src/client/refresh/metal/common/mtl_rtpd_math.h
	case $m in
		mix) sed 's/a\.g = mtl_rtd_add(a\.g, w, h\.g);/a.g = mtl_rtd_add(a.g, w, h.r);/' ;;
		count) sed 's/return world \&\& mtl_rtd_counted(n);/return world \&\& (n == n);/' ;;
		nonormal) sed 's/if (!mtl_rtp_above_half(nn_a))/if (!mtl_rtp_above_half(nn_a) \&\& 0)/' ;;
		alpha) sed 's/r\.a = a;/r.a = h.a + 0.0f * a;/' ;;
		clamp) sed 's/r\.r = mtl_rtp_clamp(mtl_rtd_result(s\.r, h\.r, h\.a), lim);/r.r = mtl_rtd_result(s.r, h.r, h.a);/' ;;
	esac < "$rtpd_h" > "$h"
	if cmp -s "$rtpd_h" "$h"; then
		bad "the RT-primary filter mutant ($m) changed nothing"
	elif ! rtpd_build "${tmp:?}/rtpdm"; then
		cat "${tmp:?}/cc.out"
		bad "the RT-primary filter mutant ($m) does not compile, so it tests nothing"
	elif rtpd_run "${tmp:?}/rtpdm"; then
		bad "tests/metal/rm_rtpdenoise_test.c passes the RT-primary filter mutant ($m)"
	else
		rtpd_mutants=$((rtpd_mutants + 1))
	fi
done
fi
[ "$mskip" = 1 ] || [ "$rtpd_mutants" = 5 ] || bad "the RT-primary filter test refused $rtpd_mutants of its 5 header mutants"
# The kernel, rm_rtpdenoise.metal, pinned as text: the pixel's and each neighbour's distance and material
# from the history's key, the neighbour's count and normal reaching the weight (mutants: the material
# compared with itself, the count not passed), the history read for the values (mutant: the trace's light
# read in its place), the neighbours bounded on all four sides (mutant: the right and bottom bounds
# dropped), the pixel's history filtered and not the raw trace (mutant: the trace's light in its place),
# and only the light written (mutant: the history written). Where the Metal compiler
# is there, the kernel and every mutant must compile. The back end dispatches it in the accumulation's
# encoder after rm_rtp_temporal, behind a texture barrier and before the histories swap; the Makefile
# compiles and links the unit.
rtpd_body() { # <file>: rm_rtp_denoise's code, comments and literals blanked, whitespace squeezed
	strip "$1" | awk '/^rm_rtp_denoise\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' | tr -s ' \t' '  '
}
rtpd_pin() { # <file> <pin>: 0 when the file holds the pin
	case $2 in
		weight) rtpd_body "$1" | grep -qF 'mtl_rtpd_weight(dx, dy, d, as_type<float>(kn.x), nc, nn, m, kn.y, hn.a, nv.a)' &&
			rtpd_body "$1" | grep -qF 'const uint m = kc.y;' ;;
		hist) rtpd_body "$1" | grep -qF 'acc = mtl_rtpd_add(acc, wt, mtl_rtpd_rgba(hn));' &&
			rtpd_body "$1" | grep -qF 'const float4 hn = hist.read(sp);' ;;
		bounds) rtpd_body "$1" | grep -qF 'if ((sx < 0) || (sy < 0) || (sx >= (int)w) || (sy >= (int)hh))' ;;
		result) rtpd_body "$1" | grep -qF 'mtl_rtpd_result(acc, mtl_rtpd_rgba(hc), light_in.read(px).a, lim)' ;;
		writes) [ "$(strip "$1" | grep -oE '[A-Za-z_][A-Za-z0-9_]*\.write\(' | tr -d '\n')" = 'light_out.write(' ] &&
			! strip "$1" | grep -E 'access::(read_)?write>' | grep -vqE ' light_out \[\[texture' ;;
	esac
}
rtpd_kpins=0 rtpd_kmut=0
rtpd_k=$rm_dir/rm_rtpdenoise.metal
if [ ! -f "$rtpd_k" ]; then
	bad "rm_rtpdenoise.metal is missing"
elif [ -n "$rtp_metal" ] && ! rtp_compile "$rtpd_k"; then
	cat "${tmp:?}/metal.out"
	bad "rm_rtpdenoise.metal does not compile"
fi
for p in weight hist bounds result writes; do
	if [ ! -f "$rtpd_k" ] || ! rtpd_pin "$rtpd_k" "$p"; then
		bad "rm_rtpdenoise.metal does not hold the filter's $p pin"
		continue
	fi
	rtpd_kpins=$((rtpd_kpins + 1))
	case $p in
		weight) kms="samemat nocount" ;;
		hist) kms="trace" ;;
		bounds) kms="halfbound" ;;
		result) kms="rawtrace" ;;
		*) kms="histw" ;;
	esac
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			samemat) sed 's/nc, nn, m, kn\.y, hn\.a, nv\.a)/nc, nn, m, m, hn.a, nv.a)/' ;;
			nocount) sed 's/nc, nn, m, kn\.y, hn\.a, nv\.a)/nc, nn, m, kn.y, 1.0f, nv.a)/' ;;
			trace) sed 's/const float4 hn = hist\.read(sp);/const float4 hn = float4(light_in.read(sp).rgb, hist.read(sp).a);/' ;;
			halfbound) sed 's/if ((sx < 0) || (sy < 0) || (sx >= (int)w) || (sy >= (int)hh))/if ((sx < 0) || (sy < 0))/' ;;
			rawtrace) sed 's/mtl_rtpd_result(acc, mtl_rtpd_rgba(hc), /mtl_rtpd_result(acc, mtl_rtpd_rgba(light_in.read(px)), /' ;;
			histw) awk '/texture\(8\)/ { sub(/access::read> hist/, "access::read_write> hist") }
				/light_out\.write\(/ { print; print "\t\thist.write(float4(0.0f), px);"; next } { print }' ;;
		esac < "$rtpd_k" > "${tmp:?}/rtpd-kernel.metal"
		if cmp -s "$rtpd_k" "${tmp:?}/rtpd-kernel.metal"; then
			bad "the RT-primary filter kernel mutant ($m) changed nothing"
		elif rtpd_pin "${tmp:?}/rtpd-kernel.metal" "$p"; then
			bad "the filter's $p pin passes its mutant ($m)"
		else
			mtl_later "$rtp_metal" "the RT-primary filter kernel mutant ($m) does not compile, so it tests nothing" rtp_compile "${tmp:?}/rtpd-kernel.metal"
		fi
	done
	fi
done
mtl_wait
rtpd_kmut=$((rtpd_kmut + ml_ok))
[ "$rtpd_kpins" = 5 ] && { [ "$mskip" = 1 ] || [ "$rtpd_kmut" = 6 ]; } ||
	bad "rm_rtpdenoise.metal holds $rtpd_kpins of its 5 pins and refuses $rtpd_kmut of its 6 mutants"
# the back end: in rmb_rtdir_accumulate, the temporal dispatch, then a texture barrier, the filter's
# pipeline and its dispatch, then the swap of the histories, in that order
if ! awk '/^rmb_rtdir_accumulate\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$rm_dir/rmb_rtdir.m" |
	grep -oE 'setComputePipelineState:tmp_pipe|memoryBarrierWithScope:MTLBarrierScopeTextures|setComputePipelineState:dn_pipe|dispatchThreads|hist_cur = 1 - hist_cur' |
	tr '\n' ' ' | grep -qF 'setComputePipelineState:tmp_pipe dispatchThreads memoryBarrierWithScope:MTLBarrierScopeTextures setComputePipelineState:dn_pipe dispatchThreads hist_cur = 1 - hist_cur'; then
	bad "rmb_rtdir.m: rmb_rtdir_accumulate does not dispatch the filter after the accumulation, behind a barrier, before the swap"
fi
if ! grep -qF 'src/client/refresh/metal/rm_rtpdenoise.air' Makefile ||
	[ "$(grep -cF '@"rm_rtp_denoise"' "$rm_dir/rmb_rtdir.m")" != 1 ]; then
	bad "the RT-primary filter is not linked into ref_metal.metallib or its pipeline is not made by rmb_rtdir.m"
fi
seg 7.8 "; RT-primary filter ${rtpd:-host test}, $rtpd_mutants rule mutants, $rtpd_kpins kernel pins with $rtpd_kmut kernel mutants refused${rtp_metal:+ and compiled}"

# The joint bilateral upsample of an effect traced below the drawn size (option E, RT13, TASK126 slice 1):
# tests/metal/rm_rtup_test.c holds common/mtl_rtup_math.h: the scale's divisor, a scale of 1 the identity,
# no weight across a depth step, a material-id change, a crease or for a tap with no sample, the fallback
# to the tap nearest in depth, counted, and an image with a depth step and a thin line. Header mutants,
# each of which must compile and fail it with a FAIL line (a crash or a sanitizer trip is an error, not a
# refusal): the depth guide, the material test, the normal guide and the
# sample test dropped, the fallback taking the first tap, the fallback not counted, and the identity
# dropped at a scale of 1, and the two cross weights of the bilinear taps swapped; slice 2's, RT7's
# reprojection at the effect size with the motion not divided by the divisor; slice 5's, the water's
# fallback (mtl_rtup_own) taking a tap of another material than the pixel's; TASK417's, the history
# between four traced pixels (mtl_rtup_hist): the motion not divided, the two parts of a pixel swapped,
# a pixel that stands still taken from four, the guard of a vector that is not finite dropped on either
# axis, the weights of the two axes swapped; and the surface (mtl_rtup_surface): without the normal,
# without the mask of the material. Where the Metal
# compiler is there, a kernel that calls every function of the header must compile.
rtup=""
rtup_tree() { # <dir>: a copy of the test and the headers, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh/metal/common" "$1/tests/metal"
	cp "$rm_dir/common/mtl_rtup_math.h" "$rm_dir/common/mtl_rtd_math.h" "$rm_dir/common/mtl_rtao_math.h" \
		"$rm_dir/common/mtl_shader_math.h" "$rm_dir/common/mtl_rtt_math.h" "$1/src/client/refresh/metal/common/"
	cp tests/metal/rm_rtup_test.c "$1/tests/metal/"
}
rtup_build() { # <tree>: 0 when the tree's test builds
	# shellcheck disable=SC2086 # flags is a word list
	$cc $flags -o "$1/t" "$1/tests/metal/rm_rtup_test.c" -lm > "${tmp:?}/cc.out" 2>&1
}
rtup_run() { # <tree>: 0 when the tree's test builds and passes
	rtup_build "$1" && UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/out" 2>&1
}
if [ ! -f "$rm_dir/common/mtl_rtup_math.h" ]; then
	bad "common/mtl_rtup_math.h is missing"
else
	rtup_tree "${tmp:?}/rtup"
	if ! rtup_run "${tmp:?}/rtup"; then
		cat "${tmp:?}/cc.out" "${tmp:?}/out"
		bad "tests/metal/rm_rtup_test.c fails on the real files"
	else
		rtup=$(tail -n 1 "${tmp:?}/out" | sed 's/^rm_rtup_test: //')
		case $rtup in *", 0 failed") ;; *) bad "tests/metal/rm_rtup_test.c printed no result line"; rtup="";; esac
	fi
fi
rtup_mutants=0
rtup_h=$rm_dir/common/mtl_rtup_math.h
if [ "$mskip" != 1 ]; then
for m in depth material normal sample first count identity bilinear motion lightset lightfb0 lightcount lightnorm own \
	histdiv histpart histstill histguardx histguardy histaxes surfnormal surfmask; do
	[ -f "$rtup_h" ] || break
	rtup_tree "${tmp:?}/rtupm"
	h=${tmp:?}/rtupm/src/client/refresh/metal/common/mtl_rtup_math.h
	case $m in
		depth) sed 's/mtl_rtd_depth_w(in\.d, in\.dn\[i\])/mtl_rtd_depth_w(in.d, in.d)/' ;;
		material) sed 's/(in\.mn\[i\] != in\.m)/((in.mn[i] != in.m) \&\& 0)/' ;;
		normal) sed 's/mtl_rtd_normal_w(in\.n, in\.nn\[i\])/mtl_rtd_normal_w(in.n, in.n)/' ;;
		sample) sed 's/if (!in\.ok\[i\] ||/if ((!in.ok[i] \&\& 0) ||/' ;;
		first) sed 's/((k < 0) || (e < best))/((k < 0) || ((e < best) \&\& 0))/' ;;
		count) sed 's/r\.fallback = 1;/r.fallback = 0;/' ;;
		identity) sed 's/if (d <= 1u)$/if (d < 1u)/' ;;
		bilinear) sed -e 's/in\.b\[1\] = qx\.f \* (1\.0f - qy\.f);/in.b[1] = (1.0f - qx.f) * qy.f;/' \
			-e 's/in\.b\[2\] = (1\.0f - qx\.f) \* qy\.f;/in.b[2] = qx.f * (1.0f - qy.f);/' ;;
		motion) sed 's|return mtl_rtt_reproject(x, y, mx / k, my / k, w, h);|return mtl_rtt_reproject(x, y, (mx / k) * k, (my / k) * k, w, h);|' ;;
		# slice 4, one light's visibility: every tap weighing for every light, the light no tap traced
		# taking 0 instead of 1, that fallback not flagged, the holders' weights not taken over their sum
		lightset) sed 's/if (h\([0-3]\) && (o\.w\[/if ((h\1 || 1) \&\& (o.w[/' ;;
		lightfb0) sed 's/l\.vis = 1\.0f;/l.vis = 0.0f;/' ;;
		lightcount) sed 's/l\.fallback = 1;/l.fallback = 0;/' ;;
		lightnorm) sed 's|l\.vis = s / ws;|l.vis = s;|' ;;
		# slice 5, the water's own-material fallback: the material test dropped from mtl_rtup_own
		own) sed 's/in\.ok\[i\] = (in\.ok\[i\] \&\& (in\.mn\[i\] == in\.m)) ? 1 : 0;/in.ok[i] = in.ok[i] ? 1 : 0;/' ;;
		# TASK417, the history between four traced pixels and the surface it keeps
		histdiv) sed 's|gx = (float)x + mx / k, gy = (float)y + my / k;|gx = (float)x + (mx / k) * k, gy = (float)y + (my / k) * k;|' ;;
		histpart) sed 's/b\.fx = gx - (float)b\.x;/b.fx = 1.0f - (gx - (float)b.x);/' ;;
		histstill) sed 's/> MTL_RTUP_HIST_NEAR/>= 0.0f * MTL_RTUP_HIST_NEAR/' ;;
		histguardx) sed 's/((MTL_RTT_BITS(gx) & ~MTL_RTT_SIGN) >= most)/((MTL_RTT_BITS(gy) \& ~MTL_RTT_SIGN) >= most)/' ;;
		histguardy) sed 's/((MTL_RTT_BITS(gy) & ~MTL_RTT_SIGN) >= most)/((MTL_RTT_BITS(gx) \& ~MTL_RTT_SIGN) >= most)/' ;;
		histaxes) sed 's/return ((i & 1) ? b\.fx : 1\.0f - b\.fx) \* ((i & 2) ? b\.fy : 1\.0f - b\.fy);/return ((i \& 2) ? b.fx : 1.0f - b.fx) * ((i \& 1) ? b.fy : 1.0f - b.fy);/' ;;
		surfnormal) sed 's/return (unsigned)(c \* 31\.0f + 0\.5f);/return (unsigned)(0.0f * c);/' ;;
		surfmask) sed 's/return (m & 255u) | (mtl_rtup_surface_part(nx) << 8)/return m | (mtl_rtup_surface_part(nx) << 8)/' ;;
	esac < "$rtup_h" > "$h"
	if cmp -s "$rtup_h" "$h"; then
		bad "the upsample mutant ($m) changed nothing"
	elif ! rtup_build "${tmp:?}/rtupm"; then
		cat "${tmp:?}/cc.out"
		bad "the upsample mutant ($m) does not compile, so it tests nothing"
	elif rtup_run "${tmp:?}/rtupm"; then
		bad "tests/metal/rm_rtup_test.c passes the upsample mutant ($m)"
	elif ! grep -q '^FAIL ' "${tmp:?}/out"; then
		# a non-zero exit with no FAIL line is a crash or a sanitizer trip, not a refusal
		cat "${tmp:?}/out"
		bad "tests/metal/rm_rtup_test.c errors on the upsample mutant ($m) without a FAIL line, so it is not refused"
	else
		rtup_mutants=$((rtup_mutants + 1))
	fi
done
fi
# slice 4: two mutants of mtl_rts_holds in common/mtl_rts_math.h, which tests/metal/rm_rtshadow_test.c
# (test_holds) must refuse: the MTL_RTS_NO_LIGHT guard dropped, and the slot loop reading only slot 0.
# (A mutant of mtl_rtup_light's ws guard, !(ws > 0.0f) as ws <= 0.0f, is equivalent: the weights are
# added only when above 0, so the sum is never a NaN and the two never differ; test_light holds a NaN
# weight, which the rule ignores, as a case.)
rts_h=$rm_dir/common/mtl_rts_math.h
if [ "$mskip" != 1 ]; then
for m in holdsguard holdsloop; do
	[ -f "$rts_h" ] || break
	rm -rf "${tmp:?}/rtsm"
	mkdir -p "${tmp:?}/rtsm/src/common" "${tmp:?}/rtsm/src/client/refresh" "${tmp:?}/rtsm/tests/metal"
	cp -R "$rm_dir" "${tmp:?}/rtsm/src/client/refresh/metal"
	cp -R src/common/shared src/common/header "${tmp:?}/rtsm/src/common/"
	cp -R src/client/refresh/constants "${tmp:?}/rtsm/src/client/refresh/"
	cp tests/metal/rm_rtshadow_test.c "${tmp:?}/rtsm/tests/metal/"
	h=${tmp:?}/rtsm/src/client/refresh/metal/common/mtl_rts_math.h
	awk -v m="$m" '/^mtl_rts_holds\(/ { b = 1 } b && /^}/ { b = 0 }
		b && m == "holdsguard" { sub(/if \(idx >= MTL_RTS_NO_LIGHT\)/, "if (0)") }
		b && m == "holdsloop" { sub(/k < MTL_RTS_CAP/, "k < 1") } { print }' "$rts_h" > "$h"
	r=${tmp:?}/rtsm/src/client/refresh/metal
	# shellcheck disable=SC2086 # flags is a word list
	if cmp -s "$rts_h" "$h"; then
		bad "the shadows header mutant ($m) changed nothing"
	elif ! cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/rtsm/t" "${tmp:?}/rtsm/tests/metal/rm_rtshadow_test.c" \
		"$r/rm_rtshadow.c" "$r/rm_rt.c" "$r/rm_pure.c" "$r/common/mtl_matrix.c" "$r/common/mtl_ring.c" \
		"${tmp:?}/rtsm/src/common/shared/shared.c" -lm > "${tmp:?}/cc.out" 2>&1; then
		cat "${tmp:?}/cc.out"
		bad "the shadows header mutant ($m) does not compile, so it tests nothing"
	elif UBSAN_OPTIONS=print_stacktrace=1 "${tmp:?}/rtsm/t" > "${tmp:?}/out" 2>&1; then
		bad "tests/metal/rm_rtshadow_test.c passes the shadows header mutant ($m)"
	elif ! grep -q '^FAIL ' "${tmp:?}/out"; then
		bad "tests/metal/rm_rtshadow_test.c errors on the shadows header mutant ($m) without a FAIL line"
	else
		rtup_mutants=$((rtup_mutants + 1))
	fi
done
fi
rm -rf "${tmp:?}/rtsm"
[ "$mskip" = 1 ] || [ "$rtup_mutants" = 24 ] || bad "the upsample and shadows header tests refused $rtup_mutants of their 24 header mutants"
rtup_metal=""
if [ -n "$rtp_metal" ] && [ -f "$rtup_h" ]; then
	cat > "${tmp:?}/rtup-probe.metal" <<'EOF'
#include <metal_stdlib>
using namespace metal;
#include "common/mtl_shader_math.h"
#include "common/mtl_rtup_math.h"
kernel void rtup_probe(device float *o [[buffer(0)]], uint2 px [[thread_position_in_grid]])
{
	const unsigned d = mtl_rtup_div(0.5f), n = mtl_rtup_size(16u, d);
	mtl_rtup_in_t in;

	in.d = 100.0f;
	in.n = mtl_rtao_v3(0.0f, 0.0f, 1.0f);
	in.m = 1u;
	for (int i = 0; i < MTL_RTUP_TAPS; i++)
	{
		in.dn[i] = 100.0f;
		in.nn[i] = in.n;
		in.mn[i] = 1u;
		in.ok[i] = 1;
	}
	in = mtl_rtup_bilinear(in, mtl_rtao_up_pair(px.x, d, n), mtl_rtao_up_pair(px.y, d, n));
	in = mtl_rtup_own(in);
	const mtl_rtup_out_t r = mtl_rtup_weights(in, d);
	const mtl_rtt_px_t rp = mtl_rtup_reproject(px.x, px.y, 1.5f, -0.5f, d, n, n);
	const mtl_rtup_light_t li = mtl_rtup_light(r, 1, 0, 1, 0, 0.1f, 0.2f, 0.3f, 0.4f);
	const mtl_rtup_hist_t hi = mtl_rtup_hist(px.x, px.y, 1.5f, -0.5f, d);
	const unsigned su = mtl_rtup_surface(1u, 0.5f, 0.5f, 1.0f);
	o[px.y * 16u + px.x] = mtl_rtup_value(r, 0.1f, 0.2f, 0.3f, 0.4f, 1.0f) + mtl_rtup_tap_w(in, 0) +
		(float)mtl_rtup_src(px.x, d, 16u) + (float)rp.x + li.vis + (float)li.fallback + (hi.on ? mtl_rtup_hist_w(hi, 1) : 0.0f) +
		(float)mtl_rtup_surface_mat(su);
}
EOF
	if rtp_compile "${tmp:?}/rtup-probe.metal"; then
		rtup_metal=1
	else
		cat "${tmp:?}/metal.out"
		bad "common/mtl_rtup_math.h does not compile as Metal"
	fi
fi
seg 7.85 "; upsample ${rtup:-host test}, $rtup_mutants rule mutants refused${rtup_metal:+, compiled}"

# The sun at r_rt_sun_scale (TASK126 slice 3). Its four kernels sit behind RM_RTSUN_LO_TU in
# rm_rtsun.metal, compiled apart by rm_rtsun_lo.metal into ref_metal.metallib (the stock unit then holds
# no new caller of the helpers rm_rtsun_trace calls). The
# kernels, pinned as text, each with mutants it must refuse: the traced pixel's sample taken at its
# source pixel (mutant: at the traced pixel itself); RT7's reprojection at the effect size (mutants: the
# motion not divided, its sign flipped) with the view's reset reaching the rule (mutant: not passed);
# the upsample's weights at the view's divisor (mutant: at 1), a pixel with no normal skipped before
# the rule (mutant: only the depth tested), a tap's sample only where it was traced (mutant: every
# tap), the sun's neutral value 0 (mutant: 1), the fallback counted (mutant: never), and the light
# composed with the pixel's own N.L and the upsampled visibility (mutant: the visibility 1). Where the
# Metal compiler is there, the unit and every mutant compile. The back end takes the view into the
# history at its divisor once (mutant: the plain take, the divisor dropped), dispatches the stock trace
# at divisor 1, and makes the four pipelines; the scene reads r_rt_sun_scale, default 1, as the view's
# divisor (mutants: the default 0.5, the divisor left at 1), and sizes the traced-size histories at the traced
# width (mutant: the render width). The upsample hands the slice-1 rule its four taps in the bilinear
# order, both the x and the y line pinned (mutants: taps 1 and 2 swapped, once in each).
sunlo_kpins=0 sunlo_kmut=0 sunlo_bmut=0 sunlo_metal=""
sunlo_pin() { # <file> <kernel> <call>: 0 when the kernel's body holds the call exactly as pinned
	awk -v fn="$2" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 } b { print }' "$1" | tr -s ' \t' '  ' |
		grep -qF "$3"
}
sunlo_compile() { # <rm_rtsun.metal>: 0 when it compiles as the Makefile compiles rm_rtsun_lo.metal
	rm -rf "${tmp:?}/sunlo"
	mkdir -p "${tmp:?}/sunlo"
	cp "$1" "${tmp:?}/sunlo/rm_rtsun.metal"
	cp "$rm_dir/rm_rtsun_lo.metal" "${tmp:?}/sunlo/"
	xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "${tmp:?}/sunlo/rm_rtsun_lo.metal" -o "${tmp:?}/sunlo.air" \
		> "${tmp:?}/metal.out" 2>&1
}
sunlo_f=$rm_dir/rm_rtsun.metal
if [ ! -f "$rm_dir/rm_rtsun_lo.metal" ] || ! grep -qxF '#define RM_RTSUN_LO_TU 1' "$rm_dir/rm_rtsun_lo.metal" ||
	! grep -qxF '#include "rm_rtsun.metal"' "$rm_dir/rm_rtsun_lo.metal" ||
	! grep -qF 'src/client/refresh/metal/rm_rtsun_lo.air' Makefile; then
	bad "rm_rtsun_lo.metal does not compile the sun's reduced-size kernels apart into ref_metal.metallib"
fi
# the stock kernels before the unit's #else, the four after it
if [ "$(awk '/^#ifndef RM_RTSUN_LO_TU$/ { s = 1 } /^#else \/\* RM_RTSUN_LO_TU \*\/$/ { s = 2 } /^#endif \/\* RM_RTSUN_LO_TU \*\/$/ { s = 3 }
	/^rm_rtsun_trace\(|^rm_rtsun_temporal\(|^rm_fragment_rtsun_show\(/ { if (s == 1) a++ }
	/^rm_rtsun_trace_lo\(|^rm_rtsun_temporal_lo\(|^rm_rtsun_denoise_lo\(|^rm_rtsun_up\(/ { if (s == 2) b++ }
	END { print a "-" b }' "$sunlo_f")" != 3-4 ]; then
	bad "rm_rtsun.metal: the stock kernels are not alone before #else /* RM_RTSUN_LO_TU */ or the four reduced-size kernels after it"
fi
sunlo_src='const uint2 sp = rm_rtsun_lo_src(px, v.div, depth.get_width(), depth.get_height());'
for pin in "rm_rtsun_trace_lo|$sunlo_src|atpx" "rm_rtsun_temporal_lo|$sunlo_src|atpx" \
	"rm_rtsun_temporal_lo|mtl_rtup_reproject(px.x, px.y, mv.x, mv.y, v.div, w, hh)|undivided sign" \
	"rm_rtsun_temporal_lo|mtl_rtt_reject(t.reset, r.ok, dist, h.y, t.move, m, hm, 0u, 0u, h.w)|noreset" \
	"rm_rtsun_up|o = mtl_rtup_weights(in, v.div);|weights1" \
	"rm_rtsun_up|if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))|nonormal" \
	"rm_rtsun_up|in.ok[i] = ((tc == MTL_RTSUN_C_LIT) || (tc == MTL_RTSUN_C_SHADOW)) ? 1 : 0;|everytap" \
	"rm_rtsun_up|const uint tx[MTL_RTUP_TAPS] = { qx.lo0, qx.lo1, qx.lo0, qx.lo1 };|taporderx" \
	"rm_rtsun_up|const uint ty[MTL_RTUP_TAPS] = { qy.lo0, qy.lo0, qy.lo1, qy.lo1 };|taporder" \
	"rm_rtsun_up|vis = mtl_rtup_value(o, tv[0], tv[1], tv[2], tv[3], 0.0f);|neutral1" \
	"rm_rtsun_up|fb = o.fallback ? 1u : 0u;|nocount" \
	"rm_rtsun_up|c = mtl_rtsun_light(c, m, cls, vis, nl, v.sun.x, v.sun.y, v.sun.z, v.sun.w);|vis1"; do
	# three fields: the kernel (the first), the call, its mutants (the last); the tap test's call holds "||"
	kn=${pin%%|*} rest=${pin#*|}
	kc=${rest%|*} kms=${rest##*|}
	if ! sunlo_pin "$sunlo_f" "$kn" "$kc"; then
		bad "rm_rtsun.metal: $kn does not hold $kc"
		continue
	fi
	sunlo_kpins=$((sunlo_kpins + 1))
	# shellcheck disable=SC2086 # kms is a word list
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			atpx) sed 's/const uint2 sp = rm_rtsun_lo_src(px, v\.div, depth\.get_width(), depth\.get_height());/const uint2 sp = px;/' ;;
			undivided) sed 's/mtl_rtup_reproject(px\.x, px\.y, mv\.x, mv\.y, v\.div, w, hh)/mtl_rtt_reproject(px.x, px.y, mv.x, mv.y, w, hh)/' ;;
			sign) sed 's/mtl_rtup_reproject(px\.x, px\.y, mv\.x, mv\.y, v\.div,/mtl_rtup_reproject(px.x, px.y, -mv.x, mv.y, v.div,/' ;;
			noreset) awk -v fn="$kn" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
				b { sub(/mtl_rtt_reject\(t\.reset,/, "mtl_rtt_reject(0u,") } { print }' ;;
			weights1) sed 's/o = mtl_rtup_weights(in, v\.div);/o = mtl_rtup_weights(in, 1u);/' ;;
			nonormal) awk -v fn="$kn" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 }
				b { sub(/if \(mtl_rtp_below1\(d\) && mtl_rtp_above_half\(nn\.a\)\)/, "if (mtl_rtp_below1(d))") } { print }' ;;
			everytap) sed 's/in\.ok\[i\] = ((tc == MTL_RTSUN_C_LIT) || (tc == MTL_RTSUN_C_SHADOW)) ? 1 : 0;/in.ok[i] = (tc == tc) ? 1 : 1;/' ;;
			taporderx) sed 's/{ qx\.lo0, qx\.lo1, qx\.lo0, qx\.lo1 }/{ qx.lo0, qx.lo0, qx.lo1, qx.lo1 }/' ;;
			taporder) sed 's/{ qy\.lo0, qy\.lo0, qy\.lo1, qy\.lo1 }/{ qy.lo0, qy.lo1, qy.lo0, qy.lo1 }/' ;;
			neutral1) sed 's/tv\[3\], 0\.0f);/tv[3], 1.0f);/' ;;
			nocount) sed 's/fb = o\.fallback ? 1u : 0u;/fb = o.fallback ? 0u : 0u;/' ;;
			vis1) sed 's/c = mtl_rtsun_light(c, m, cls, vis, nl, v\.sun\.x/c = mtl_rtsun_light(c, m, cls, 1.0f, nl, v.sun.x/' ;;
		esac < "$sunlo_f" > "${tmp:?}/sunlo-kernel.metal"
		if cmp -s "$sunlo_f" "${tmp:?}/sunlo-kernel.metal"; then
			bad "the sun's reduced-size kernel mutant ($m of $kn) changed nothing"
		elif sunlo_pin "${tmp:?}/sunlo-kernel.metal" "$kn" "$kc"; then
			bad "the sun's reduced-size kernel pin passes the mutant ($m of $kn)"
		else
			mtl_later "$rtp_metal" "the sun's reduced-size kernel mutant ($m of $kn) does not compile, so it tests nothing" sunlo_compile "${tmp:?}/sunlo-kernel.metal"
		fi
	done
	fi
done
mtl_wait
sunlo_kmut=$((sunlo_kmut + ml_ok))
if [ -n "$rtp_metal" ]; then
	if sunlo_compile "$sunlo_f"; then
		sunlo_metal=1
	else
		cat "${tmp:?}/metal.out"
		bad "rm_rtsun_lo.metal does not compile"
	fi
fi
# the back end and the scene
sunlo_b=$rm_dir/rmb_rtsun.m sunlo_s=$rm_dir/rm_rtsunscene.c
sunlo_take='tv.reset = rm_rtt_hist_take_at(&thist, &tview, view.div);'
sunlo_back() { # <rmb_rtsun.m>: 0 when it takes the view at its divisor once, in rmb_rtsun_encode_lo, and keeps the stock trace at 1
	[ "$(grep -cF "$sunlo_take" "$1")" = 1 ] &&
		awk -v t="$sunlo_take" 'index($0, "rmb_rtsun_encode_lo(") == 1 { b = 1 } b && /^}/ { b = 0 } b && index($0, t) { f = 1 }
			END { exit !f }' "$1" &&
		grep -qF '[ce setComputePipelineState:lo ? lo_pipe : trace_pipe];' "$1" &&
		[ "$(grep -cE '@"rm_rtsun_(trace_lo|temporal_lo|denoise_lo|up)"' "$1")" = 4 ]
}
sunlo_scene() { # <rm_rtsunscene.c>: 0 when the scene reads r_rt_sun_scale, default 1, as the view's divisor
	grep -qF 'r_rt_sun_scale = ri.Cvar_Get("r_rt_sun_scale", "1", CVAR_ARCHIVE);' "$1" &&
		grep -qF 'v.div = mtl_rtup_div(RM_Effect(r_rt_sun_scale));' "$1" &&
		grep -qF 'rmb_rtsun_temporal(RM_RTT_ViewFor(view), (unsigned long)mtl_rtup_size((unsigned)w, v.div),' "$1"
}
if ! sunlo_back "$sunlo_b"; then
	bad "rmb_rtsun.m does not take the sun's view at its divisor in rmb_rtsun_encode_lo, keep the stock trace at 1, or make the four pipelines"
elif ! sunlo_scene "$sunlo_s"; then
	bad "rm_rtsunscene.c does not read r_rt_sun_scale (default 1) as the sun's divisor"
else
	sed 's/tv\.reset = rm_rtt_hist_take_at(&thist, &tview, view\.div);/tv.reset = rm_rtt_hist_take(\&thist, \&tview);/' \
		"$sunlo_b" > "${tmp:?}/sunlo-back.m"
	if cmp -s "$sunlo_b" "${tmp:?}/sunlo-back.m" || sunlo_back "${tmp:?}/sunlo-back.m"; then
		bad "the sun's back-end pin passes the mutant (the divisor dropped from the take)"
	else
		sunlo_bmut=$((sunlo_bmut + 1))
	fi
	if [ "$mskip" != 1 ]; then
	for m in default nodiv sizew; do
		case $m in
			default) sed 's/ri\.Cvar_Get("r_rt_sun_scale", "1", CVAR_ARCHIVE)/ri.Cvar_Get("r_rt_sun_scale", "0.5", CVAR_ARCHIVE)/' ;;
			nodiv) sed 's/v\.div = mtl_rtup_div(RM_Effect(r_rt_sun_scale));/v.div = 1;/' ;;
			sizew) sed 's/(unsigned long)mtl_rtup_size((unsigned)w, v\.div),/(unsigned long)(unsigned)w,/' ;;
		esac < "$sunlo_s" > "${tmp:?}/sunlo-scene.c"
		if cmp -s "$sunlo_s" "${tmp:?}/sunlo-scene.c" || sunlo_scene "${tmp:?}/sunlo-scene.c"; then
			bad "the sun's scene pin passes the mutant ($m)"
		else
			sunlo_bmut=$((sunlo_bmut + 1))
		fi
	done
	fi
fi
seg 7.86 "; sun at its scale $sunlo_kpins kernel pins with $sunlo_kmut kernel mutants${sunlo_metal:+ compiled and} refused, $sunlo_bmut back-end and scene mutants refused"

# The dlight shadows at r_rt_shadows_scale (TASK126 slice 4). Its three kernels and rm_rts_lit sit behind
# RM_RTS_LO_TU inside rm_rtshadow.metal's RM_RTS_TEMPORAL_TU part, compiled apart by rm_rtshadow_lo.metal
# into ref_metal.metallib, so that neither the stock trace's unit nor the stock temporal kernel's holds a
# new caller of its helpers (the pins above hold those two as they were). rm_rts_lit, the drawn pixel's
# own lights, is rm_rts_shade's code without the rays' start and the shadow rays (mutants: an add
# halved, a pixel without light to add no longer skipped). The kernels, pinned as text, each with mutants
# it must refuse: the traced pixel's sample and trace taken at its source pixel (mutants: at the traced
# pixel itself, the source computed but the trace run at the traced pixel); RT7's reprojection at the
# effect size (mutants: the motion not divided, its sign flipped), the view's reset and the light set
# reaching the rule (mutants: neither passed) and the distance taken at the source pixel (mutant: at the
# traced pixel); the upsample's own lights without rays (mutant: rm_rts_shade, which traces), a pixel
# with no normal or no light skipped before the rule (mutant: every pixel), its four taps in the bilinear
# order (mutants: taps 1 and 2 swapped, in x and in y), a tap's sample only where its source pixel was
# traced (mutant: every tap), the weights at the divisor (mutant: at 1), a tap weighing for a light only
# when its packed set holds it (mutant: the test dropped, every tap for every light), each tap's own
# visibility (mutant: taps 2 and 3 swapped), the visibility reaching the slot (mutant: 1), both fallbacks
# counted (mutants: neither), and the packed words and the term made by rm_rts_px_words and rm_rts_px_term
# (TASK262 round 1, which replaced the upsample's own copy of them and its term pin; mutants: each call
# replaced by a zero; the term's visibility is held in the header by the stock-trace pin). Where the Metal
# compiler is there, the unit and every mutant compile. The back end takes the view into the history at
# its divisor once, in rmb_rts_trace (mutant: the plain take), sizes the accumulation's test at the
# traced size (mutant: the render size), dispatches the upsample behind a barrier (mutant: none), keeps
# the stock pipelines at divisor 1 and makes the three new ones; the scene reads r_rt_shadows_scale,
# default 1, as the divisor it prepares with (mutants: the default 0.5, the divisor left at 1), and sizes
# the histories at the traced width (mutant: the render width).
shlo_kpins=0 shlo_kmut=0 shlo_bmut=0 shlo_metal=""
shlo_f=$rm_dir/rm_rtshadow.metal
shlo_compile() { # <rm_rtshadow.metal>: 0 when it compiles as the Makefile compiles rm_rtshadow_lo.metal
	rm -rf "${tmp:?}/shlo"
	mkdir -p "${tmp:?}/shlo"
	cp "$1" "${tmp:?}/shlo/rm_rtshadow.metal"
	cp "$rm_dir/rm_rtshadow_lo.metal" "${tmp:?}/shlo/"
	xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "${tmp:?}/shlo/rm_rtshadow_lo.metal" -o "${tmp:?}/shlo.air" \
		> "${tmp:?}/metal.out" 2>&1
}
shlo_in() { # <kernel> <regex> <text>: stdin with the regex's first match on each line of the kernel's body replaced
	awk -v fn="$1" -v from="$2" -v to="$3" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 } b { sub(from, to) } { print }'
}
shlo_lit() { # <file>: 0 when rm_rts_lit is rm_rts_shade's code in its order, without the rays' start and the shadow rays
	rts_code "$1" rm_rts_shade | awk 'index($0, "const float3 o = p + n * mtl_rts_bias(") == 1 { next }
		!cut && ($0 == "for (int k = 0; k < MTL_RTS_CAP; k++)") { cut = 1; depth = 0; next }
		(cut == 1) && ($0 == "{") { depth++ }
		(cut == 1) && ($0 == "}") { if (--depth == 0) cut = 2; next }
		cut != 1 { print }' > "${tmp:?}/shlo-want"
	rts_code "$1" rm_rts_lit > "${tmp:?}/shlo-got"
	[ -s "${tmp:?}/shlo-want" ] && ! grep -qF 'rm_rts_visibility' "${tmp:?}/shlo-got" &&
		cmp -s "${tmp:?}/shlo-want" "${tmp:?}/shlo-got"
}
if [ ! -f "$rm_dir/rm_rtshadow_lo.metal" ] || ! grep -qxF '#define RM_RTS_TEMPORAL_TU 1' "$rm_dir/rm_rtshadow_lo.metal" ||
	! grep -qxF '#define RM_RTS_LO_TU 1' "$rm_dir/rm_rtshadow_lo.metal" ||
	! grep -qxF '#include "rm_rtshadow.metal"' "$rm_dir/rm_rtshadow_lo.metal" ||
	! grep -qF 'src/client/refresh/metal/rm_rtshadow_lo.air' Makefile; then
	bad "rm_rtshadow_lo.metal does not compile the shadows' reduced-size kernels apart into ref_metal.metallib"
fi
# the stock temporal kernel before the unit's #else, the reduced-size kernels and rm_rts_lit after it
if [ "$(awk '/^#ifndef RM_RTS_LO_TU$/ { s = 1 } /^#else \/\* RM_RTS_LO_TU \*\/$/ { s = 2 } /^#endif \/\* RM_RTS_LO_TU \*\/$/ { s = 3 }
	/^rm_rts_temporal\(/ { if (s == 1) a++ }
	/^rm_rts_trace_lo\(|^rm_rts_temporal_lo\(|^rm_rts_lit\(|^rm_rts_up\(/ { if (s == 2) b++ }
	END { print a "-" b "-" s }' "$shlo_f")" != 1-4-3 ]; then
	bad "rm_rtshadow.metal: rm_rts_temporal is not alone before #else /* RM_RTS_LO_TU */ or the reduced-size kernels after it"
fi
if ! shlo_lit "$shlo_f"; then
	diff "${tmp:?}/shlo-want" "${tmp:?}/shlo-got" || :
	bad "rm_rtshadow.metal: rm_rts_lit is not rm_rts_shade's code without the rays' start and the shadow rays"
else
	shlo_kpins=$((shlo_kpins + 1))
	if [ "$mskip" != 1 ]; then
	for m in litadd litslab; do
		case $m in
			litadd) shlo_in rm_rts_lit 'adds\\[i\\] = li\\.add;' 'adds[i] = li.add * 0.5f;' ;;
			litslab) awk '/^rm_rts_lit\(/ { b = 1 } b && /^}/ { b = 0 }
				b && /^[[:space:]]+if \(!slab\)$/ { s = 1 } s && /^[[:space:]]+continue;$/ { s = 0; next } { print }' ;;
		esac < "$shlo_f" > "${tmp:?}/shlo-kernel.metal"
		if cmp -s "$shlo_f" "${tmp:?}/shlo-kernel.metal"; then
			bad "the shadows' rm_rts_lit mutant ($m) changed nothing"
		elif shlo_lit "${tmp:?}/shlo-kernel.metal"; then
			bad "the shadows' rm_rts_lit pin passes the mutant ($m)"
		else
			mtl_later "$rtp_metal" "the shadows' rm_rts_lit mutant ($m) does not compile, so it tests nothing" shlo_compile "${tmp:?}/shlo-kernel.metal"
		fi
	done
	fi
fi
shlo_src='const uint2 sp = rm_rts_lo_src(px, lo.div, depth.get_width(), depth.get_height());'
for pin in "rm_rts_trace_lo|$shlo_src|atpx" "rm_rts_temporal_lo|$shlo_src|atpx" \
	"rm_rts_trace_lo|rm_rts_shade(inside, sp, depth, normal, mat, v, lights,|shadepx" \
	"rm_rts_temporal_lo|rm_rts_shade(inside, sp, depth, normal, mat, v, lights,|shadepx" \
	"rm_rts_temporal_lo|mtl_rtup_reproject(px.x, px.y, mv.x, mv.y, lo.div, w, hh)|undivided sign" \
	"rm_rts_temporal_lo|mtl_rtt_reject(t.reset, r.ok, dist, hd, t.move, m, hm, set, hset, hc)|noreset noset" \
	"rm_rts_temporal_lo|dist = distance(rm_rts_position(v, sp, d), v.eye.xyz);|distpx" \
	"rm_rts_up|rm_rts_px s = rm_rts_lit(inside, px, depth, normal, mat, v, lights,|litshade" \
	"rm_rts_up|if (inside && (s.nl > 0) && (s.top.idx[0] != MTL_RTS_NO_LIGHT))|noskip" \
	"rm_rts_up|const uint tx[MTL_RTUP_TAPS] = { qx.lo0, qx.lo1, qx.lo0, qx.lo1 };|taporderx" \
	"rm_rts_up|const uint ty[MTL_RTUP_TAPS] = { qy.lo0, qy.lo0, qy.lo1, qy.lo1 };|taporder" \
	"rm_rts_up|in.ok[i] = ((in.mn[i] == MTL_GB_MAT_WORLD) && mtl_rtp_below1(ds) && mtl_rtp_above_half(ns.a)) ? 1 : 0;|everytap" \
	"rm_rts_up|o = mtl_rtup_weights(in, lo.div);|weights1" \
	"rm_rts_up|l = mtl_rtup_light(o, mtl_rts_holds(tw[0].g, li), mtl_rts_holds(tw[1].g, li), mtl_rts_holds(tw[2].g, li),|setdropped" \
	"rm_rts_up|mtl_rts_light_vis(tw[2].g, tw[2].r, li), mtl_rts_light_vis(tw[3].g, tw[3].r, li));|tapvis" \
	"rm_rts_up|s.vis[k] = l.vis;|vis1" \
	"rm_rts_up|fb = o.fallback ? 1u : 0u;|nocount" \
	"rm_rts_up|fb |= l.fallback ? 1u : 0u;|nolightcount" \
	"rm_rts_up|const uint4 w = rm_rts_px_words(s);|wordscall" \
	"rm_rts_up|const float3 t = rm_rts_px_term(s, w, lights);|termcall"; do
	# three fields: the kernel (the first), the call, its mutants (the last); a call may hold "|"
	kn=${pin%%|*} rest=${pin#*|}
	kc=${rest%|*} kms=${rest##*|}
	if ! sunlo_pin "$shlo_f" "$kn" "$kc"; then
		bad "rm_rtshadow.metal: $kn does not hold $kc"
		continue
	fi
	shlo_kpins=$((shlo_kpins + 1))
	# shellcheck disable=SC2086 # kms is a word list
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			atpx) sed 's/const uint2 sp = rm_rts_lo_src(px, lo\.div, depth\.get_width(), depth\.get_height());/const uint2 sp = px;/' ;;
			shadepx) shlo_in "$kn" 'rm_rts_shade\\(inside, sp,' 'rm_rts_shade(inside, px,' ;;
			undivided) sed 's/mtl_rtup_reproject(px\.x, px\.y, mv\.x, mv\.y, lo\.div, w, hh)/mtl_rtt_reproject(px.x, px.y, mv.x, mv.y, w, hh)/' ;;
			sign) sed 's/mtl_rtup_reproject(px\.x, px\.y, mv\.x, mv\.y, lo\.div,/mtl_rtup_reproject(px.x, px.y, -mv.x, mv.y, lo.div,/' ;;
			noreset) shlo_in "$kn" 'mtl_rtt_reject\\(t\\.reset,' 'mtl_rtt_reject(0u,' ;;
			noset) shlo_in "$kn" 'hm, set, hset, hc\\)' 'hm, 0u, 0u, hc)' ;;
			distpx) shlo_in "$kn" 'rm_rts_position\\(v, sp, d\\)' 'rm_rts_position(v, px, d)' ;;
			litshade) sed 's/rm_rts_px s = rm_rts_lit(inside, px,/rm_rts_px s = rm_rts_shade(inside, px,/' ;;
			noskip) sed 's/if (inside && (s\.nl > 0) && (s\.top\.idx\[0\] != MTL_RTS_NO_LIGHT))/if (inside)/' ;;
			taporderx) sed 's/{ qx\.lo0, qx\.lo1, qx\.lo0, qx\.lo1 }/{ qx.lo0, qx.lo0, qx.lo1, qx.lo1 }/' ;;
			taporder) sed 's/{ qy\.lo0, qy\.lo0, qy\.lo1, qy\.lo1 }/{ qy.lo0, qy.lo1, qy.lo0, qy.lo1 }/' ;;
			everytap) sed 's/in\.ok\[i\] = ((in\.mn\[i\] == MTL_GB_MAT_WORLD) \&\& mtl_rtp_below1(ds) \&\& mtl_rtp_above_half(ns\.a)) ? 1 : 0;/in.ok[i] = 1;/' ;;
			weights1) sed 's/o = mtl_rtup_weights(in, lo\.div);/o = mtl_rtup_weights(in, 1u);/' ;;
			setdropped) sed 's/mtl_rts_holds(tw\[[0-3]\]\.g, li)/1/g' ;;
			tapvis) sed 's/mtl_rts_light_vis(tw\[2\]\.g, tw\[2\]\.r, li), mtl_rts_light_vis(tw\[3\]\.g, tw\[3\]\.r, li));/mtl_rts_light_vis(tw[3].g, tw[3].r, li), mtl_rts_light_vis(tw[2].g, tw[2].r, li));/' ;;
			vis1) sed 's/s\.vis\[k\] = l\.vis;/s.vis[k] = 1.0f;/' ;;
			nocount) sed 's/fb = o\.fallback ? 1u : 0u;/fb = o.fallback ? 0u : 0u;/' ;;
			nolightcount) sed 's/fb |= l\.fallback ? 1u : 0u;/fb |= l.fallback ? 0u : 0u;/' ;;
			wordscall) shlo_in "$kn" 'rm_rts_px_words\\(s\\)' 'uint4(0u)' ;;
			termcall) shlo_in "$kn" 'rm_rts_px_term\\(s, w, lights\\)' 'float3(0.0f)' ;;
		esac < "$shlo_f" > "${tmp:?}/shlo-kernel.metal"
		if cmp -s "$shlo_f" "${tmp:?}/shlo-kernel.metal"; then
			bad "the shadows' reduced-size kernel mutant ($m of $kn) changed nothing"
		elif sunlo_pin "${tmp:?}/shlo-kernel.metal" "$kn" "$kc"; then
			bad "the shadows' reduced-size kernel pin passes the mutant ($m of $kn)"
		else
			mtl_later "$rtp_metal" "the shadows' reduced-size kernel mutant ($m of $kn) does not compile, so it tests nothing" shlo_compile "${tmp:?}/shlo-kernel.metal"
		fi
	done
	fi
done
mtl_wait
shlo_kmut=$((shlo_kmut + ml_ok))
if [ -n "$rtp_metal" ]; then
	if shlo_compile "$shlo_f"; then
		shlo_metal=1
	else
		cat "${tmp:?}/metal.out"
		bad "rm_rtshadow_lo.metal does not compile"
	fi
fi
# the back end and the scene
shlo_b=$rm_dir/rmb_rtshadow.m shlo_s=$rm_dir/rm_rtshadowscene.c
shlo_take='tv.reset = rm_rtt_hist_take_at(&thist, &tview, prep_div);'
shlo_back() { # <rmb_rtshadow.m>: 0 when it takes the view at its divisor once in rmb_rts_trace, accumulates at the traced size, upsamples behind a barrier and keeps the stock pipelines at 1
	[ "$(grep -cF "$shlo_take" "$1")" = 1 ] &&
		awk -v t="$shlo_take" 'index($0, "rmb_rts_trace(") == 1 { b = 1 } b && /^}/ { b = 0 } b && index($0, t) { f = 1 }
			END { exit !f }' "$1" &&
		grep -qF 'const NSUInteger aw = lo ? t_out_lo.width : w, ah = lo ? t_out_lo.height : h;' "$1" &&
		grep -qF '[ce setComputePipelineState:(acc ? tmp_pipe : trace_pipe)];' "$1" &&
		grep -qF '[ce setComputePipelineState:(acc ? tlo_pipe : lo_pipe)];' "$1" &&
		awk '/dispatchThreads:MTLSizeMake\(t_out_lo\.width, t_out_lo\.height, 1\)/ { s = 1; next }
			(s == 1) && /\[ce memoryBarrierWithScope:MTLBarrierScopeTextures\];/ { s = 2; next }
			(s == 2) && /\[ce setComputePipelineState:up_pipe\];/ { s = 3; next }
			(s == 3) && /\[ce dispatchThreads:MTLSizeMake\(w, h, 1\) threadsPerThreadgroup:g\];/ { s = 4 }
			(s > 0) && (s < 4) { s = 0 }
			END { exit !(s == 4) }' "$1" &&
		grep -qF '_Static_assert(sizeof(rmb_rts_lo_t) == 16,' "$1" &&
		grep -qF '_Static_assert(sizeof(rm_rts_view_t) == 128,' "$1" &&
		[ "$(grep -cE '@"rm_rts_(trace_lo|temporal_lo|up)"' "$1")" = 3 ]
}
shlo_scene() { # <rm_rtshadowscene.c>: 0 when the scene reads r_rt_shadows_scale, default 1, as the divisor it prepares and sizes the histories with
	grep -qF 'r_rt_shadows_scale = ri.Cvar_Get("r_rt_shadows_scale", "1", CVAR_ARCHIVE);' "$1" &&
		grep -qF 'div = mtl_rtup_div(RM_Effect(r_rt_shadows_scale));' "$1" &&
		grep -qF '!rmb_rts_prepare((unsigned long)w, (unsigned long)h, div))' "$1" &&
		grep -qF 'rmb_rts_temporal(rm_rtg_stage_hist(stage, rt7) ? tv : NULL, (unsigned long)mtl_rtup_size((unsigned)w, div),' "$1" &&
		grep -qF 'rm_rtt_scale_line_format("shadows", line, sizeof(line))' "$1"
}
if ! shlo_back "$shlo_b"; then
	bad "rmb_rtshadow.m does not take the shadows' view at its divisor in rmb_rts_trace, accumulate at the traced size, upsample behind a barrier, keep the stock pipelines at 1, or make the three pipelines"
elif ! shlo_scene "$shlo_s"; then
	bad "rm_rtshadowscene.c does not read r_rt_shadows_scale (default 1) as the shadows' divisor"
else
	if [ "$mskip" != 1 ]; then
	for m in plaintake histsize nobarrier; do
		case $m in
			plaintake) sed 's/tv\.reset = rm_rtt_hist_take_at(&thist, &tview, prep_div);/tv.reset = rm_rtt_hist_take(\&thist, \&tview);/' ;;
			histsize) sed 's/const NSUInteger aw = lo ? t_out_lo\.width : w, ah = lo ? t_out_lo\.height : h;/const NSUInteger aw = w, ah = h;/' ;;
			nobarrier) awk '/dispatchThreads:MTLSizeMake\(t_out_lo\.width, t_out_lo\.height, 1\)/ { s = 1; print; next }
				s && /\[ce memoryBarrierWithScope:MTLBarrierScopeTextures\];/ { s = 0; next } { s = 0; print }' ;;
		esac < "$shlo_b" > "${tmp:?}/shlo-back.m"
		if cmp -s "$shlo_b" "${tmp:?}/shlo-back.m" || shlo_back "${tmp:?}/shlo-back.m"; then
			bad "the shadows' back-end pin passes the mutant ($m)"
		else
			shlo_bmut=$((shlo_bmut + 1))
		fi
	done
	fi
	if [ "$mskip" != 1 ]; then
	for m in default nodiv sizew; do
		case $m in
			default) sed 's/ri\.Cvar_Get("r_rt_shadows_scale", "1", CVAR_ARCHIVE)/ri.Cvar_Get("r_rt_shadows_scale", "0.5", CVAR_ARCHIVE)/' ;;
			nodiv) sed 's/div = mtl_rtup_div(RM_Effect(r_rt_shadows_scale));/div = 1;/' ;;
			sizew) sed 's/(unsigned long)mtl_rtup_size((unsigned)w, div),/(unsigned long)(unsigned)w,/' ;;
		esac < "$shlo_s" > "${tmp:?}/shlo-scene.c"
		if cmp -s "$shlo_s" "${tmp:?}/shlo-scene.c" || shlo_scene "${tmp:?}/shlo-scene.c"; then
			bad "the shadows' scene pin passes the mutant ($m)"
		else
			shlo_bmut=$((shlo_bmut + 1))
		fi
	done
	fi
fi
seg 7.87 "; shadows at their scale $shlo_kpins kernel pins with $shlo_kmut kernel mutants${shlo_metal:+ compiled and} refused, $shlo_bmut back-end and scene mutants refused"

# The water reflections at r_rt_water_scale (TASK126 slice 5). rm_rtwater_lo.metal compiles rm_rtwater.metal
# again with RM_RTW_LO_TU into ref_metal.metallib: the compaction and the two traces become rm_rtw_compact_lo,
# rm_rtw_trace_lo and rm_rtw_trace_ws_lo through three macros, and the unit adds rm_rtw_denoise_lo and
# rm_rtw_up. In the stock unit each macro is the stock kernels' own token (pinned; mutants: the stock
# sample or picture moved), so that unit compiles what it did before. In the lo unit (mutants: each macro
# given the stock meaning) the G-buffer sample, and the marks' nine, are read at the traced pixel's source
# pixel, the picture stays the render size and the outputs' bounds are the traced size's; the kernels'
# reads go through the macros (mutants: a read, the dilation, the unprojection's centre, the bounds or the
# picture at the traced pixel or size). The upsample: its four taps in the bilinear order (mutants: taps
# 1 and 2 swapped, in x and in y), each tap's guides at its source pixel (mutant: at the traced pixel), a
# tap holding a sample only where it found water of the drawn pixel's layer with a reflection (mutants:
# the class test dropped, every pixel taken as opaque water), a pixel with no depth or normal skipped
# before the rule (mutant: only the depth tested), the weights at the divisor (mutant: at 1), the
# fallback taking only a tap of the pixel's own material, mtl_rtup_own (mutant: the call dropped), the
# fallback counted (mutant: never), a pixel no tap gave a reflection written as the stock does (mutant:
# a non-water pixel written as water), and translucent water's distance upsampled (mutant: 0). The blur
# at the traced size takes each tap's distance at its source pixel (mutant: at the traced pixel) as its
# depth guide (mutant: the pixel's own), and its class test is rm_rtwdenoise.metal's (mutant: the layer
# term dropped). Where the Metal compiler is there, both units and every kernel mutant compile. The back
# end sizes the world-space list at the traced size (mutants: the render size, in prepare and in the
# trace's test), dispatches the compaction and the trace at the traced size (mutant: the compaction at
# the render size), the upsample behind a barrier (mutant: none), keeps the stock blur off below divisor
# 1 (mutant: run over the upsampled reflection) and the stock pipelines at 1 (mutant: the traced one at
# every divisor); the scene reads r_rt_water_scale, default 1, as the divisor it prepares with (mutants:
# the default 0.5, the divisor left at 1, divisor 1 passed).
wlo_kpins=0 wlo_kmut=0 wlo_bmut=0 wlo_metal=""
wlo_f=$rm_dir/rm_rtwater.metal
# a unit whose preprocessed text is that of the clean file's, which compiled first, is not compiled again (PERF8):
# a mutant of the reduced-size kernels changes nothing in the two other units
wlo_clean=${tmp:?}/wlo-clean
wlo_compile() { # <rm_rtwater.metal>: 0 when it compiles as the Makefile compiles rm_rtwater_lo.metal, rm_rtwater_rs.metal and itself
	rm -rf "${tmp:?}/wlo"
	mkdir -p "${tmp:?}/wlo"
	cp "$1" "${tmp:?}/wlo/rm_rtwater.metal"
	cp "$rm_dir/rm_rtwater_lo.metal" "$rm_dir/rm_rtwater_rs.metal" "${tmp:?}/wlo/"
	for wlo_u in rm_rtwater_lo rm_rtwater_rs rm_rtwater; do
		if xcrun -sdk macosx metal -E -P -I"$rm_dir" "${tmp:?}/wlo/$wlo_u.metal" > "${tmp:?}/wlo/$wlo_u.i" 2> /dev/null &&
			cmp -s "${tmp:?}/wlo/$wlo_u.i" "$wlo_clean/$wlo_u.i"; then
			continue
		fi
		xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "${tmp:?}/wlo/$wlo_u.metal" -o "${tmp:?}/wlo.air" \
			> "${tmp:?}/metal.out" 2>&1 || return 1
	done
}
if [ -n "$rtp_metal" ]; then
	if wlo_compile "$wlo_f"; then
		wlo_metal=1
		mv "${tmp:?}/wlo" "$wlo_clean"
	else
		cat "${tmp:?}/metal.out"
		bad "rm_rtwater_lo.metal or rm_rtwater.metal does not compile"
	fi
fi
wlo_in() { # <function> <regex> <text>: stdin with the regex's first match on each line of the function's body replaced
	awk -v fn="$1" -v from="$2" -v to="$3" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 } b { sub(from, to) } { print }'
}
wlo_macros() { # <file>: 0 when the stock unit's macros are the stock tokens and the lo unit's the traced size's
	awk 'BEGIN { want = "#ifndef RM_RTW_LO_TU|#define RM_RTW_PIC(out, gb) out|#define RM_RTW_OUT(pic, out) pic|#define RM_RTW_AT(p) p|#else" }
		/^#ifndef RM_RTW_LO_TU$/ { got = $0; n = 1; next }
		n && (n < 5) { got = got "|" $0; n++; if (n == 5) { if (got == want) ok++; n = 0 } }
		END { exit !(ok == 1) }' "$1" &&
		[ "$(grep -cxF '#define RM_RTW_PIC(out, gb) gb' "$1")" = 1 ] &&
		[ "$(grep -cxF '#define RM_RTW_OUT(pic, out) out' "$1")" = 1 ] &&
		[ "$(grep -cxF '#define RM_RTW_AT(p) rm_rtw_lo_src(p, lo.div, w, h)' "$1")" = 1 ] &&
		[ "$(grep -cE '^#define RM_RTW_(PIC|OUT|AT)\(' "$1")" = 6 ]
}
if [ ! -f "$rm_dir/rm_rtwater_lo.metal" ] || ! grep -qxF '#define RM_RTW_LO_TU 1' "$rm_dir/rm_rtwater_lo.metal" ||
	! grep -qxF '#include "rm_rtwater.metal"' "$rm_dir/rm_rtwater_lo.metal" ||
	! grep -qF 'src/client/refresh/metal/rm_rtwater_lo.air' Makefile; then
	bad "rm_rtwater_lo.metal does not compile the water's reduced-size kernels apart into ref_metal.metallib"
fi
# TASK25: the render stage's unit takes the lo unit's macros, without the kernels
if ! grep -qxF '#define RM_RTW_LO_TU 1' "$rm_dir/rm_rtwater_rs.metal" || ! grep -qxF '#define RM_RTW_RS_TU 1' "$rm_dir/rm_rtwater_rs.metal" ||
	! grep -qxF '#include "rm_rtwater.metal"' "$rm_dir/rm_rtwater_rs.metal" ||
	! grep -qF 'src/client/refresh/metal/rm_rtwater_rs.air' Makefile; then
	bad "rm_rtwater_rs.metal does not compile the water's render-stage fragments apart into ref_metal.metallib"
fi
if ! wlo_macros "$wlo_f"; then
	bad "rm_rtwater.metal: the stock unit's RM_RTW_PIC, RM_RTW_OUT and RM_RTW_AT are not the stock tokens, or the lo unit's not the traced size's"
else
	wlo_kpins=$((wlo_kpins + 1))
	if [ "$mskip" != 1 ]; then
	for m in stockat stockpic lopx lopic loout; do
		case $m in
			stockat) sed 's/^#define RM_RTW_AT(p) p$/#define RM_RTW_AT(p) (p \/ 2u)/' ;;
			stockpic) sed 's/^#define RM_RTW_PIC(out, gb) out$/#define RM_RTW_PIC(out, gb) gb/' ;;
			lopx) sed 's/^#define RM_RTW_AT(p) rm_rtw_lo_src(p, lo\.div, w, h)$/#define RM_RTW_AT(p) p/' ;;
			lopic) sed 's/^#define RM_RTW_PIC(out, gb) gb$/#define RM_RTW_PIC(out, gb) out/' ;;
			loout) sed 's/^#define RM_RTW_OUT(pic, out) out$/#define RM_RTW_OUT(pic, out) pic/' ;;
		esac < "$wlo_f" > "${tmp:?}/wlo-kernel.metal"
		if cmp -s "$wlo_f" "${tmp:?}/wlo-kernel.metal"; then
			bad "the water's macro mutant ($m) changed nothing"
		elif wlo_macros "${tmp:?}/wlo-kernel.metal"; then
			bad "the water's macro pin passes the mutant ($m)"
		else
			mtl_later "$rtp_metal" "the water's macro mutant ($m) does not compile, so it tests nothing" wlo_compile "${tmp:?}/wlo-kernel.metal"
		fi
	done
	fi
fi
# Every G-buffer read, the view test and the unprojection's centre in the three shared bodies take the
# traced pixel through RM_RTW_AT: once RM_RTW_AT(px) is taken out, px is left only as the declaration, the
# outputs' bounds, the list's packing and the outputs' writes, so a read added later is held too (mutants:
# a read added at the traced pixel, and the review's four reads moved there at once). TASK25: the bodies are
# rm_rtw_px_listed, rm_rtw_ss_px and rm_rtw_ws_px, and the three kernels hand them px.
wlo_atpx() { # <rm_rtwater.metal>: 0 when the three shared bodies and their kernels use px only through RM_RTW_AT, the bounds, the writes and the call
	awk '/^rm_rtw_(px_listed|ss_px|ws_px|compact|trace|trace_ws)\(/ { b = 1; nb++; at = 0; next }
		b && /^}/ { b = 0; if (!at) bad++; next }
		b {
			s = $0
			if (s ~ /(depth|normal|mat)\.read\([[:space:]]*px[[:space:]]*\)/) bad++
			at += gsub(/RM_RTW_AT\(px\)/, "", s)
			gsub(/uint2 px \[\[thread_position_in_grid\]\]/, "", s)
			at += gsub(/rm_rtw_(px_listed|ss_px|ws_px)\(RM_RTW_LO_A px,/, "", s)
			gsub(/const uint2 px = /, "", s)
			gsub(/px\.[xy] < RM_RTW_OUT\(/, "", s)
			gsub(/mtl_rtw_list_pack\(px\.x, px\.y\)/, "", s)
			if (s ~ /\.write\(/) sub(/, px\);$/, ");", s)
			if (s ~ /(^|[^A-Za-z0-9_])px([^A-Za-z0-9_]|$)/) bad++
		}
		END { exit !((nb == 6) && !bad) }' "$1"
}
if ! wlo_atpx "$wlo_f"; then
	bad "rm_rtwater.metal: a G-buffer read, the view test or the unprojection's centre in rm_rtw_px_listed, rm_rtw_ss_px or rm_rtw_ws_px is not at RM_RTW_AT(px)"
else
	wlo_kpins=$((wlo_kpins + 1))
	if [ "$mskip" != 1 ]; then
	for m in addread fourread; do
		case $m in
			addread) awk '/^rm_rtw_ws_px\(/ { b = 1 } b && /^}/ { b = 0 } { print }
				b && !d && /^\t\tm = mat\.read\(RM_RTW_AT\(px\)\)\.r;$/ { print "\t\tm |= mat.read(px).r;"; d = 1 }' ;;
			fourread) wlo_in rm_rtw_ss_px 'mat\\.read\\(RM_RTW_AT\\(px\\)\\)' 'mat.read(px)' |
				wlo_in rm_rtw_ss_px 'normal\\.read\\(RM_RTW_AT\\(px\\)\\)' 'normal.read(px)' |
				wlo_in rm_rtw_ws_px 'depth\\.read\\(RM_RTW_AT\\(px\\)\\)' 'depth.read(px)' |
				wlo_in rm_rtw_px_listed 'rm_rtw_in_view\\(v, RM_RTW_AT\\(px\\), w, h\\)' 'rm_rtw_in_view(v, px, w, h)' ;;
			*) cat ;;
		esac < "$wlo_f" > "${tmp:?}/wlo-kernel.metal"
		if cmp -s "$wlo_f" "${tmp:?}/wlo-kernel.metal"; then
			bad "the water's traced-pixel mutant ($m) changed nothing"
		elif wlo_atpx "${tmp:?}/wlo-kernel.metal"; then
			bad "the water's traced-pixel check passes the mutant ($m)"
		else
			mtl_later "$rtp_metal" "the water's traced-pixel mutant ($m) does not compile, so it tests nothing" wlo_compile "${tmp:?}/wlo-kernel.metal"
		fi
	done
	fi
fi
for pin in "rm_rtw_px_listed|listed = mtl_rtw_listed(mat.read(RM_RTW_AT(px)).r, marks);|matpx" \
	"rm_rtw_px_listed|if (rm_rtw_in_view(v, RM_RTW_AT(px), w, h) && (RM_RTW_AT(px).x < mat.get_width()) &&|viewpx" \
	"rm_rtw_px_listed|const int qx = int(RM_RTW_AT(px).x) + dx, qy = int(RM_RTW_AT(px).y) + dy;|dilatepx" \
	"rm_rtw_compact|else if ((px.x < RM_RTW_OUT(w, refl.get_width())) && (px.y < RM_RTW_OUT(h, refl.get_height())))|outpic" \
	"rm_rtw_compact|const uint w = RM_RTW_PIC(refl, mat).get_width(), h = RM_RTW_PIC(refl, mat).get_height();|picout" \
	"rm_rtw_ss_px|const float d = depth.read(RM_RTW_AT(px));|depthpx" \
	"rm_rtw_ss_px|const float2 pc = float2(RM_RTW_AT(px)) + 0.5f;|pcpx" \
	"rm_rtw_ss_px|m = mat.read(RM_RTW_AT(px)).r;|matpx" \
	"rm_rtw_ss_px|const float4 nn = normal.read(RM_RTW_AT(px));|normalpx" \
	"rm_rtw_trace|const uint w = RM_RTW_PIC(refl, depth).get_width(), h = RM_RTW_PIC(refl, depth).get_height();|picout" \
	"rm_rtw_ws_px|const float d = depth.read(RM_RTW_AT(px));|depthpx" \
	"rm_rtw_ws_px|const float2 pc = float2(RM_RTW_AT(px)) + 0.5f;|pcpx" \
	"rm_rtw_ws_px|const float4 nn = normal.read(RM_RTW_AT(px));|normalpx" \
	"rm_rtw_ws_px|m = mat.read(RM_RTW_AT(px)).r;|matpx" \
	"rm_rtw_trace_ws|const bool inside = live && (px.x < RM_RTW_OUT(w, refl.get_width())) && (px.y < RM_RTW_OUT(h, refl.get_height()));|outpic" \
	"rm_rtw_up|const uint tx[MTL_RTUP_TAPS] = { qx.lo0, qx.lo1, qx.lo0, qx.lo1 };|taporderx" \
	"rm_rtw_up|const uint ty[MTL_RTUP_TAPS] = { qy.lo0, qy.lo0, qy.lo1, qy.lo1 };|taporder" \
	"rm_rtw_up|const uint2 sp = rm_rtw_lo_src(tp, lo.div, fw, fh);|tapsrc" \
	"rm_rtw_up|in.ok[i] = (rm_rtw_lo_rok(own, rm_rtw_cls(tv[i].a)) && mtl_rtp_below1(ds) && mtl_rtp_above_half(ns.a)) ? 1 : 0;|everytap" \
	"rm_rtw_up|const uint own = mtl_rtw_is_water(m) ? MTL_RTW_CLASS_WATER : (MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS);|layer" \
	"rm_rtw_up|if (mtl_rtp_below1(d) && mtl_rtp_above_half(nn.a))|noskip" \
	"rm_rtw_up|in = mtl_rtup_own(in);|noown" \
	"rm_rtw_up|o = mtl_rtup_weights(in, lo.div);|weights1" \
	"rm_rtw_up|fb = o.fallback ? 1u : 0u;|nocount" \
	"rm_rtw_up|else if (!(own & MTL_RTW_CLASS_TRANS))|nonwater" \
	"rm_rtw_up|wd = (own & MTL_RTW_CLASS_TRANS) ? mtl_rtup_value(o, tw[0], tw[1], tw[2], tw[3], 0.0f) : 0.0f;|nodist" \
	"rm_rtw_denoise_lo|dn = ok ? rm_rtw_lo_dist(v, depth, wdist, uint2(q), rm_rtw_lo_src(uint2(q), lo.div, fw, fh), cn) : dc;|distpx" \
	"rm_rtw_denoise_lo|wt = mtl_rtd_rweight(dx, dy, dc, dn, ok);|rdepth" \
	"rm_rtw_lo_rok|((cn & MTL_RTW_CLASS_TRANS) == (cc & MTL_RTW_CLASS_TRANS));|rlayer"; do
	# three fields: the function (the first), the call, its mutants (the last); a call may hold "|"
	kn=${pin%%|*} rest=${pin#*|}
	kc=${rest%|*} kms=${rest##*|}
	if ! sunlo_pin "$wlo_f" "$kn" "$kc"; then
		bad "rm_rtwater.metal: $kn does not hold $kc"
		continue
	fi
	wlo_kpins=$((wlo_kpins + 1))
	# shellcheck disable=SC2086 # kms is a word list
	if [ "$mskip" != 1 ]; then
	for m in $kms; do
		case $m in
			matpx) wlo_in "$kn" 'mat\\.read\\(RM_RTW_AT\\(px\\)\\)' 'mat.read(px)' ;;
			dilatepx) wlo_in "$kn" 'int\\(RM_RTW_AT\\(px\\)\\.x\\) \\+ dx' 'int(px.x) + dx' ;;
			outpic) wlo_in "$kn" 'px\\.x < RM_RTW_OUT\\(w, refl\\.get_width\\(\\)\\)' 'px.x < w' ;;
			picout) wlo_in "$kn" 'const uint w = RM_RTW_PIC\\(refl, [a-z]+\\)\\.get_width\\(\\)' 'const uint w = refl.get_width()' ;;
			depthpx) wlo_in "$kn" 'depth\\.read\\(RM_RTW_AT\\(px\\)\\)' 'depth.read(px)' ;;
			pcpx) wlo_in "$kn" 'float2\\(RM_RTW_AT\\(px\\)\\)' 'float2(px)' ;;
			normalpx) wlo_in "$kn" 'normal\\.read\\(RM_RTW_AT\\(px\\)\\)' 'normal.read(px)' ;;
			viewpx) wlo_in "$kn" 'rm_rtw_in_view\\(v, RM_RTW_AT\\(px\\), w, h\\)' 'rm_rtw_in_view(v, px, w, h)' ;;
			taporderx) sed 's/{ qx\.lo0, qx\.lo1, qx\.lo0, qx\.lo1 }/{ qx.lo0, qx.lo0, qx.lo1, qx.lo1 }/' ;;
			taporder) sed 's/{ qy\.lo0, qy\.lo0, qy\.lo1, qy\.lo1 }/{ qy.lo0, qy.lo1, qy.lo0, qy.lo1 }/' ;;
			tapsrc) sed 's/const uint2 sp = rm_rtw_lo_src(tp, lo\.div, fw, fh);/const uint2 sp = tp;/' ;;
			everytap) sed 's/in\.ok\[i\] = (rm_rtw_lo_rok(own, rm_rtw_cls(tv\[i\]\.a)) \&\& mtl_rtp_below1(ds)/in.ok[i] = (mtl_rtp_below1(ds)/' ;;
			layer) sed 's/const uint own = mtl_rtw_is_water(m) ? MTL_RTW_CLASS_WATER : (MTL_RTW_CLASS_WATER | MTL_RTW_CLASS_TRANS);/const uint own = MTL_RTW_CLASS_WATER;/' ;;
			noskip) wlo_in "$kn" 'if \\(mtl_rtp_below1\\(d\\) && mtl_rtp_above_half\\(nn\\.a\\)\\)' 'if (mtl_rtp_below1(d))' ;;
			weights1) sed 's/o = mtl_rtup_weights(in, lo\.div);/o = mtl_rtup_weights(in, 1u);/' ;;
			noown) awk '/^rm_rtw_up\(/ { b = 1 } b && /^}/ { b = 0 } b && /^[[:space:]]+in = mtl_rtup_own\(in\);$/ { next } { print }' ;;
			nocount) wlo_in "$kn" 'fb = o\\.fallback \\? 1u : 0u;' 'fb = o.fallback ? 0u : 0u;' ;;
			nonwater) sed 's/else if (!(own & MTL_RTW_CLASS_TRANS))$/else/' ;;
			nodist) sed 's/wd = (own & MTL_RTW_CLASS_TRANS) ? mtl_rtup_value(o, tw\[0\], tw\[1\], tw\[2\], tw\[3\], 0\.0f) : 0\.0f;/wd = 0.0f;/' ;;
			distpx) sed 's/rm_rtw_lo_src(uint2(q), lo\.div, fw, fh), cn) : dc;/uint2(q), cn) : dc;/' ;;
			rdepth) wlo_in "$kn" 'mtl_rtd_rweight\\(dx, dy, dc, dn, ok\\)' 'mtl_rtd_rweight(dx, dy, dc, dc, ok)' ;;
			rlayer) wlo_in "$kn" '\\(\\(cn & MTL_RTW_CLASS_TRANS\\) == \\(cc & MTL_RTW_CLASS_TRANS\\)\\)' 'true' ;;
			# a mutant named with no edit is the file unchanged, so "changed nothing" catches it
			*) cat ;;
		esac < "$wlo_f" > "${tmp:?}/wlo-kernel.metal"
		if cmp -s "$wlo_f" "${tmp:?}/wlo-kernel.metal"; then
			bad "the water's reduced-size kernel mutant ($m of $kn) changed nothing"
		elif sunlo_pin "${tmp:?}/wlo-kernel.metal" "$kn" "$kc"; then
			bad "the water's reduced-size kernel pin passes the mutant ($m of $kn)"
		else
			mtl_later "$rtp_metal" "the water's reduced-size kernel mutant ($m of $kn) does not compile, so it tests nothing" wlo_compile "${tmp:?}/wlo-kernel.metal"
		fi
	done
	fi
done
# the blur's class test is rm_rtwdenoise.metal's rm_rtd_rok, word for word
wlo_rok() { # <file> <function>: the function's return statement, whitespace squeezed onto one line
	awk -v fn="$2" '$0 ~ "^" fn "\\(" { b = 1 } b && /^}/ { b = 0 } b && /return/ { r = 1 } b && r { print } b && /;$/ { r = 0 }' "$1" |
		tr '\n\t' '  ' | tr -s ' '
}
if [ -z "$(wlo_rok "$wlo_f" rm_rtw_lo_rok)" ] ||
	[ "$(wlo_rok "$wlo_f" rm_rtw_lo_rok)" != "$(wlo_rok "$rm_dir/rm_rtwdenoise.metal" rm_rtd_rok)" ]; then
	bad "rm_rtwater.metal: rm_rtw_lo_rok is not rm_rtwdenoise.metal's rm_rtd_rok"
fi
mtl_wait
wlo_kmut=$((wlo_kmut + ml_ok))
# the back end and the scene
wlo_b=$rm_dir/rmb_rtwater.m wlo_s=$rm_dir/rm_rtwaterscene.c
wlo_ln='const unsigned long ln = (div > 1) ? (unsigned long)mtl_rtup_size((unsigned)w, div) * mtl_rtup_size((unsigned)h, div) :'
wlo_back() { # <rmb_rtwater.m>: 0 when the list and the dispatches are at the traced size below divisor 1, the upsample behind a barrier, the stock pipelines and blur at 1
	grep -qF "$wlo_ln" "$1" &&
		grep -qF 'RMB_RTW_SET(list, ws ? [rmb_device newBufferWithLength:ln * sizeof(uint32_t)' "$1" &&
		grep -qF 'list_cap = list ? ln : 0;' "$1" && grep -qF '(!ws || (list && (list_cap == ln))))' "$1" &&
		grep -qF 'if (ws && (!list || (list_cap != ((prep_div > 1) ? t_refl_lo.width * t_refl_lo.height : w * h)) || !marked ||' "$1" &&
		grep -qF '[ce setComputePipelineState:((prep_div > 1) ? trace_lo_pipe : trace_pipe)];' "$1" &&
		grep -qF '[ce setComputePipelineState:(lo ? compact_lo_pipe : compact_pipe)];' "$1" &&
		grep -qF '[ce setComputePipelineState:(lo ? trace_ws_lo_pipe : trace_ws_pipe)];' "$1" &&
		[ "$(grep -cF '[ce dispatchThreads:MTLSizeMake(t_refl_lo.width, t_refl_lo.height, 1)' "$1")" = 2 ] &&
		awk 'index($0, "rmb_rtw_lo_up(") == 1 { b = 1 } b && /^}/ { b = 0 }
			b && /\[ce memoryBarrierWithScope:MTLBarrierScopeTextures\];/ && !s { f = 1 }
			b && /^[[:space:]]+if \(blur\)$/ { s = 1 }
			END { exit !f }' "$1" &&
		grep -qF 'blurred = (prep_div > 1) ? 0 : rmb_rtw_blur(cmd, depth, w, h);' "$1" &&
		grep -qF '_Static_assert(sizeof(rmb_rtw_lo_t) == 16,' "$1" && grep -qF '_Static_assert(sizeof(rm_rtw_view_t) == 288,' "$1" &&
		[ "$(grep -oE '@"rm_rtw_(trace_lo|trace_ws_lo|compact_lo|denoise_lo|up)"' "$1" | sort -u | wc -l | tr -d ' ')" = 5 ]
}
wlo_scene() { # <rm_rtwaterscene.c>: 0 when the scene reads r_rt_water_scale, default 1, as the divisor it prepares with
	grep -qF 'r_rt_water_scale = ri.Cvar_Get("r_rt_water_scale", "1", CVAR_ARCHIVE);' "$1" &&
		grep -qF 'div = mtl_rtup_div(RM_Effect(r_rt_water_scale));' "$1" &&
		grep -qF '!rmb_rtw_prepare((unsigned long)w, (unsigned long)h, ws, div))' "$1"
}
if ! wlo_back "$wlo_b"; then
	bad "rmb_rtwater.m does not size the list or dispatch at the traced size, upsample behind a barrier, keep the stock pipelines and blur at 1, or make the five pipelines"
elif ! wlo_scene "$wlo_s"; then
	bad "rm_rtwaterscene.c does not read r_rt_water_scale (default 1) as the reflections' divisor"
else
	if [ "$mskip" != 1 ]; then
	for m in listrender tracelist compactrender nobarrier stockblur stockpipe; do
		case $m in
			listrender) sed 's/(div > 1) ? (unsigned long)mtl_rtup_size((unsigned)w, div) \* mtl_rtup_size((unsigned)h, div) :/(div > 1) ? w * h :/' ;;
			tracelist) sed 's/(list_cap != ((prep_div > 1) ? t_refl_lo\.width \* t_refl_lo\.height : w \* h))/(list_cap != w * h)/' ;;
			compactrender) awk '/^rmb_rtw_trace_ws\(/ { b = 1 } b && /^}/ { b = 0 }
				b && /\[ce dispatchThreads:MTLSizeMake\(t_refl_lo\.width, t_refl_lo\.height, 1\)/ { sub(/t_refl_lo\.width, t_refl_lo\.height/, "w, h") } { print }' ;;
			nobarrier) awk 'index($0, "rmb_rtw_lo_up(") == 1 { b = 1 } b && /^}/ { b = 0 }
				b && !d && /\[ce memoryBarrierWithScope:MTLBarrierScopeTextures\];/ { d = 1; next } { print }' ;;
			stockblur) sed 's/blurred = (prep_div > 1) ? 0 : rmb_rtw_blur(cmd, depth, w, h);/blurred = rmb_rtw_blur(cmd, depth, w, h);/' ;;
			stockpipe) sed 's/\[ce setComputePipelineState:((prep_div > 1) ? trace_lo_pipe : trace_pipe)\];/[ce setComputePipelineState:trace_lo_pipe];/' ;;
		esac < "$wlo_b" > "${tmp:?}/wlo-back.m"
		if cmp -s "$wlo_b" "${tmp:?}/wlo-back.m" || wlo_back "${tmp:?}/wlo-back.m"; then
			bad "the water's back-end pin passes the mutant ($m)"
		else
			wlo_bmut=$((wlo_bmut + 1))
		fi
	done
	fi
	if [ "$mskip" != 1 ]; then
	for m in default nodiv prep1; do
		case $m in
			default) sed 's/ri\.Cvar_Get("r_rt_water_scale", "1", CVAR_ARCHIVE)/ri.Cvar_Get("r_rt_water_scale", "0.5", CVAR_ARCHIVE)/' ;;
			nodiv) sed 's/div = mtl_rtup_div(RM_Effect(r_rt_water_scale));/div = 1;/' ;;
			prep1) sed 's/(unsigned long)h, ws, div))/(unsigned long)h, ws, 1u))/' ;;
		esac < "$wlo_s" > "${tmp:?}/wlo-scene.c"
		if cmp -s "$wlo_s" "${tmp:?}/wlo-scene.c" || wlo_scene "${tmp:?}/wlo-scene.c"; then
			bad "the water's scene pin passes the mutant ($m)"
		else
			wlo_bmut=$((wlo_bmut + 1))
		fi
	done
	fi
fi
seg 7.88 "; water at its scale $wlo_kpins kernel pins with $wlo_kmut kernel mutants${wlo_metal:+ compiled and} refused, $wlo_bmut back-end and scene mutants refused"

# TASK126 slice 6: AO's upsample fallback counted with no pixel changed, the r_rt_stats 1 upsample lines
# wired, and the line on a device without ray tracing.
# - mtl_rtao_up_fallback (common/mtl_rtao_math.h) against rm_rtao_test's test_up_fallback, built with the
#   header given included first (its guard keeps the real one out): two mutants, the surface test and the
#   weight test dropped, each of which must compile and fail it.
# - the double-count invariant's rule for the sun at any scale (rm_rtsun_test's test_no_double_count, design
#   section 5): one mutant of common/mtl_rtsun_math.h, a little of the term at visibility 0. Its upsample's
#   half (test_up_no_double_count, review round 1): one mutant of common/mtl_rtup_math.h, an empty pixel
#   taken as visibility 1, which must fail that test with its FAIL line.
# - rm_rtao_upsample: the fallback taken right after mtl_rtao_up_ao, in the branch that reads the traced
#   pixels' surfaces; the count at the kernel's end, in word 7; and fell named on those three lines alone,
#   so nothing the kernel writes can read it. Six mutants, each refused and compiled with xcrun metal:
#   counted in the fast path too, inverted, never counted, the word moved, the sum not taken, and the AO
#   made to read the count.
# - rmb_rtao.m reads the eighth word with the divisor and traced size: three mutants.
# - each scaled effect's scene hands every stats slot to RM_RT_UpFrame; rm_rtscene.c prints the size-change
#   line and the summary's totals under r_rt_stats 1 and starts the totals again with the map: three mutants.
# - rm_rtg_scales_format against rm_rtgate_test (the device test dropped) and its call in rm_main.c
#   (dropped): two mutants.
aofb_mut=0 aofb_pins=0 aofb_metal=""
aofb_build() { # <mtl_rtao_math.h>: 0 when rm_rtao_test builds with mtl_shader_math.h and that header included first
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags -include "$rm_dir/common/mtl_shader_math.h" -include "$1" '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "${tmp:?}/aofb_t" tests/metal/rm_rtao_test.c \
		"$rm_dir/rm_rtao.c" "$rm_dir/rm_rtshadow.c" "$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" \
		"$rm_dir/common/mtl_ring.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1
}
if ! aofb_build "$rm_dir/common/mtl_rtao_math.h" || ! "${tmp:?}/aofb_t" > "${tmp:?}/out" 2>&1; then
	cat "${tmp:?}/cc.out" "${tmp:?}/out"
	bad "tests/metal/rm_rtao_test.c fails with common/mtl_rtao_math.h included first"
fi
if [ "$mskip" != 1 ]; then
for m in fbsame fbweight; do
	case $m in
		fbsame) sed 's/if (u\.world\[i\] && u\.same\[i\] && (u\.w\[i\] > 0\.0f))/if (u.world[i] \&\& (u.w[i] > 0.0f))/' ;;
		fbweight) sed 's/if (u\.world\[i\] && u\.same\[i\] && (u\.w\[i\] > 0\.0f))/if (u.world[i] \&\& u.same[i])/' ;;
	esac < "$rm_dir/common/mtl_rtao_math.h" > "${tmp:?}/aofb_math.h"
	if cmp -s "$rm_dir/common/mtl_rtao_math.h" "${tmp:?}/aofb_math.h"; then
		bad "the AO fallback mutant ($m) changed nothing"
	elif ! aofb_build "${tmp:?}/aofb_math.h"; then
		cat "${tmp:?}/cc.out"
		bad "the AO fallback mutant ($m) does not compile, so it tests nothing"
	elif "${tmp:?}/aofb_t" > "${tmp:?}/out" 2>&1; then
		bad "tests/metal/rm_rtao_test.c passes the AO fallback mutant ($m)"
	elif ! grep -q '^FAIL ' "${tmp:?}/out"; then
		bad "tests/metal/rm_rtao_test.c fails the AO fallback mutant ($m) without a FAIL line"
	else
		aofb_mut=$((aofb_mut + 1))
	fi
done
fi
# the double-count invariant's rule for the sun (rm_rtsun_test's test_no_double_count): a mutant that adds a
# little of the term at visibility 0 must compile and fail it
sed 's/const float k = vis \* ndotl;/const float k = (vis + 0.001f) * ndotl;/' "$rm_dir/common/mtl_rtsun_math.h" \
	> "${tmp:?}/aofb_sun.h"
# shellcheck disable=SC2086 # flags is a word list
if cmp -s "$rm_dir/common/mtl_rtsun_math.h" "${tmp:?}/aofb_sun.h"; then
	bad "the sun's double-count mutant changed nothing"
elif ! cco $flags -I"$rm_dir/common" -include "$rm_dir/common/mtl_shader_math.h" -include "${tmp:?}/aofb_sun.h" '-DYQ2OSTYPE="host"' \
	'-DYQ2ARCH="host"' -o "${tmp:?}/aofb_s" tests/metal/rm_rtsun_test.c "$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtshadow.c" \
	"$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
	"$rm_dir/rm_rttemporal.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "the sun's double-count mutant does not compile, so it tests nothing"
elif "${tmp:?}/aofb_s" > "${tmp:?}/out" 2>&1 || ! grep -q 'test_no_double_count\|rm_rtsun_test.c:' "${tmp:?}/out"; then
	bad "tests/metal/rm_rtsun_test.c passes the sun's double-count mutant"
else
	aofb_mut=$((aofb_mut + 1))
fi
# the upsample's half (test_up_no_double_count): an empty pixel taken as visibility 1 must compile and fail it
sed 's/^		return neutral;$/		return neutral + 1.0f;/' "$rm_dir/common/mtl_rtup_math.h" > "${tmp:?}/aofb_up.h"
# shellcheck disable=SC2086 # flags is a word list
if cmp -s "$rm_dir/common/mtl_rtup_math.h" "${tmp:?}/aofb_up.h"; then
	bad "the sun upsample's double-count mutant changed nothing"
elif ! cco $flags -I"$rm_dir/common" -include "$rm_dir/common/mtl_shader_math.h" -include "${tmp:?}/aofb_up.h" '-DYQ2OSTYPE="host"' \
	'-DYQ2ARCH="host"' -o "${tmp:?}/aofb_s" tests/metal/rm_rtsun_test.c "$rm_dir/rm_rtsun.c" "$rm_dir/rm_rtshadow.c" \
	"$rm_dir/rm_rt.c" "$rm_dir/rm_pure.c" "$rm_dir/common/mtl_matrix.c" "$rm_dir/common/mtl_ring.c" \
	"$rm_dir/rm_rttemporal.c" src/common/shared/shared.c -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "the sun upsample's double-count mutant does not compile, so it tests nothing"
elif "${tmp:?}/aofb_s" > "${tmp:?}/out" 2>&1 || ! grep -q '^FAIL tests/metal/rm_rtsun_test\.c:[0-9]*: ok_empty$' "${tmp:?}/out"; then
	bad "tests/metal/rm_rtsun_test.c passes the sun upsample's double-count mutant (an empty pixel at visibility 1)"
else
	aofb_mut=$((aofb_mut + 1))
fi
aofb_k=$rm_dir/rm_rtao.metal
aofb_kernel() { # <rm_rtao.metal>: 0 when rm_rtao_upsample takes, counts and isolates the fallback as pinned
	awk '/^rm_rtao_upsample\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$1" > "${tmp:?}/aofb_body"
	awk 'prev ~ /^\t\t\t\tao = mtl_rtao_up_ao\(u\);$/ && $0 ~ /^\t\t\t\tfell = mtl_rtao_up_fallback\(u\) \? 1u : 0u;$/ { f = 1 }
		{ prev = $0 } END { exit !f }' "${tmp:?}/aofb_body" &&
		[ "$(grep -cxF '	rm_rtao_count_fallbacks(counts, fell);' "${tmp:?}/aofb_body")" = 1 ] &&
		[ "$(grep -c '[^a-z_]fell[^a-z_]' "${tmp:?}/aofb_body")" = 3 ] &&
		grep -qx '	uint fell = 0;   /\* TASK126 slice 6: 1 where the AO fell back, for the count alone \*/' "${tmp:?}/aofb_body" &&
		grep -qxF '#define RM_RTAO_C_FALLBACKS 7' "$1" &&
		awk '/^rm_rtao_count_fallbacks\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$1" | tr -s ' \t' '  ' |
		grep -qF 'const uint c_fb = simd_sum(fell);' &&
		awk '/^rm_rtao_count_fallbacks\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$1" | tr -s ' \t' '  ' |
		grep -qF 'atomic_fetch_add_explicit(&counts[RM_RTAO_C_FALLBACKS], c_fb, memory_order_relaxed);'
}
aofb_compile() { # <rm_rtao.metal>: 0 when it compiles as the Makefile compiles it
	xcrun -sdk macosx metal "$mtl_math" -c -I"$rm_dir" "$1" -o "${tmp:?}/aofb.air" > "${tmp:?}/metal.out" 2>&1
}
if ! aofb_kernel "$aofb_k"; then
	bad "rm_rtao.metal: rm_rtao_upsample does not take, count and isolate the fallback as pinned"
else
	aofb_pins=$((aofb_pins + 1))
	if [ -n "$rtp_metal" ]; then
		if aofb_compile "$aofb_k"; then
			aofb_metal=1
		else
			cat "${tmp:?}/metal.out"
			bad "rm_rtao.metal does not compile"
		fi
	fi
	if [ "$mskip" != 1 ]; then
	for m in fbfast fbinv fbnone fbword fbsum fbpixel; do
		case $m in
			fbfast) sed 's/^				ao = u\.ao\[0\];$/				ao = u.ao[0]; fell = 1u;/' ;;
			fbinv) sed 's/fell = mtl_rtao_up_fallback(u) ? 1u : 0u;/fell = mtl_rtao_up_fallback(u) ? 0u : 1u;/' ;;
			fbnone) sed 's/rm_rtao_count_fallbacks(counts, fell);/rm_rtao_count_fallbacks(counts, 0u);/' ;;
			fbword) sed 's/^#define RM_RTAO_C_FALLBACKS 7$/#define RM_RTAO_C_FALLBACKS 6/' ;;
			fbsum) sed 's/const uint c_fb = simd_sum(fell);/const uint c_fb = fell;/' ;;
			fbpixel) awk '/^rm_rtao_upsample\(/ { b = 1 } b && /^}/ { b = 0 }
				b { sub(/^\tao = rint\(ao \* 255\.0f\) \/ 255\.0f;$/, "\tao = fell ? 1.0f : rint(ao * 255.0f) / 255.0f;") } { print }' ;;
		esac < "$aofb_k" > "${tmp:?}/aofb.metal"
		if cmp -s "$aofb_k" "${tmp:?}/aofb.metal"; then
			bad "the AO count's kernel mutant ($m) changed nothing"
		elif aofb_kernel "${tmp:?}/aofb.metal"; then
			bad "the AO count's kernel pin passes the mutant ($m)"
		else
			mtl_later "$rtp_metal" "the AO count's kernel mutant ($m) does not compile, so it tests nothing" aofb_compile "${tmp:?}/aofb.metal"
		fi
	done
	mtl_wait
	aofb_mut=$((aofb_mut + ml_ok))
	fi
fi
aofb_back() { # <rmb_rtao.m>: 0 when the back end reads the eighth word with the divisor and the traced size (and TASK246's ninth, RT7's rejected, when counted)
	grep -qxF '#define RMB_RTAO_COUNTS 9       /* traced, occluded, at the floor, up, up and occluded, rays, hits, fallbacks, RT7'"'"'s rejected (rm_rtao.metal) */' "$1" &&
		grep -qxF '		s->fallbacks = c[7];' "$1" &&
		grep -qxF '		s->rejected = slot_counted[k] ? c[8] : 0;' "$1" &&
		grep -qxF '		slot_div[slot] = (view.div > 1) ? view.div : 1u;' "$1" &&
		grep -qxF '		slot_tw[slot] = (view.div > 1) ? (unsigned long)t_ao_lo.width : (unsigned long)w;' "$1"
}
if ! aofb_back "$rm_dir/rmb_rtao.m"; then
	bad "rmb_rtao.m does not read the AO's fallbacks with its divisor and traced size"
else
	aofb_pins=$((aofb_pins + 1))
	if [ "$mskip" != 1 ]; then
	for m in counts8 word6 rej7 div1; do
		case $m in
			counts8) sed 's/^#define RMB_RTAO_COUNTS 9 /#define RMB_RTAO_COUNTS 8 /' ;;
			rej7) sed 's/s->rejected = slot_counted\[k\] ? c\[8\] : 0;/s->rejected = slot_counted[k] ? c[7] : 0;/' ;;
			word6) sed 's/s->fallbacks = c\[7\];/s->fallbacks = c[6];/' ;;
			div1) sed 's/slot_div\[slot\] = (view\.div > 1) ? view\.div : 1u;/slot_div[slot] = 1u;/' ;;
		esac < "$rm_dir/rmb_rtao.m" > "${tmp:?}/aofb.m"
		if cmp -s "$rm_dir/rmb_rtao.m" "${tmp:?}/aofb.m" || aofb_back "${tmp:?}/aofb.m"; then
			bad "the AO back end's pin passes the mutant ($m)"
		else
			aofb_mut=$((aofb_mut + 1))
		fi
	done
	fi
fi
aofb_scenes() { # <rm_rtsunscene.c> <rm_rtscene.c>: 0 when every scaled effect's stats reach the lines
	for e in "$1:SUN" "$rm_dir/rm_rtshadowscene.c:SHADOWS" "$rm_dir/rm_rtaoscene.c:AO" "$rm_dir/rm_rtwaterscene.c:WATER"; do
		[ "$(grep -cF "RM_RT_UpFrame(RM_RT_UP_${e##*:}, st[i].frame, st[i].div, st[i].tw, st[i].th, st[i].w, st[i].h, st[i].fallbacks);" \
			"${e%:*}")" = 1 ] || return 1
	done
	[ "$(grep -cxF '	RM_RT_UpMap();' "$2")" = 2 ] &&
		awk '/^RM_RT_UpFrame\(/ { b = 1 } b && /^}/ { b = 0 } b { print }' "$2" | tr '\n\t' '  ' | tr -s ' ' |
			grep -qF 'if (rm_rtt_up_frame(&rt_up[effect], frame, div, tw, th, w * h, fallbacks) && r_rt_stats && (r_rt_stats->value >= 1) &&' &&
		grep -qF 'for (k = 0; (k < RM_RT_UP_N) && r_rt_stats && (r_rt_stats->value >= 1); k++)' "$2" &&
		grep -qF 'if (rm_rtt_up_total_format(rt_map, rt_up_name[k], &rt_up[k], line, sizeof(line)))' "$2"
}
if ! aofb_scenes "$rm_dir/rm_rtsunscene.c" "$rm_dir/rm_rtscene.c"; then
	bad "a scaled effect's stats do not reach RM_RT_UpFrame, or rm_rtscene.c does not print or restart the totals"
else
	aofb_pins=$((aofb_pins + 1))
	sed '/RM_RT_UpFrame(RM_RT_UP_SUN, /d' "$rm_dir/rm_rtsunscene.c" > "${tmp:?}/aofb_sun.c"
	if cmp -s "$rm_dir/rm_rtsunscene.c" "${tmp:?}/aofb_sun.c" || aofb_scenes "${tmp:?}/aofb_sun.c" "$rm_dir/rm_rtscene.c"; then
		bad "the upsample lines' pin passes the mutant (the sun's call dropped)"
	else
		aofb_mut=$((aofb_mut + 1))
	fi
	if [ "$mskip" != 1 ]; then
	for m in nomap stats2; do
		case $m in
			nomap) awk '/^RM_RT_Summary\(/ { b = 1 } b && /^}/ { b = 0 } !(b && $0 == "\tRM_RT_UpMap();") { print }' ;;
			stats2) sed 's/^		(r_rt_stats->value >= 1) &&$/		(r_rt_stats->value >= 2) \&\&/' ;;
		esac < "$rm_dir/rm_rtscene.c" > "${tmp:?}/aofb_scene.c"
		if cmp -s "$rm_dir/rm_rtscene.c" "${tmp:?}/aofb_scene.c" || aofb_scenes "$rm_dir/rm_rtsunscene.c" "${tmp:?}/aofb_scene.c"; then
			bad "the upsample lines' pin passes the mutant ($m)"
		else
			aofb_mut=$((aofb_mut + 1))
		fi
	done
	fi
fi
# the device line: the gate's test against a mutant that prints it on every device, and its call in rm_main.c
sed 's/^	if (rm_rtg_traces(g))$/	if (0 \&\& rm_rtg_traces(g))/' "$rm_dir/rm_rtgate.c" > "${tmp:?}/aofb_rtgate.c"
# shellcheck disable=SC2086 # flags is a word list
if cmp -s "$rm_dir/rm_rtgate.c" "${tmp:?}/aofb_rtgate.c"; then
	bad "the device line's mutant (the device test dropped) changed nothing"
elif ! cco $flags $fxhost -I"$rm_dir" -o "${tmp:?}/aofb_g" tests/metal/rm_rtgate_test.c "${tmp:?}/aofb_rtgate.c" \
	"$rm_dir/rm_rtfx.c" -lm > "${tmp:?}/cc.out" 2>&1; then
	cat "${tmp:?}/cc.out"
	bad "the device line's mutant does not compile, so it tests nothing"
elif "${tmp:?}/aofb_g" > "${tmp:?}/out" 2>&1; then
	bad "tests/metal/rm_rtgate_test.c passes the device line's mutant (the device test dropped)"
else
	aofb_mut=$((aofb_mut + 1))
fi
aofb_main() { # <rm_main.c>: 0 when the device line is printed right after the gate's
	awk 'p2 ~ /rm_rtg_format\(&rm_rtg, line, sizeof\(line\)\);$/ && p1 ~ /R_Printf\(PRINT_ALL, "%s\\n", line\);$/ { g = NR }
		g && (NR > g) && (NR <= g + 4) && /^\tif \(rm_rtg_scales_format\(&rm_rtg, line, sizeof\(line\)\)\)$/ { f = 1 }
		{ p2 = p1; p1 = $0 } END { exit !f }' "$1"
}
if ! aofb_main "$rm_dir/rm_main.c"; then
	bad "rm_main.c does not print the device line after the gate's"
else
	aofb_pins=$((aofb_pins + 1))
	sed 's/^	if (rm_rtg_scales_format(&rm_rtg, line, sizeof(line)))$/	if (0)/' "$rm_dir/rm_main.c" > "${tmp:?}/aofb_main.c"
	if cmp -s "$rm_dir/rm_main.c" "${tmp:?}/aofb_main.c" || aofb_main "${tmp:?}/aofb_main.c"; then
		bad "the device line's pin passes the mutant (its call dropped)"
	else
		aofb_mut=$((aofb_mut + 1))
	fi
fi
seg 7.89 "; AO's fallback count and the upsample lines $aofb_pins pins with $aofb_mut mutants${aofb_metal:+ compiled and} refused"

# TASK110 slice 3a: the image-quality program's renderer outputs (docs/runbook/TASK110.md). The
# decisions are host-tested by tests/metal/rm_iqout_test.c: the region view's class of a pixel and the
# levels (common/mtl_iq_math.h), which draws mark the stencil and the forward codes (rm_gbuf.c,
# r_rt_gbuffer_show 7 and 8), the linear depth view's code (common/mtl_iq_math.h) and RT7's converged
# reference (rm_rttemporal.c). Then mutants of those files, each target found exactly once in its file,
# each must build and be refused by the test's own case ("FAIL <case>" on its own line). Then the
# wiring, pinned as text (each line once): the 3D draw's depth-stencil state through rmb_gbuf_region_ds,
# the reference's view and the denoisers' switch in the scene, and every denoiser gated on it.
iq_cp() { # <dir>: a copy of the test and the files it builds from, laid out as the test includes them
	rm -rf "${1:?}"
	mkdir -p "$1/src/client/refresh" "$1/src/common" "$1/tests/metal"
	cp -R "$rm_dir" "$1/src/client/refresh/"
	cp -R src/client/refresh/constants "$1/src/client/refresh/"
	cp -R src/common/shared src/common/header "$1/src/common/"
	cp tests/metal/rm_iqout_test.c "$1/tests/metal/"
}
iq_sub() { # <file> <old> <new>: the file with the first <old> replaced by <new>, on stdout
	awk -v o="$2" -v n="$3" '!done && (i = index($0, o)) { $0 = substr($0, 1, i - 1) n substr($0, i + length(o)); done = 1 } { print }' "$1"
}
iq_run() { # <tree>: 0 when the tree's test builds and passes; its output in iq.out
	# shellcheck disable=SC2086 # flags is a word list
	cco $flags '-DYQ2OSTYPE="host"' '-DYQ2ARCH="host"' -o "$1/t" "$1/tests/metal/rm_iqout_test.c" \
		"$1/$rm_dir/rm_gbuf.c" "$1/$rm_dir/rm_pure.c" "$1/$rm_dir/common/mtl_matrix.c" "$1/$rm_dir/common/mtl_ring.c" \
		"$1/$rm_dir/rm_rttemporal.c" "$1/src/common/shared/shared.c" -lm > "${tmp:?}/cc.out" 2>&1 || return 2
	UBSAN_OPTIONS=print_stacktrace=1 "$1/t" > "${tmp:?}/iq.out" 2>&1
}
iq="" iq_mutants=0
iq_cp "${tmp:?}/iq"
if iq_run "${tmp:?}/iq"; then
	iq=$(tail -n 1 "${tmp:?}/iq.out" | sed 's/^rm_iqout_test: //')
	case $iq in *", 0 failed") ;; *) bad "tests/metal/rm_iqout_test.c printed no result line"; iq="";; esac
else
	cat "${tmp:?}/cc.out" "${tmp:?}/iq.out"
	bad "tests/metal/rm_iqout_test.c fails on the real files"
fi
if [ "$mskip" != 1 ]; then
for m in weapon water forward lowbits matrange level levelrange refshow refpath refpass refshadow refcode refshift \
	fwdentity fwdsurface showmax dnone dneg dfinite dnegq dformula dunit dround dmax dbytes refon refalpha refa0 \
	refview refdenoise refdef; do
	case $m in
		weapon) f=common/mtl_iq_math.h o='if (f == MTL_IQ_FWD_WEAPON)' n='if (f == MTL_IQ_FWD_WEAPON + 9u)' want=region-weapon ;;
		water) f=common/mtl_iq_math.h o='if (f == MTL_IQ_FWD_WATER)' n='if (f == MTL_IQ_FWD_WATER + 9u)' want=region-water ;;
		forward) f=common/mtl_iq_math.h o='if (f == MTL_IQ_FWD_OTHER)' n='if (f == MTL_IQ_FWD_OTHER + 9u)' want=region-forward ;;
		lowbits) f=common/mtl_iq_math.h o='const unsigned f = (stencil & MTL_IQ_FWD_MASK) >> MTL_IQ_FWD_SHIFT;'
			n='const unsigned f = stencil & 0x0fu;' want=region-low-bits ;;
		matrange) f=common/mtl_iq_math.h o='(material <= MTL_GB_MAT_SKY)' n='(material <= MTL_GB_MAT_TRANS)' want=region-material ;;
		level) f=common/mtl_iq_math.h o='region * MTL_IQ_LEVEL_STEP' n='region * 32u' want=region-level ;;
		levelrange) f=common/mtl_iq_math.h o='(region <= MTL_IQ_REGION_WEAPON) ?' n='(region <= 7u) ?' want=region-level ;;
		refshow) f=rm_gbuf.c o='(show != RM_GB_SHOW_REGION) ||' n='(show == 0) ||' want=region-ref-show ;;
		refpath) f=rm_gbuf.c o='(path != RM_GB_PATH_GBUFFER) ||' n='(path == RM_GB_PATH_FORWARD) ||' want=region-ref-path ;;
		refpass) f=rm_gbuf.c o='(pass != RMB_GB_PASS_MOTION) ||' n='(pass == RMB_GB_PASS_RASTER) ||' want=region-ref-pass ;;
		refshadow) f=rm_gbuf.c o='(pass != RMB_GB_PASS_MOTION) || shadow)' n='(pass != RMB_GB_PASS_MOTION) || (shadow && 0))'
			want=region-ref-shadow ;;
		refcode) f=rm_gbuf.c o='if ((code != MTL_IQ_FWD_OTHER) && (code != MTL_IQ_FWD_WEAPON) && (code != MTL_IQ_FWD_WATER))'
			n='if (code == MTL_IQ_FWD_NONE)' want=region-ref-code ;;
		refshift) f=rm_gbuf.c o='return code << MTL_IQ_FWD_SHIFT;' n='return code;' want=region-ref ;;
		fwdentity) f=rm_gbuf.c o='(flags & RM_RF_WEAPONMODEL) ?' n='(flags & RM_RF_TRANSLUCENT) ?' want=fwd-entity ;;
		fwdsurface) f=rm_gbuf.c o='return warp ? MTL_IQ_FWD_WATER : MTL_IQ_FWD_OTHER;'
			n='return warp ? MTL_IQ_FWD_OTHER : MTL_IQ_FWD_OTHER;' want=fwd-surface ;;
		showmax) f=header/rm_gbuf.h o='#define RM_GB_SHOW_MAX 8' n='#define RM_GB_SHOW_MAX 6' want=show ;;
		dnone) f=common/mtl_iq_math.h o='if (!mtl_rtt_nonneg(d) || !mtl_rtp_below1(d))' n='if (!mtl_rtt_nonneg(d))'
			want=depth-none ;;
		dneg) f=common/mtl_iq_math.h o='if (!mtl_rtt_nonneg(d) || !mtl_rtp_below1(d))' n='if (!mtl_rtp_below1(d))'
			want=depth-none ;;
		dfinite) f=common/mtl_iq_math.h o='if (!mtl_rtt_nonneg(q) || ((MTL_RTT_BITS(q) & ~MTL_RTT_SIGN) >= MTL_RTT_BITS_INF))'
			n='if (!mtl_rtt_nonneg(q))' want=depth-max ;;
		dnegq) f=common/mtl_iq_math.h o='if (!mtl_rtt_nonneg(q) || ((MTL_RTT_BITS(q) & ~MTL_RTT_SIGN) >= MTL_RTT_BITS_INF))'
			n='if ((MTL_RTT_BITS(q) & ~MTL_RTT_SIGN) >= MTL_RTT_BITS_INF)' want=depth-max ;;
		dformula) f=common/mtl_iq_math.h o='q = b / (2.0f * d - 1.0f + a) * MTL_IQ_DEPTH_UNIT;' n='q = b / (d + a) * MTL_IQ_DEPTH_UNIT;'
			want=depth-linear ;;
		dunit) f=common/mtl_iq_math.h o='q = b / (2.0f * d - 1.0f + a) * MTL_IQ_DEPTH_UNIT;' n='q = b / (2.0f * d - 1.0f + a);'
			want=depth-linear ;;
		dround) f=common/mtl_iq_math.h o='q += 0.5f;' n='q += 0.0f;' want=depth-linear ;;
		dmax) f=common/mtl_iq_math.h o='? (unsigned)q : MTL_IQ_DEPTH_MAX;' n='? (unsigned)q : MTL_IQ_DEPTH_NONE;' want=depth-max ;;
		dbytes) f=common/mtl_iq_math.h o='(code >> (unsigned)(8 * (2 - k))) & 0xffu' n='(code >> (unsigned)(8 * k)) & 0xffu'
			want=depth-bytes ;;
		refon) f=rm_rttemporal.c o='return (ref > 0.0f) && isfinite(ref);' n='return (ref > 0.0f);' want=ref-on ;;
		refalpha) f=rm_rttemporal.c o='? RM_RTT_ALPHA_REF : a;' n='? RM_RTT_ALPHA_MAX : a;' want=ref-alpha ;;
		refa0) f=rm_rttemporal.c o='(rm_rtt_reference(ref) && (a > 0.0f))' n='(rm_rtt_reference(ref))' want=ref-alpha ;;
		refview) f=rm_rttemporal.c o='t.alpha = rm_rtt_alpha_ref(v, ref);' n='t.alpha = rm_rtt_alpha_ref(v, ref * 0.0f);'
			want=ref-view ;;
		refdenoise) f=rm_rttemporal.c o='return !rm_rtt_reference(ref);' n='return !rm_rtt_reference(ref * 0.0f);'
			want=ref-denoise ;;
		refdef) f=header/rm_rttemporal.h o='#define RM_RTT_ALPHA_REF 1.0f' n='#define RM_RTT_ALPHA_REF 0.98f' want=ref-mean ;;
	esac
	if [ "$(grep -cF -- "$o" "$rm_dir/$f")" != 1 ]; then
		bad "the image-quality output mutant ($m): its target is not in $f exactly once"
		continue
	fi
	iq_sub "$rm_dir/$f" "$o" "$n" > "${tmp:?}/iq/$rm_dir/$f"
	if cmp -s "$rm_dir/$f" "${tmp:?}/iq/$rm_dir/$f"; then
		bad "the image-quality output mutant ($m) changed nothing"
	else
		st=0
		iq_run "${tmp:?}/iq" || st=$?
		if [ "$st" = 2 ]; then
			cat "${tmp:?}/cc.out"
			bad "the image-quality output mutant ($m) does not build, so it tests nothing"
		elif [ "$st" = 0 ]; then
			bad "tests/metal/rm_iqout_test.c passes the image-quality output mutant ($m)"
		elif ! grep -qxF "FAIL $want" "${tmp:?}/iq.out"; then
			cat "${tmp:?}/iq.out"
			bad "tests/metal/rm_iqout_test.c does not refuse the mutant ($m) by its own case ($want)"
		else
			iq_mutants=$((iq_mutants + 1))
		fi
	fi
	cp "$rm_dir/$f" "${tmp:?}/iq/$rm_dir/$f"
done
fi
[ "$mskip" = 1 ] || [ "$iq_mutants" = 31 ] || bad "tests/metal/rm_iqout_test.c refused $iq_mutants of its 31 mutants by their own cases"
# the wiring, each line once in its file (twice where it says so)
iq_pins=0
for pin in "rmb_encode.m|id<MTLDepthStencilState> dss = rmb_gbuf_region_ds(ds, rmb_depth_state(ds), &rref);" \
	"rmb_gbuf.m|*ref = view_region ? rm_gb_region_ref(show_what, view_path, pass_kind, ds == RMB_DS_STENCIL_SHADOW, fwd_code) : 0u;" \
	"rmb_gbuf.m|rmb_gbuf_tex(&t_stencil, rmb_gbuf_new(MTLPixelFormatStencil8, w, h, region ? rd : rt));" \
	"rm_rtaoscene.c|rtt_view = rm_rtt_view_ref(alpha, RM_RTT_Ref(), reasons, move);" \
	"rm_rtaoscene.c|rmb_rtt_set_denoise(rm_rtt_denoise(RM_RTT_Ref()));" \
	"rm_rtaoscene.c|r_rt_temporal_reference = ri.Cvar_Get(\"r_rt_temporal_reference\", \"0\", 0);" \
	"rmb_rtao.m|if (dn_pipe && dn_allowed)" "rmb_rtao.m|return (tview_set && made && dn_allowed) ? 1 : 0;" \
	"rmb_rtao.m|const int made = (view_set && (view.div > 1)) ? (dlo_pipe && t_acc_lo) : (dn_pipe != nil);" \
	"rmb_rtsun.m|if (dn_pipe && rmb_rtt_denoise_on())|2" "rmb_rtdir.m|if (dn_pipe && rmb_rtt_denoise_on())" \
	"rmb_rtwater.m|blur_on = (on != 0) && rmb_rtt_denoise_on();" \
	"rm_surf.c|rmb_gbuf_set_forward(rm_gb_fwd_surface((s->flags & SURF_DRAWTURB) != 0));" \
	"rm_main.c|rmb_gbuf_set_forward(raster ? MTL_IQ_FWD_NONE : rm_gb_fwd_entity(e->flags));" \
	"rm_main.c|rmb_gbuf_set_forward(rm_gb_fwd_entity(r_newrefdef.entities[i].flags));" \
	"rmb_encode.m|[frame_enc setStencilReferenceValue:0];" "rmb_encode.m|rmb_ref_marked = 1;" \
	"rmb_encode.m|rmb_draw_3d_unmark();|6" \
	"rm_main.c|rmb_gbuf_set_forward(MTL_IQ_FWD_OTHER);" "rm_main.c|rmb_gbuf_set_forward(MTL_IQ_FWD_NONE);|2" \
	"rm_surf.c|RM_DynFlush();|8" \
	"rmb_gbuf.m|view_region = (path == RM_GB_PATH_GBUFFER) && (show_what == RM_GB_SHOW_REGION) && rmb_gbuf_region_made();" \
	"rmb_gbuf.m|rmb_frame_close_pass_keep();|2" \
	"rm_gbufscene.c|rmb_gbuf_set_show_proj(proj_u[10], proj_u[14]);" "rm_gbufscene.c|rmb_gbuf_set_show(rm_gb_show(r_rt_gbuffer_show->value));|2"; do
	pf=${pin%%|*} rest=${pin#*|}
	pl=${rest%%|*} pn=1
	[ "$pl" != "$rest" ] && pn=${rest#*|}
	if [ "$(grep -cF -- "$pl" "$rm_dir/$pf")" != "$pn" ]; then
		bad "the image-quality outputs' wiring: $pf does not hold '$pl' $pn time(s)"
	else
		iq_pins=$((iq_pins + 1))
	fi
done
# a line that must sit a given number of lines after another (the pairs a count cannot tell apart)
iq_near() { # <file> <anchor line> <lines before> <the line it must hold>
	if [ "$(awk -v a="$2" -v b="$3" -v w="$4" 'index($0, a) { if (index(h[NR - b], w)) n++ } { h[NR] = $0 } END { print n + 0 }' "$rm_dir/$1")" != 1 ]; then
		bad "the image-quality outputs' wiring: $1 does not hold '$4' $3 line(s) before '$2'"
	else
		iq_pins=$((iq_pins + 1))
	fi
}
iq_near rm_main.c "R_AliasPassMode(RM_ALIAS_SHADOW);" 1 "rmb_gbuf_set_forward(MTL_IQ_FWD_NONE);"
iq_near rm_main.c "R_RenderDlights(&r_view);" 1 "rmb_gbuf_set_forward(MTL_IQ_FWD_OTHER);"
iq_near rm_main.c "R_PolyBlend();" 1 "rmb_gbuf_set_forward(MTL_IQ_FWD_NONE);" 
iq_near rm_surf.c "rmb_gbuf_set_forward(rm_gb_fwd_surface(" 1 "RM_DynFlush();"
iq_near rmb_gbuf.m "rmb_frame_close_pass_keep();" 2 "if (view_region)"
iq_near rm_gbufscene.c "rmb_gbuf_set_show_proj(" 1 "rmb_gbuf_set_show(rm_gb_show(r_rt_gbuffer_show->value));"
[ "$iq_pins" = 31 ] || bad "the image-quality outputs' wiring holds $iq_pins of its 31 pins"
rm -rf "${tmp:?}/iq"
seg 7.99 "; image-quality outputs ${iq:-host test}, $iq_mutants mutants refused by their own cases, $iq_pins wiring pins"

# FIX558: the console draws a PRINT_ALL line over the game when a map runs. A line that only says what the renderer
# does is PRINT_REPORT; PRINT_ALL is for an answer to the player, or for what they set and do not get
# (docs/runbook/FIX558.md has the groups). So each file's lines with PRINT_ALL are counted here, and the mutants, a
# new line in each file, are refused.
say_count() { # <dir>
	(cd "$1" && grep -c PRINT_ALL ./*.c | sed -n 's|^\./\(.*\):\([1-9][0-9]*\)$|\1 \2|p')
}
say_want='rm_detailscene.c 3
rm_draw.c 5
rm_fxscene.c 1
rm_image.c 7
rm_main.c 34
rm_marksscene.c 1
rm_md5.c 2
rm_misc.c 4
rm_model.c 6
rm_msaa.c 2
rm_rtairscene.c 1
rm_rtaoscene.c 3
rm_rtdata.c 1
rm_rtdirscene.c 14
rm_rtmodelscene.c 2
rm_rtscene.c 8
rm_rtshadowscene.c 4
rm_rtsunscene.c 7
rm_rtwaterscene.c 4
rm_scrap.c 1
rm_warp.c 2'
say_mut=0
if [ "$(say_count "$rm_dir")" != "$say_want" ]; then
	say_count "$rm_dir" > "${tmp:?}/say.out"
	printf '%s\n' "$say_want" | diff - "${tmp:?}/say.out" || true
	bad "the lines with PRINT_ALL changed (< the count here, > the files): a line that nobody asked for is PRINT_REPORT; else correct the count"
fi
for f in "$rm_dir"/*.c; do
	mkdir -p "${tmp:?}/say" && cp "$rm_dir"/*.c "${tmp:?}/say/"
	printf '\tR_Printf(PRINT_ALL, "ref_metal: a new line\\n");\n' >> "${tmp:?}/say/${f##*/}"
	if [ "$(say_count "${tmp:?}/say")" = "$say_want" ]; then
		bad "a new PRINT_ALL line in ${f##*/} is not refused"
	else
		say_mut=$((say_mut + 1))
	fi
	rm -rf "${tmp:?}/say"
done
seg 7.995 "; PRINT_ALL counted in $(printf '%s\n' "$say_want" | wc -l | tr -d ' ') files, a new line in each of $say_mut refused"

[ "$ml_n$ml_text" = 00 ] || bad "a group gave mtl_later a kernel mutant and never called mtl_wait"
if [ "$mskip" = 1 ]; then
	seg 99 "; every test; the scratch mutants made and not run: CHECK_REF_METAL_MUTANTS=0, no file they edit changed (the counts above are of the mutants that ran)"
fi
if [ "$fail" = 0 ]; then
	echo "check-ref-metal: ok${hl_without:+, WITHOUT THE GPU PROBE OF THE LIGHT ($hl_without)} ($(sort -n "${tmp:?}/summary" | cut -f2- | tr -d '\n'))"
fi
_ok=1
exit $fail
