# External Preconditioner Callback (26.51)

## Purpose

This sample is a ready-to-copy template for attaching a user-managed external
preconditioner (such as **LinglongAMG** or custom reservoir **CPR**) via
`xianzhikrylov_set_preconditioner()` and JSON v2:

```json
"preconditioner": { "type": "external", "slot": 0 }
```

Using the object form `{ "type": "external", "slot": 0 }` works across
`bicgstab`, `fgmres`, `fcg`, `gmres`, `cg` (`pcg`), and `gcr` on both CSR and
BSR matrices (slots `0..7`). String shorthand `"preconditioner": "external"`
targets slot `0` and is accepted by `fgmres` and `fcg` only.

## Build and Run

### 1. Standalone mode (zero external dependencies)

By default, `sample.c` wraps a caller-owned GPU ILU(0) preconditioner handle
inside `ext_prepare_cb` and `ext_apply_cb`, so you can build and run immediately
on either NVIDIA CUDA or Hygon DCU HIP:

```bash
make LIBRARY_ROOT=/path/to/XianzhiKrylov
make run LIBRARY_ROOT=/path/to/XianzhiKrylov
```

To run with outer `FGMRES` instead of `BiCGStab`:

```bash
make run CONFIG_FILE=config_fgmres.json LIBRARY_ROOT=/path/to/XianzhiKrylov
```

### 2. With LinglongAMG (`-DUSE_LINGLONGAMG`)

Pass `LINGLONGAMG_ROOT` to compile the included `#ifdef USE_LINGLONGAMG` path
directly against `linglongamg.h` and `liblinglongamg.so`:

```bash
make clean
make LIBRARY_ROOT=/path/to/XianzhiKrylov LINGLONGAMG_ROOT=/path/to/LinglongAMG
make run LIBRARY_ROOT=/path/to/XianzhiKrylov LINGLONGAMG_ROOT=/path/to/LinglongAMG
```

## Key Contract Notes

- Both `prepare` and `apply` callbacks **must return `XIANZHIKRYLOV_SUCCESS` (0)**
  after producing valid output. Never return an inner solver's
  `XIANZHIKRYLOV_CONVERGED` (1), or the outer solver will abort with
  `XIANZHIKRYLOV_CALLBACK_ERROR` (12).
- Destroy the XianzhiKrylov handle (`xianzhikrylov_destroy`) before freeing
  caller-owned external preconditioner handles and device buffers.

See the [repository overview](../README.md), [product manual](../docs/XianzhiKrylov_Manual_26.51_EN.pdf), and [troubleshooting guide](../docs/TROUBLESHOOTING.md).
