# TASK263: lists that were kept by hand come from their source

## The shaders' headers

The `ref_metal.metallib` rule named 22 `.metal` files and their headers. A header that is missing there means that an
edit does not rebuild the shaders, and the game draws with the old ones; `mtl_iq_math.h` was missing for a while.

- **The compiler writes the dependencies.** Each `.metal` file compiles by one pattern rule with `-MMD -MP`, and
  `REFMETAL_DEPS` includes the `.d` files, as for the C objects. The one list that is left, `REFMETAL_AIRS_`, holds the
  files to link and their order. `-include` reads files only, so `METAL_SHADERS=no` still needs no Metal compiler.
- **The name is `x.air.d`.** `rm_gbuf.c` and seven other C files stand beside a `.metal` file of the same name and
  already write `x.d`.
- **The `.air` files moved** from `build/<...>/ref_metal/` to the path of their source below it. So a tree that an older
  Makefile built compiles every shader once, and no old `.air` file without a `.d` file passes for current.
- **The compiler's module map is taken out of the `.d` file.** `xcrun metal` lists it although `-MMD` leaves system
  headers out, with its path in the toolchain's mount point (`/private/var/run/com.apple.security.cryptexd/mnt/...`).
  Without that path all shaders would be out of date, and a build that has nothing to do would need the compiler.

The dry runs (`make -n -B`) of twelve builds hold the same shader commands before and after, dependency flags and
object paths aside, and the same link line: `ref_metal` as release, debug, `METAL_FAST_MATH=no` and
`METAL_SHADERS=no`, the static client, the app, `all`, and `ios` for its four SDKs and without shaders. The whole
`ref_metal.metallib` for macOS, built from the tree before and after, is byte for byte the same. `rm_gbuf.air`
is byte for byte the same with the new flags, for `iphonesimulator` and `iphoneos`.

`ref_gl1.metallib` (`WITH_METAL_SHIM=yes`) still lists its two headers by hand; both are there.

## The checks

- `tests/check-build-deps.sh` takes every `*_DEPS` variable from the Makefile, so a new one is held to its `-include`
  line. It also compiles `rm_gbuf.air` alone and wants an edit of `mtl_iq_math.h`, which no other shader includes, to
  name it. CI's runner has no Metal compiler: there a stand-in writes the `.air` and the `.d` file, which proves that
  the Makefile includes them. That the compiler itself names the header is shown only on a host that has it.
- `tests/check-doc-names.sh` wants a row for every workflow file in the table of [`docs/README.md`](../README.md).
- `tests/check-unittest-doc.sh` (TASK344) already compares `TEST_OBJS` with `doc/085_unittests.md`, which `CLAUDE.md`
  points to.

## The optimizer's defaults

The defaults and flags of `optimize_rank`, `optimize_target` and `optimize_state` stand in
`src/client/menu/header/optimize.h`; `optimize.c` and `videomenu.c` compile to the same code as before.
