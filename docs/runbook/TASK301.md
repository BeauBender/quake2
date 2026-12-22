# TASK301: unit tests for `condump` and `record` when their directory cannot be made

Card: TASK301 (#1030), moved from TASK299 (#1026).

## How the two commands got into the suite

Undefined symbols of each object, those that nothing in the suite provided, and the symbols it defines that the suite
already had from its stubs or other files:

| File | Undefined | Missing in the suite | Defined twice |
| --- | --- | --- | --- |
| `src/client/cl_console.c` | 50 | 9 | 7 |
| `src/client/cl_main.c` | 148 | 34 | 41 |

Linking the two objects would have replaced the stubs of the third column for the whole suite, `CL_ClearState`,
`CL_AllocEntity` and the console drawing among them. So `tests/unit/stub_client_cmds.c` includes both files whole
instead:

- The 14 functions defined twice get another name in that file, so the other tests keep their stubs.
- The variables defined twice are the stubs' own: the file is built with `-fcommon` (`Makefile`).
- What was missing is stubbed there. A function stub fails the running test when it is called.

No file under `src/` changed.

## The tests

`mkdir_condump_directory_held_by_a_file` and `mkdir_record_directory_held_by_a_file` in
`tests/unit/test_mkdir_nonfatal.c` run the command twice, each time in a forked child:

1. A regular file stands where the directory goes. The child prints "ERROR: couldn't make the directory.", runs the
   next command, and exits with status 0. The file in the way is unchanged.
2. Nothing stands there. The dump holds the two console lines, and the demo holds its first block, byte for byte.

With `FS_CreatePath(name);` back in place of the `FS_CreatePathTry` block, the test of that command fails and the other
one passes: status 1, "Couldn't create dirs for", and the command's own message missing.
