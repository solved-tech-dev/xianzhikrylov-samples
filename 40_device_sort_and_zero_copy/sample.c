/*
 * Sample 40: GPU-resident (XIANZHIKRYLOV_DEVICE) zero-copy solve and GPU
 * intra-row column sorting (xianzhikrylov_matrix_sort_rows).
 *
 * Simulates a GPU PDE solver whose CSR arrays already reside in device memory
 * with unsorted column indices in each row:
 *   1. Uploads unsorted CSR arrays + RHS to GPU memory.
 *   2. Calls xianzhikrylov_matrix_sort_rows() in place on the GPU before
 *      matrix_create() / execute() so sorting stays outside solver timings.
 *   3. Solves directly on XIANZHIKRYLOV_DEVICE matrix and vector descriptors
 *      with zero host staging during execute().
 */
#include "sample_common.h"
#include <stdio.h>

static int build_unsorted_3d_csr(xk_matrix *m, int nx, int ny, int nz)
{
    int n = nx * ny * nz;
    int max_nnz = 7 * n;
    int ix, iy, iz, nnz = 0;

    memset(m, 0, sizeof(*m));
    m->h.rows = (uint64_t)n;
    m->h.rhs_count = 1;
    m->h.scalar = XIANZHIKRYLOV_FP64;
    m->row = (int32_t *)malloc((size_t)(n + 1) * sizeof(int32_t));
    m->col = (int32_t *)malloc((size_t)max_nnz * sizeof(int32_t));
    m->a = (double *)malloc((size_t)max_nnz * sizeof(double));
    m->b = (double *)malloc((size_t)n * sizeof(double));
    if (!m->row || !m->col || !m->a || !m->b) return 0;

    /* Deliberately insert column indices in reverse order within every row. */
    for (iz = 0; iz < nz; ++iz) {
        for (iy = 0; iy < ny; ++iy) {
            for (ix = 0; ix < nx; ++ix) {
                int row = (iz * ny + iy) * nx + ix;
                m->row[row] = nnz;
                if (iz + 1 < nz) { m->col[nnz] = row + nx * ny; m->a[nnz++] = -0.95; }
                if (iy + 1 < ny) { m->col[nnz] = row + nx;      m->a[nnz++] = -0.98; }
                if (ix + 1 < nx) { m->col[nnz] = row + 1;       m->a[nnz++] = -0.90; }
                m->col[nnz] = row; m->a[nnz++] = 6.30;
                if (ix > 0)      { m->col[nnz] = row - 1;       m->a[nnz++] = -1.10; }
                if (iy > 0)      { m->col[nnz] = row - nx;      m->a[nnz++] = -1.02; }
                if (iz > 0)      { m->col[nnz] = row - nx * ny; m->a[nnz++] = -1.05; }
            }
        }
    }
    m->row[n] = nnz;
    m->h.entries = (uint64_t)nnz;

    for (ix = 0; ix < n; ++ix) {
        double sum = 0.0;
        int32_t k;
        for (k = m->row[ix]; k < m->row[ix + 1]; ++k) {
            double x_true = 1.0 + 0.2 * sin((double)(m->col[k] % 83) * 0.1);
            sum += m->a[k] * x_true;
        }
        m->b[ix] = sum;
    }
    return 1;
}

int main(int argc, char **argv)
{
    const char *config_path = argc > 2 ? argv[2] : "config.json";
    xk_matrix matrix = {0};
    xk_solution sol_host = {0};
    xk_gpu_rt gpu = {0};
    int gpu_ready = 0;
    int32_t *d_rp = NULL, *d_ci = NULL, *h_ci_sorted = NULL;
    double *d_val = NULL, *d_b = NULL, *d_x = NULL;
    xianzhikrylov_matrix_data_t mdata;
    xianzhikrylov_matrix_t A = NULL;
    xianzhikrylov_vector_t d_b_vec = NULL, d_x_vec = NULL;
    xianzhikrylov_handle_t handle = NULL;
    xianzhikrylov_status_t st = XIANZHIKRYLOV_STATE_ERROR;
    int64_t n, nnz;
    int64_t r;
    int rc = 1;

    if (!build_unsorted_3d_csr(&matrix, 24, 24, 24)) goto done;
    n = (int64_t)matrix.h.rows;
    nnz = (int64_t)matrix.h.entries;

    if (!xk_gpu_rt_init(&gpu, 0)) goto done;
    gpu_ready = 1;

    sol_host.x = (double *)calloc((size_t)n, sizeof(double));
    h_ci_sorted = (int32_t *)malloc((size_t)nnz * sizeof(int32_t));
    if (!sol_host.x || !h_ci_sorted) goto done;

    if (gpu.gpu_malloc((void **)&d_rp, (size_t)(n + 1) * sizeof(int32_t)) != 0 ||
        gpu.gpu_malloc((void **)&d_ci, (size_t)nnz * sizeof(int32_t)) != 0 ||
        gpu.gpu_malloc((void **)&d_val, (size_t)nnz * sizeof(double)) != 0 ||
        gpu.gpu_malloc((void **)&d_b, (size_t)n * sizeof(double)) != 0 ||
        gpu.gpu_malloc((void **)&d_x, (size_t)n * sizeof(double)) != 0)
        goto done;

    if (!xk_gpu_h2d(&gpu, d_rp, matrix.row, (size_t)(n + 1) * sizeof(int32_t)) ||
        !xk_gpu_h2d(&gpu, d_ci, matrix.col, (size_t)nnz * sizeof(int32_t)) ||
        !xk_gpu_h2d(&gpu, d_val, matrix.a, (size_t)nnz * sizeof(double)) ||
        !xk_gpu_h2d(&gpu, d_b, matrix.b, (size_t)n * sizeof(double)) ||
        gpu.gpu_memset(d_x, 0, (size_t)n * sizeof(double)) != 0)
        goto done;

    if ((st = xianzhikrylov_create(0, &handle)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(handle, XIANZHIKRYLOV_CONFIG_FILE, config_path)) != XIANZHIKRYLOV_SUCCESS) goto done;

    memset(&mdata, 0, sizeof(mdata));
    mdata.abi_version = XIANZHIKRYLOV_ABI_VERSION;
    mdata.struct_size = sizeof(mdata);
    mdata.format = XIANZHIKRYLOV_CSR;
    mdata.value_type = XIANZHIKRYLOV_FP64;
    mdata.index_type = XIANZHIKRYLOV_INDEX_I32;
    mdata.block_size = 1;
    mdata.block_layout = XIANZHIKRYLOV_BLOCK_ROW_MAJOR;
    mdata.memory_space = XIANZHIKRYLOV_DEVICE;
    mdata.device_id = 0;
    mdata.rows = n;
    mdata.columns = n;
    mdata.entries = nnz;
    mdata.row_offsets = xk_input(d_rp, (size_t)(n + 1) * sizeof(int32_t));
    mdata.column_indices = xk_input(d_ci, (size_t)nnz * sizeof(int32_t));
    mdata.values = xk_input(d_val, (size_t)nnz * sizeof(double));

    /* Sort unsorted GPU column indices (and co-permute values) in place on GPU. */
    if ((st = xianzhikrylov_matrix_sort_rows(handle, &mdata)) != XIANZHIKRYLOV_SUCCESS) goto done;

    /* Confirm GPU arrays are now strictly sorted per row. */
    if (!xk_gpu_d2h(&gpu, h_ci_sorted, d_ci, (size_t)nnz * sizeof(int32_t))) goto done;
    for (r = 0; r < n; ++r) {
        int32_t k;
        for (k = matrix.row[r] + 1; k < matrix.row[r + 1]; ++k) {
            if (h_ci_sorted[k - 1] >= h_ci_sorted[k]) {
                fprintf(stderr, "Row %lld is not strictly sorted\n", (long long)r);
                goto done;
            }
        }
    }
    printf("GPU intra-row sort (%s): verified %lld rows strictly ascending.\n",
           gpu.backend, (long long)n);

    if ((st = xianzhikrylov_matrix_create(&A, &mdata)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_vector_create(&d_b_vec, n, d_b, XIANZHIKRYLOV_FP64, XIANZHIKRYLOV_DEVICE)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_vector_create(&d_x_vec, n, d_x, XIANZHIKRYLOV_FP64, XIANZHIKRYLOV_DEVICE)) != XIANZHIKRYLOV_SUCCESS) goto done;

    /* Solve directly on GPU device pointers with zero host staging. */
    st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_ALL, A, d_x_vec, d_b_vec);
    if (st != XIANZHIKRYLOV_CONVERGED) goto done;
    if ((st = xianzhikrylov_print_info(handle)) != XIANZHIKRYLOV_SUCCESS) goto done;

    /* Download solution only for independent host-side verification against original A, b. */
    if (!xk_gpu_d2h(&gpu, sol_host.x, d_x, (size_t)n * sizeof(double))) goto done;
    if (!xk_verify(&matrix, &sol_host, 1e-7L)) goto done;
    rc = 0;

done:
    if (rc) fprintf(stderr, "40_device_sort_and_zero_copy failed, status=%d\n", (int)st);
    if (handle && xianzhikrylov_destroy(handle) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    if (d_x_vec) (void)xianzhikrylov_vector_destroy(d_x_vec);
    if (d_b_vec) (void)xianzhikrylov_vector_destroy(d_b_vec);
    if (A) (void)xianzhikrylov_matrix_destroy(A);
    if (gpu_ready) {
        if (d_x) gpu.gpu_free(d_x);
        if (d_b) gpu.gpu_free(d_b);
        if (d_val) gpu.gpu_free(d_val);
        if (d_ci) gpu.gpu_free(d_ci);
        if (d_rp) gpu.gpu_free(d_rp);
        xk_gpu_rt_close(&gpu);
    }
    free(h_ci_sorted);
    xk_solution_free(&sol_host);
    xk_matrix_free(&matrix);
    return rc;
}
