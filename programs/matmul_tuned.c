/*
 * Reference C source for programs/matmul_tuned.s -- the "after" version.
 *
 * i-k-j order: B and C are now traversed contiguously in the innermost loop and
 * A[i*N+k] is loop-invariant, which dramatically improves D-cache locality.
 *
 * See programs/matmul.c for the note about the no-toolchain fallback.
 */
#define N 32

int A[N * N];
int B[N * N];
int C[N * N];
volatile int result;

int main(void) {
  for (int i = 0; i < N * N; ++i) {
    A[i] = i;
    B[i] = i;
  }
  for (int i = 0; i < N; ++i) {
    for (int j = 0; j < N; ++j) C[i * N + j] = 0;
    for (int k = 0; k < N; ++k) {
      int aik = A[i * N + k];
      for (int j = 0; j < N; ++j) {
        C[i * N + j] += aik * B[k * N + j];
      }
    }
  }
  result = C[0];
  return 0;
}
