/*
 * 32x32 matrix multiplication, i-j-k order: the innermost loop walks B down a column,
 * so each access to B is in another cache line. matmul.s is the same in assembly.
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
    for (int j = 0; j < N; ++j) {
      int sum = 0;
      for (int k = 0; k < N; ++k) {
        sum += A[i * N + k] * B[k * N + j];
      }
      C[i * N + j] = sum;
    }
  }
  result = C[0];
  return 0;
}
