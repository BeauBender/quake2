# scripts/bench/adapters/gpu_ms.awk: the one definition of a frame's GPU time (TASK267, doc/040_cvarlist.md
# MTL_GPU_TIME), loaded by both readers of the `ref_metal: gpu_ms` lines:
#   - the bench adapter's metrics awk (quake2.sh, awk -f this file -f /dev/stdin) calls gpu_ms_frame() per line;
#   - the MetalFX report (scripts/metalfx-report/mfx.py, gpu_frames) runs this file as
#     awk -v gpu_ms_report=1 -f gpu_ms.awk, which prints every frame's ms, one per line.
# gpu_ms_frame(line): a frame splits into several command buffers under metal_stats 2, so each gpu_ms line is
# added to a running sum and the line that ends in " frame" closes the frame. The line is read from the first
# "ref_metal: gpu_ms " on it, whatever another writer put before it, and only a line that ends there counts
# (a trailing word is not a gpu_ms line). Returns the frame's ms when the line closes one, else -1.
function gpu_ms_frame(line,   i, s, f, t) {
	i = index(line, "ref_metal: gpu_ms ")
	s = i ? substr(line, i) : ""
	if (s !~ /^ref_metal: gpu_ms [0-9]+(\.[0-9]+)?( frame)?$/)
		return -1
	split(s, f, " ")
	gpu_ms_sum += f[3]
	if (f[4] != "frame")
		return -1
	t = gpu_ms_sum
	gpu_ms_sum = 0
	return t
}
gpu_ms_report && (gpu_ms_t = gpu_ms_frame($0)) >= 0 { printf "%.10g\n", gpu_ms_t }
