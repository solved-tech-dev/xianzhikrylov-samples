# Field-Split Preconditioning & Precision Modes (26.51)

## Purpose

This sample demonstrates two 26.51 JSON v2 capabilities on a coupled 2-field 3D
CSR system:

1. **Field-split preconditioner (`type="field_split"`)**:
   - Interleaved layout (`"layout": "interleaved"`, `"components": [1, 1]`)
     assigning `ilu0` to field 0 and `jacobi` to field 1 with multiplicative
     composition.
   - Explicit row-to-field mapping (`"layout": "provided"`) bound via
     `xianzhikrylov_set_field_map()`.
2. **Single-precision mode (`"solver.precision": "float"`)**: solves directly
   from `double` (`XIANZHIKRYLOV_FP64`) host arrays at `relative_tolerance: 1e-6`
   using `"initial_guess": "provided"` with a zeroed host solution buffer (or
   `XIANZHIKRYLOV_DEVICE` vectors), and verifies `effective_precision == 2` via
   `xianzhikrylov_get_solve_info()`.

## Build and Run

```bash
make LIBRARY_ROOT=/path/to/XianzhiKrylov
make run LIBRARY_ROOT=/path/to/XianzhiKrylov
```

See the [repository overview](../README.md), [product manual](../docs/XianzhiKrylov_Manual_26.51_EN.pdf), and [troubleshooting guide](../docs/TROUBLESHOOTING.md).
