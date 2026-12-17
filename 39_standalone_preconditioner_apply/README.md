# Standalone Preconditioner Apply & BSR3 (26.51)

## Purpose

This sample demonstrates two widely used 26.51 features on a 3-DOF coupled
**BSR3** linear system (`3x3` row-major blocks):

1. **Simplified BSR input**: passes 32-bit `int32_t` (`XIANZHIKRYLOV_INDEX_I32`)
   row/column indices and omits `diagonal_positions` (`NULL` / `0`), letting
   XianzhiKrylov discover and cache diagonal block positions automatically
   during `XIANZHIKRYLOV_PHASE_ANALYSIS`.
2. **Standalone preconditioner application (`XIANZHIKRYLOV_PHASE_APPLY_PRECONDITIONER`)**:
   repeatedly applies the prepared BSR3 block ILU(0) preconditioner to disjoint
   GPU device vectors `r -> z` (the exact pattern used in caller-owned CPR
   preconditioners), then reuses the same prepared factor in `PHASE_SOLVE`.

## Build and Run

```bash
make LIBRARY_ROOT=/path/to/XianzhiKrylov
make run LIBRARY_ROOT=/path/to/XianzhiKrylov
```

> Note: To keep this sample pure C11 and vendor-neutral across NVIDIA CUDA and
> Hygon DCU HIP without requiring `nvcc`/`hipcc`, GPU buffer allocation uses the
> lightweight `xk_gpu_rt` helper in `common/sample_common.h`. In your own `.cu`
> or `.hip` code, pass standard `cudaMalloc`/`hipMalloc` pointers directly.

See the [repository overview](../README.md), [product manual](../docs/XianzhiKrylov_Manual_26.51_EN.pdf), and [troubleshooting guide](../docs/TROUBLESHOOTING.md).
