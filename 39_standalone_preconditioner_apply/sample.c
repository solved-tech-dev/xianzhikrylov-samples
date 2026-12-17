/*
 * Sample 39: BSR3 with 32-bit int indices (auto diagonal discovery) and
 * standalone preconditioner application (XIANZHIKRYLOV_PHASE_APPLY_PRECONDITIONER).
 *
 * Demonstrates two common 26.51 workflows on a coupled 3-DOF BSR3 system:
 *   1. Passing 32-bit int32_t row/column indices with diagonal_positions omitted
 *      (discovered and cached automatically during PHASE_ANALYSIS).
 *   2. Calling PHASE_APPLY_PRECONDITIONER repeatedly on GPU device vectors
 *      (typical inside caller-owned CPR or custom outer loops), then reusing the
 *      same prepared factor for a full BSR3 BiCGStab solve.
 */
#include "sample_common.h"
#include <stdio.h>

typedef struct {
    int block_rows;
    int block_nnz;
    int scalar_n;
    int32_t *rp;
    int32_t *ci;
    double *val; /* 9 doubles per 3x3 row-major block */
    double *b;
} bsr3_system_t;

static void bsr3_free(bsr3_system_t *s)
{
    if (!s) return;
    free(s->rp);
    free(s->ci);
    free(s->val);
    free(s->b);
    memset(s, 0, sizeof(*s));
}

static void bsr3_spmv_host(const bsr3_system_t *s, const double *x, double *y)
{
    int br, p, r, c;
    for (br = 0; br < s->block_rows; ++br) {
        double acc[3] = {0.0, 0.0, 0.0};
        for (p = s->rp[br]; p < s->rp[br + 1]; ++p) {
            const double *blk = &s->val[(size_t)p * 9];
            const double *xb = &x[(size_t)s->ci[p] * 3];
            for (r = 0; r < 3; ++r)
                for (c = 0; c < 3; ++c)
                    acc[r] += blk[r * 3 + c] * xb[c];
        }
        y[(size_t)br * 3 + 0] = acc[0];
        y[(size_t)br * 3 + 1] = acc[1];
        y[(size_t)br * 3 + 2] = acc[2];
    }
}

static double vec_l2_norm(int n, const double *v)
{
    long double s = 0.0L;
    int i;
    for (i = 0; i < n; ++i) s += (long double)v[i] * (long double)v[i];
    return (double)sqrtl(s);
}

static int build_bsr3_grid(bsr3_system_t *s, int nx, int ny, int nz)
{
    int mb = nx * ny * nz;
    int max_nnzb = 7 * mb;
    int ix, iy, iz, nnzb = 0, i;
    double *x_true = NULL;

    memset(s, 0, sizeof(*s));
    s->block_rows = mb;
    s->scalar_n = mb * 3;
    s->rp = (int32_t *)malloc((size_t)(mb + 1) * sizeof(int32_t));
    s->ci = (int32_t *)malloc((size_t)max_nnzb * sizeof(int32_t));
    s->val = (double *)calloc((size_t)max_nnzb * 9, sizeof(double));
    s->b = (double *)calloc((size_t)s->scalar_n, sizeof(double));
    x_true = (double *)malloc((size_t)s->scalar_n * sizeof(double));
    if (!s->rp || !s->ci || !s->val || !s->b || !x_true) {
        free(x_true);
        return 0;
    }

    for (iz = 0; iz < nz; ++iz) {
        for (iy = 0; iy < ny; ++iy) {
            for (ix = 0; ix < nx; ++ix) {
                int br = (iz * ny + iy) * nx + ix;
                int nbrs[7], cnt = 0, k;
                s->rp[br] = nnzb;
                if (iz > 0)      nbrs[cnt++] = br - nx * ny;
                if (iy > 0)      nbrs[cnt++] = br - nx;
                if (ix > 0)      nbrs[cnt++] = br - 1;
                nbrs[cnt++] = br;
                if (ix + 1 < nx) nbrs[cnt++] = br + 1;
                if (iy + 1 < ny) nbrs[cnt++] = br + nx;
                if (iz + 1 < nz) nbrs[cnt++] = br + nx * ny;
                for (k = 0; k < cnt; ++k) {
                    double *blk = &s->val[(size_t)nnzb * 9];
                    s->ci[nnzb] = nbrs[k];
                    if (nbrs[k] == br) {
                        /* Strongly coupled 3x3 diagonal block (row-major). */
                        blk[0] =  7.50; blk[1] = -0.35; blk[2] =  0.20;
                        blk[3] =  0.25; blk[4] =  7.20; blk[5] = -0.30;
                        blk[6] = -0.15; blk[7] =  0.30; blk[8] =  7.40;
                    } else {
                        double c = (nbrs[k] < br) ? -1.05 : -0.95;
                        blk[0] = c;       blk[1] = 0.04;    blk[2] = -0.02;
                        blk[3] = -0.03;   blk[4] = c * 0.9; blk[5] =  0.03;
                        blk[6] =  0.02;   blk[7] = -0.02;   blk[8] = c * 0.95;
                    }
                    ++nnzb;
                }
            }
        }
    }
    s->rp[mb] = nnzb;
    s->block_nnz = nnzb;

    for (i = 0; i < s->scalar_n; ++i)
        x_true[i] = 1.0 + 0.1 * cos((double)(i % 61) * 0.15);
    bsr3_spmv_host(s, x_true, s->b);
    free(x_true);
    return 1;
}

int main(int argc, char **argv)
{
    const char *config_path = argc > 2 ? argv[2] : "config.json";
    bsr3_system_t sys = {0};
    xk_gpu_rt gpu = {0};
    int gpu_ready = 0;
    xianzhikrylov_matrix_data_t mdata;
    xianzhikrylov_matrix_t A = NULL;
    xianzhikrylov_vector_t b_host = NULL, x_host = NULL;
    xianzhikrylov_vector_t d_r_vec = NULL, d_z_vec = NULL;
    xianzhikrylov_handle_t handle = NULL;
    double *h_x = NULL, *h_r = NULL, *h_z = NULL, *h_ax = NULL;
    double *d_r = NULL, *d_z = NULL;
    xianzhikrylov_status_t st = XIANZHIKRYLOV_STATE_ERROR;
    double b_norm, r0_norm, r_last_norm = 0.0;
    int step, i, rc = 1;

    if (!build_bsr3_grid(&sys, 16, 16, 16)) goto done;
    if (!xk_gpu_rt_init(&gpu, 0)) goto done;
    gpu_ready = 1;

    h_x  = (double *)calloc((size_t)sys.scalar_n, sizeof(double));
    h_r  = (double *)calloc((size_t)sys.scalar_n, sizeof(double));
    h_z  = (double *)calloc((size_t)sys.scalar_n, sizeof(double));
    h_ax = (double *)calloc((size_t)sys.scalar_n, sizeof(double));
    if (!h_x || !h_r || !h_z || !h_ax) goto done;

    if (gpu.gpu_malloc((void **)&d_r, (size_t)sys.scalar_n * sizeof(double)) != 0 ||
        gpu.gpu_malloc((void **)&d_z, (size_t)sys.scalar_n * sizeof(double)) != 0)
        goto done;

    /* 26.51 BSR3: 32-bit int indices and diagonal_positions omitted (NULL/0). */
    memset(&mdata, 0, sizeof(mdata));
    mdata.abi_version = XIANZHIKRYLOV_ABI_VERSION;
    mdata.struct_size = sizeof(mdata);
    mdata.format = XIANZHIKRYLOV_BSR;
    mdata.value_type = XIANZHIKRYLOV_FP64;
    mdata.index_type = XIANZHIKRYLOV_INDEX_I32;
    mdata.block_size = 3;
    mdata.block_layout = XIANZHIKRYLOV_BLOCK_ROW_MAJOR;
    mdata.memory_space = XIANZHIKRYLOV_HOST;
    mdata.device_id = -1;
    mdata.rows = sys.block_rows;
    mdata.columns = sys.block_rows;
    mdata.entries = sys.block_nnz;
    mdata.row_offsets = xk_input(sys.rp, (size_t)(sys.block_rows + 1) * sizeof(int32_t));
    mdata.column_indices = xk_input(sys.ci, (size_t)sys.block_nnz * sizeof(int32_t));
    mdata.values = xk_input(sys.val, (size_t)sys.block_nnz * 9 * sizeof(double));

    if ((st = xianzhikrylov_create(0, &handle)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(handle, XIANZHIKRYLOV_CONFIG_FILE, config_path)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_matrix_create(&A, &mdata)) != XIANZHIKRYLOV_SUCCESS) goto done;

    /* Prepare BSR3 block ILU(0) once. */
    if ((st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_ANALYSIS, A, NULL, NULL)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_NUMERIC_PREPARE, A, NULL, NULL)) != XIANZHIKRYLOV_SUCCESS) goto done;

    /* Part 1: Repeated standalone APPLY_PRECONDITIONER on disjoint GPU vectors. */
    if ((st = xianzhikrylov_vector_create(&d_r_vec, sys.scalar_n, d_r, XIANZHIKRYLOV_FP64, XIANZHIKRYLOV_DEVICE)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_vector_create(&d_z_vec, sys.scalar_n, d_z, XIANZHIKRYLOV_FP64, XIANZHIKRYLOV_DEVICE)) != XIANZHIKRYLOV_SUCCESS) goto done;

    b_norm = vec_l2_norm(sys.scalar_n, sys.b);
    r0_norm = b_norm;
    for (step = 1; step <= 3; ++step) {
        bsr3_spmv_host(&sys, h_x, h_ax);
        for (i = 0; i < sys.scalar_n; ++i) h_r[i] = sys.b[i] - h_ax[i];
        if (!xk_gpu_h2d(&gpu, d_r, h_r, (size_t)sys.scalar_n * sizeof(double))) goto done;

        st = xianzhikrylov_execute(
            handle, XIANZHIKRYLOV_PHASE_APPLY_PRECONDITIONER, A, d_z_vec, d_r_vec);
        if (st != XIANZHIKRYLOV_SUCCESS) goto done;

        if (!xk_gpu_d2h(&gpu, h_z, d_z, (size_t)sys.scalar_n * sizeof(double))) goto done;
        for (i = 0; i < sys.scalar_n; ++i) h_x[i] += h_z[i];

        bsr3_spmv_host(&sys, h_x, h_ax);
        for (i = 0; i < sys.scalar_n; ++i) h_r[i] = sys.b[i] - h_ax[i];
        r_last_norm = vec_l2_norm(sys.scalar_n, h_r);
        printf("Standalone BSR3 ILU(0) apply step %d: rel_l2=%.6e\n", step, r_last_norm / b_norm);
    }
    if (!(r_last_norm < r0_norm * 0.1)) {
        fprintf(stderr, "Standalone preconditioner did not reduce residual as expected\n");
        goto done;
    }

    /* Part 2: Reuse the same prepared BSR3 factor for a full BiCGStab solve. */
    memset(h_x, 0, (size_t)sys.scalar_n * sizeof(double));
    if ((st = xianzhikrylov_vector_create(&b_host, sys.scalar_n, sys.b, XIANZHIKRYLOV_FP64, XIANZHIKRYLOV_HOST)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_vector_create(&x_host, sys.scalar_n, h_x, XIANZHIKRYLOV_FP64, XIANZHIKRYLOV_HOST)) != XIANZHIKRYLOV_SUCCESS) goto done;
    st = xianzhikrylov_execute(handle, XIANZHIKRYLOV_PHASE_SOLVE, A, x_host, b_host);
    if (st != XIANZHIKRYLOV_CONVERGED) goto done;

    if ((st = xianzhikrylov_print_info(handle)) != XIANZHIKRYLOV_SUCCESS) goto done;
    bsr3_spmv_host(&sys, h_x, h_ax);
    for (i = 0; i < sys.scalar_n; ++i) h_r[i] = sys.b[i] - h_ax[i];
    r_last_norm = vec_l2_norm(sys.scalar_n, h_r);
    printf("Independent BSR3 residual: relative_l2=%.12e %s\n",
           r_last_norm / b_norm, (r_last_norm / b_norm <= 1e-7) ? "PASS" : "FAIL");
    if (!(r_last_norm / b_norm <= 1e-7)) goto done;
    rc = 0;

done:
    if (rc) fprintf(stderr, "39_standalone_preconditioner_apply failed, status=%d\n", (int)st);
    if (handle && xianzhikrylov_destroy(handle) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    if (x_host) (void)xianzhikrylov_vector_destroy(x_host);
    if (b_host) (void)xianzhikrylov_vector_destroy(b_host);
    if (d_z_vec) (void)xianzhikrylov_vector_destroy(d_z_vec);
    if (d_r_vec) (void)xianzhikrylov_vector_destroy(d_r_vec);
    if (A) (void)xianzhikrylov_matrix_destroy(A);
    if (gpu_ready) {
        if (d_z) gpu.gpu_free(d_z);
        if (d_r) gpu.gpu_free(d_r);
        xk_gpu_rt_close(&gpu);
    }
    free(h_ax); free(h_z); free(h_r); free(h_x);
    bsr3_free(&sys);
    return rc;
}
