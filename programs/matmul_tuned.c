/*
 * The same multiplication in i-k-j order: the innermost loop walks B and C along a row.
 * matmul_tuned.s is the same in assembly.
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
