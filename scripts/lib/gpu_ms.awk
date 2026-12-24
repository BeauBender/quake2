# scripts/lib/gpu_ms.awk: the one reader of the Metal renderer's gpu_ms lines
# (TASK267). A frame's GPU time is the sum of these lines, up to and with
# the one that ends in " frame"; MTL_GPU_TIME in doc/040_cvarlist.md defines
# it, with its limits. A library for awk: each reader puts its program after
# this text.
#   scripts/bench/adapters/quake2.sh  adapter_metrics: gpu_frame_ms
#   scripts/metalfx-report/mfx.py     gpu_frames: the report's GPU column

# gpu_ms_frame(line): the frame's milliseconds when <line> closes a frame,
# else -1. A line is read from its first "ref_metal: gpu_ms " on, since the
# console text before it may have no newline. A line that names gpu_ms and is
# not one as the renderer writes it, to its end (no number, or another writer
# cut it), is not read: it counts in no frame and gpu_ms_why() tells of it.
function gpu_ms_frame(line,   i, s, f, ms) {
	if (!index(line, "gpu_ms"))
		return -1
	i = index(line, "ref_metal: gpu_ms ")
	s = i ? substr(line, i) : ""
	if (s !~ /^ref_metal: gpu_ms [0-9]+(\.[0-9]+)?( frame)?$/) {
		if (!gpu_ms_unread++)
			gpu_ms_first = substr(line, 1, 200)
		return -1
	}
	split(s, f, " ")
	gpu_ms_sum += f[3]
	if (f[4] != "frame")
		return -1
	ms = gpu_ms_sum
	gpu_ms_sum = 0
	return ms
}

# gpu_ms_why(): "" when every gpu_ms line so far was read, else how many were
# not, and the first 200 characters of the first of them.
function gpu_ms_why() {
	return gpu_ms_unread ? gpu_ms_unread " gpu_ms line(s) cannot be read, the first: " gpu_ms_first : ""
}
