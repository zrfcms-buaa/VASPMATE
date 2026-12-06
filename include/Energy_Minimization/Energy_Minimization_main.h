#pragma once

enum MinMode {
	MODE_STO_INIT,       // random generation: strong repulsion, full breathing
	MODE_EVO_MUTATION    // evolutionary mutation: gentle push, damped breathing
};

struct MinParams {
	MinMode mode;
	double repulsion_scale;   // repulsive force strength
	double symprec;           // symmetry tolerance
	int    max_step;          // max iteration steps
	double cell_scale;        // virial scale factor (0 = disable)
	double cell_damping;      // virial breathing damping (1.0=full, 0.0=off)
	double cutoff_factor;     // covalent cutoff factor (0.6 default)
};

extern int Energy_Minimization_main(int argc, char* argv[]);

extern int Energy_Minimization_run(const char* input, const char* output, const MinParams& params);
