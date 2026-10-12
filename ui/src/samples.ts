export interface SampleDef {
  id: string;
  label: string;
  file: string;
}

// JSON reports copied from results/ into ui/public/samples/ by
// scripts/copy_samples.sh.  Source files for the annotated view are bundled
// alongside them.
export const SAMPLES: SampleDef[] = [
  { id: 'matmul_before', label: 'matmul (i-j-k, before)', file: 'matmul_before.json' },
  { id: 'matmul_after', label: 'matmul (i-k-j, after)', file: 'matmul_after.json' },
  { id: 'branchy_notaken', label: 'branchy (always-not-taken)', file: 'branchy_notaken.json' },
  { id: 'branchy_2bit', label: 'branchy (2-bit predictor)', file: 'branchy_2bit.json' },
  { id: 'sum_array', label: 'sum_array', file: 'run_sum_array.json' },
  { id: 'fib', label: 'fib', file: 'run_fib.json' },
];
