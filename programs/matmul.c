/*
 * Reference C source for programs/matmul.s -- the "before" version of the
 * tuning experiment.
 *
 * rv-tune ships a hand-written RV32IM assembly equivalent (matmul.s) assembled
 * by tools/miniasm.py because this machine has no riscv64-unknown-elf-gcc.
 * This file documents the algorithm that the assembly implements so the loop
 * interchange in matmul_tuned.c can be compared directly.
 *
 * i-j-k order: the innermost loop walks B column-wise, so each B access hits a
 * different cache line.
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
