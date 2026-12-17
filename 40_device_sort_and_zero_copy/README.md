# Zero-Copy GPU Device Input & Row Sorting (26.51)

## Purpose

This sample models an application that already assembles its sparse matrix and
vectors on the GPU (`XIANZHIKRYLOV_DEVICE`), where per-row column indices are
initially unsorted:

1. Calls `xianzhikrylov_matrix_sort_rows()` on the GPU before `matrix_create()`
   to sort column indices and co-permute matrix values in place (excluded from
   solver timings).
2. Passes borrowed `XIANZHIKRYLOV_DEVICE` matrix, RHS, and solution buffers
   directly to `xianzhikrylov_execute()` with zero host staging during solve.

## Build and Run

```bash
make LIBRARY_ROOT=/path/to/XianzhiKrylov
make run LIBRARY_ROOT=/path/to/XianzhiKrylov
```

> Note: To keep this sample pure C11 and vendor-neutral across NVIDIA CUDA and
> Hygon DCU HIP without requiring `nvcc`/`hipcc`, GPU memory calls use the
> `xk_gpu_rt` helper in `common/sample_common.h`. In your own `.cu`/`.hip` code,
> pass standard `cudaMalloc`/`hipMalloc` pointers directly.

See the [repository overview](../README.md), [product manual](../docs/XianzhiKrylov_Manual_26.51_EN.pdf), and [troubleshooting guide](../docs/TROUBLESHOOTING.md).
