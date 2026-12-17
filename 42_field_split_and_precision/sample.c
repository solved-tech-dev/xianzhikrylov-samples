/*
 * Sample 42: Coupled multi-physics field_split preconditioner (interleaved and
 * xianzhikrylov_set_field_map) plus solver.precision="float" on FP64 inputs (26.51).
 *
 * Builds a coupled 2-field 3D PDE CSR matrix (field 0 = pressure, field 1 =
 * transport) and runs three solves on the same host FP64 system:
 *   1. field_split with interleaved layout ([1, 1]) from config.json.
 *   2. field_split with layout="provided" using xianzhikrylov_set_field_map().
 *   3. Single-precision solve via "solver.precision": "float" on double inputs.
 */
#include "sample_common.h"
#include <stdio.h>

static int build_two_field_3d_csr(xk_matrix *m, int nx, int ny, int nz)
{
    int cells = nx * ny * nz;
    int n = cells * 2;
    int max_nnz = 16 * n;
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

    for (iz = 0; iz < nz; ++iz) {
        for (iy = 0; iy < ny; ++iy) {
            for (ix = 0; ix < nx; ++ix) {
                int c = (iz * ny + iy) * nx + ix;
                int nbrs[7], cnt = 0, k, f;
                if (iz > 0)      nbrs[cnt++] = c - nx * ny;
                if (iy > 0)      nbrs[cnt++] = c - nx;
                if (ix > 0)      nbrs[cnt++] = c - 1;
                nbrs[cnt++] = c;
                if (ix + 1 < nx) nbrs[cnt++] = c + 1;
                if (iy + 1 < ny) nbrs[cnt++] = c + nx;
                if (iz + 1 < nz) nbrs[cnt++] = c + nx * ny;

                for (f = 0; f < 2; ++f) {
                    int row = 2 * c + f;
                    m->row[row] = nnz;
                    for (k = 0; k < cnt; ++k) {
                        int nc = nbrs[k];
                        if (nc == c) {
                            /* Diagonal cell: strong diagonal + cross-field coupling. */
                            if (f == 0) {
                                m->col[nnz] = 2 * nc + 0; m->a[nnz++] = 7.20;
                                m->col[nnz] = 2 * nc + 1; m->a[nnz++] = -0.35;
                            } else {
                                m->col[nnz] = 2 * nc + 0; m->a[nnz++] = 0.25;
                                m->col[nnz] = 2 * nc + 1; m->a[nnz++] = 6.80;
                            }
                        } else {
                            double w = (f == 0) ? -1.0 : ((nc < c) ? -1.10 : -0.85);
                            m->col[nnz] = 2 * nc + f;
                            m->a[nnz++] = w;
                        }
                    }
                }
            }
        }
    }
    m->row[n] = nnz;
    m->h.entries = (uint64_t)nnz;

    for (ix = 0; ix < n; ++ix) {
        double sum = 0.0;
        int32_t k;
        for (k = m->row[ix]; k < m->row[ix + 1]; ++k) {
            double x_true = (m->col[k] % 2 == 0)
                ? (1.0 + 0.2 * sin((double)(m->col[k] % 53) * 0.1))
                : (0.8 + 0.15 * cos((double)(m->col[k] % 47) * 0.1));
            sum += m->a[k] * x_true;
        }
        m->b[ix] = sum;
    }
    return 1;
}

int main(int argc, char **argv)
{
    const char *config_path = argc > 2 ? argv[2] : "config.json";
    const char *provided_split_json =
        "{"
        "\"schema_version\":2,\"matrix_format\":\"csr\",\"block_size\":1,"
        "\"solver\":{"
          "\"method\":\"fgmres\",\"restart\":30,\"max_iterations\":500,"
          "\"relative_tolerance\":1e-8,\"initial_guess\":\"zero\","
          "\"verify_true_residual\":true,"
          "\"preconditioner\":{"
            "\"type\":\"field_split\","
            "\"fields\":{\"layout\":\"provided\"},"
            "\"mode\":\"multiplicative\","
            "\"splits\":["
              "{\"field\":0,\"preconditioner\":\"ilu0\"},"
              "{\"field\":1,\"preconditioner\":\"jacobi\"}"
            "]"
          "}"
        "}}";
    /* For host-buffer "precision":"float", pass "initial_guess":"provided" (with a
     * zeroed host buffer when starting from x=0) or use XIANZHIKRYLOV_DEVICE vectors. */
    const char *float_prec_json =
        "{"
        "\"schema_version\":2,\"matrix_format\":\"csr\",\"block_size\":1,"
        "\"solver\":{"
          "\"method\":\"fgmres\",\"preconditioner\":\"ilu0\",\"level\":2,"
          "\"restart\":30,\"max_iterations\":500,\"relative_tolerance\":1e-6,"
          "\"initial_guess\":\"provided\",\"precision\":\"float\","
          "\"verify_true_residual\":true"
        "}}";

    xk_matrix matrix = {0};
    xk_binding binding = {0};
    xk_solution solution = {0};
    int32_t *field_of_row = NULL;
    xianzhikrylov_handle_t h1 = NULL, h2 = NULL, h3 = NULL;
    xianzhikrylov_solve_info_t info;
    xianzhikrylov_status_t st = XIANZHIKRYLOV_STATE_ERROR;
    uint64_t i;
    int rc = 1;

    if (!build_two_field_3d_csr(&matrix, 16, 16, 16)) goto done;
    if (!xk_binding_make(&binding, &matrix, XIANZHIKRYLOV_CSR, 1)) goto done;
    if (!xk_solution_init(&solution, &matrix)) goto done;

    /* Case 1: field_split with interleaved layout from config.json. */
    puts("Case 1: field_split (layout=interleaved, mode=multiplicative)");
    if ((st = xianzhikrylov_create(0, &h1)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(h1, XIANZHIKRYLOV_CONFIG_FILE, config_path)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_execute(h1, XIANZHIKRYLOV_PHASE_ALL, binding.matrix_object, solution.vector_object, binding.rhs_object)) != XIANZHIKRYLOV_CONVERGED) goto done;
    if ((st = xianzhikrylov_print_info(h1)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if (!xk_verify(&matrix, &solution, 1e-7L)) goto done;

    /* Case 2: field_split with explicit row-to-field map via set_field_map(). */
    puts("Case 2: field_split (layout=provided via xianzhikrylov_set_field_map)");
    memset(solution.x, 0, (size_t)matrix.h.rows * sizeof(double));
    field_of_row = (int32_t *)malloc((size_t)matrix.h.rows * sizeof(int32_t));
    if (!field_of_row) goto done;
    for (i = 0; i < matrix.h.rows; ++i) field_of_row[i] = (int32_t)(i % 2);

    if ((st = xianzhikrylov_create(0, &h2)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(h2, XIANZHIKRYLOV_CONFIG_JSON, provided_split_json)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_set_field_map(h2, 2, (int64_t)matrix.h.rows, field_of_row, XIANZHIKRYLOV_HOST)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_execute(h2, XIANZHIKRYLOV_PHASE_ALL, binding.matrix_object, solution.vector_object, binding.rhs_object)) != XIANZHIKRYLOV_CONVERGED) goto done;
    if ((st = xianzhikrylov_print_info(h2)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if (!xk_verify(&matrix, &solution, 1e-7L)) goto done;

    /* Case 3: solver.precision="float" directly on FP64 double arrays. */
    puts("Case 3: solver.precision=\"float\" on FP64 host arrays (rtol=1e-6)");
    memset(solution.x, 0, (size_t)matrix.h.rows * sizeof(double));
    if ((st = xianzhikrylov_create(0, &h3)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_config_set(h3, XIANZHIKRYLOV_CONFIG_JSON, float_prec_json)) != XIANZHIKRYLOV_SUCCESS) goto done;
    if ((st = xianzhikrylov_execute(h3, XIANZHIKRYLOV_PHASE_ALL, binding.matrix_object, solution.vector_object, binding.rhs_object)) != XIANZHIKRYLOV_CONVERGED) goto done;
    memset(&info, 0, sizeof(info));
    info.abi_version = XIANZHIKRYLOV_SOLVE_INFO_ABI_VERSION;
    info.struct_size = sizeof(info);
    if ((st = xianzhikrylov_get_solve_info(h3, &info)) != XIANZHIKRYLOV_SUCCESS) goto done;
    printf("Float precision mode: effective_precision=%u iterations=%u solve=%.4fs\n",
           info.effective_precision, info.iterations, info.solve_seconds);
    if (info.effective_precision != 2u) {
        fprintf(stderr, "Expected effective_precision=2 (FLOAT), got %u\n", info.effective_precision);
        goto done;
    }
    if (!xk_verify(&matrix, &solution, 1e-5L)) goto done;
    rc = 0;

done:
    if (rc) fprintf(stderr, "42_field_split_and_precision failed, status=%d\n", (int)st);
    if (h3 && xianzhikrylov_destroy(h3) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    if (h2 && xianzhikrylov_destroy(h2) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    if (h1 && xianzhikrylov_destroy(h1) != XIANZHIKRYLOV_SUCCESS) rc = 1;
    free(field_of_row);
    xk_solution_free(&solution);
    xk_binding_free(&binding);
    xk_matrix_free(&matrix);
    return rc;
}
