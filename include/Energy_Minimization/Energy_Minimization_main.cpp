#include"QB/QB.h"
#include"QSPG/QSPG.h"
#include"Energy_Minimization_main.h"
#include<string.h>
#include<math.h>

static double covalent_radius(const char *ename)
{
	char sym[8];int k=0;
	while(ename[k]&&ename[k]>' '&&k<7){sym[k]=ename[k];k++;}
	sym[k]='\0';
	if(strcmp(sym,"H" )==0)return 0.31;if(strcmp(sym,"He")==0)return 0.28;
	if(strcmp(sym,"Li")==0)return 1.28;if(strcmp(sym,"Be")==0)return 0.96;
	if(strcmp(sym,"B" )==0)return 0.84;if(strcmp(sym,"C" )==0)return 0.76;
	if(strcmp(sym,"N" )==0)return 0.71;if(strcmp(sym,"O" )==0)return 0.66;
	if(strcmp(sym,"F" )==0)return 0.57;if(strcmp(sym,"Ne")==0)return 0.58;
	if(strcmp(sym,"Na")==0)return 1.66;if(strcmp(sym,"Mg")==0)return 1.41;
	if(strcmp(sym,"Al")==0)return 1.21;if(strcmp(sym,"Si")==0)return 1.11;
	if(strcmp(sym,"P" )==0)return 1.07;if(strcmp(sym,"S" )==0)return 1.05;
	if(strcmp(sym,"Cl")==0)return 1.02;if(strcmp(sym,"Ar")==0)return 1.06;
	if(strcmp(sym,"K" )==0)return 2.03;if(strcmp(sym,"Ca")==0)return 1.76;
	if(strcmp(sym,"Sc")==0)return 1.70;if(strcmp(sym,"Ti")==0)return 1.60;
	if(strcmp(sym,"V" )==0)return 1.53;if(strcmp(sym,"Cr")==0)return 1.39;
	if(strcmp(sym,"Mn")==0)return 1.39;if(strcmp(sym,"Fe")==0)return 1.32;
	if(strcmp(sym,"Co")==0)return 1.26;if(strcmp(sym,"Ni")==0)return 1.24;
	if(strcmp(sym,"Cu")==0)return 1.32;if(strcmp(sym,"Zn")==0)return 1.22;
	if(strcmp(sym,"Ga")==0)return 1.22;if(strcmp(sym,"Ge")==0)return 1.20;
	if(strcmp(sym,"As")==0)return 1.19;if(strcmp(sym,"Se")==0)return 1.20;
	if(strcmp(sym,"Br")==0)return 1.20;if(strcmp(sym,"Kr")==0)return 1.16;
	if(strcmp(sym,"Rb")==0)return 2.20;if(strcmp(sym,"Sr")==0)return 1.95;
	if(strcmp(sym,"Y" )==0)return 1.90;if(strcmp(sym,"Zr")==0)return 1.75;
	if(strcmp(sym,"Nb")==0)return 1.64;if(strcmp(sym,"Mo")==0)return 1.54;
	if(strcmp(sym,"Tc")==0)return 1.47;if(strcmp(sym,"Ru")==0)return 1.46;
	if(strcmp(sym,"Rh")==0)return 1.42;if(strcmp(sym,"Pd")==0)return 1.39;
	if(strcmp(sym,"Ag")==0)return 1.45;if(strcmp(sym,"Cd")==0)return 1.44;
	if(strcmp(sym,"In")==0)return 1.42;if(strcmp(sym,"Sn")==0)return 1.39;
	if(strcmp(sym,"Sb")==0)return 1.39;if(strcmp(sym,"Te")==0)return 1.38;
	if(strcmp(sym,"I" )==0)return 1.39;if(strcmp(sym,"Xe")==0)return 1.40;
	if(strcmp(sym,"Cs")==0)return 2.44;if(strcmp(sym,"Ba")==0)return 2.15;
	if(strcmp(sym,"La")==0)return 2.07;if(strcmp(sym,"Hf")==0)return 1.75;
	if(strcmp(sym,"Ta")==0)return 1.70;if(strcmp(sym,"W" )==0)return 1.62;
	if(strcmp(sym,"Re")==0)return 1.51;if(strcmp(sym,"Os")==0)return 1.44;
	if(strcmp(sym,"Ir")==0)return 1.41;if(strcmp(sym,"Pt")==0)return 1.36;
	if(strcmp(sym,"Au")==0)return 1.36;if(strcmp(sym,"Hg")==0)return 1.32;
	if(strcmp(sym,"Tl")==0)return 1.45;if(strcmp(sym,"Pb")==0)return 1.46;
	if(strcmp(sym,"Bi")==0)return 1.48;if(strcmp(sym,"Po")==0)return 1.40;
	if(strcmp(sym,"Ce")==0)return 2.04;if(strcmp(sym,"Pr")==0)return 2.03;
	if(strcmp(sym,"Nd")==0)return 2.01;if(strcmp(sym,"Sm")==0)return 1.98;
	if(strcmp(sym,"Eu")==0)return 1.98;if(strcmp(sym,"Gd")==0)return 1.96;
	if(strcmp(sym,"Tb")==0)return 1.94;if(strcmp(sym,"Dy")==0)return 1.92;
	if(strcmp(sym,"Ho")==0)return 1.92;if(strcmp(sym,"Er")==0)return 1.89;
	if(strcmp(sym,"Tm")==0)return 1.90;if(strcmp(sym,"Yb")==0)return 1.87;
	if(strcmp(sym,"Lu")==0)return 1.87;
	if(strcmp(sym,"Th")==0)return 2.06;if(strcmp(sym,"U" )==0)return 1.96;
	if(strcmp(sym,"Pu")==0)return 1.87;
	return 1.50;
}

static double pbc_distance(QB_tools *QB,int i,int j,double dir[3])
{
	double vecc[3],vecf[3];
	vecc[0]=QB->atom[j].x-QB->atom[i].x;
	vecc[1]=QB->atom[j].y-QB->atom[i].y;
	vecc[2]=QB->atom[j].z-QB->atom[i].z;
	QB_c2f(QB,vecc,vecf);
	vecf[0]-=round(vecf[0]);
	vecf[1]-=round(vecf[1]);
	vecf[2]-=round(vecf[2]);
	QB_f2c(QB,vecf,vecc);
	double dist=sqrt(vecc[0]*vecc[0]+vecc[1]*vecc[1]+vecc[2]*vecc[2]);
	if(dist>1e-12)
	{
		dir[0]=vecc[0]/dist;
		dir[1]=vecc[1]/dist;
		dir[2]=vecc[2]/dist;
	}
	else{dir[0]=dir[1]=dir[2]=0.0;}
	return dist;
}

static int find_sym_op(QSPGDataset *ds,int mother,int equiv,
                        double fpos_init[][3],double symprec)
{
	double best_dist2=1e10;int best_op=-1;
	for(int op=0;op<ds->n_operations;op++)
	{
		double new_fpos[3];
		for(int a=0;a<3;a++)
		{
			new_fpos[a]=ds->translations[op][a];
			for(int b=0;b<3;b++)
				new_fpos[a]+=ds->rotations[op][a][b]*fpos_init[mother][b];
			new_fpos[a]-=floor(new_fpos[a]);
		}
		double diff[3];
		for(int a=0;a<3;a++)
		{
			diff[a]=new_fpos[a]-fpos_init[equiv][a];
			diff[a]-=round(diff[a]);
		}
		double dist2=diff[0]*diff[0]+diff[1]*diff[1]+diff[2]*diff[2];
		if(dist2<best_dist2){best_dist2=dist2;best_op=op;}
	}
	double tol2=(symprec*5.0)*(symprec*5.0);
	return (best_dist2<tol2)?best_op:-1;
}

int Energy_Minimization_main(int argc, char* argv[])
{
	MinParams params;
	params.mode              = MODE_STO_INIT;
	params.max_step          = (int)QB_checkdat(argv[3]);
	params.repulsion_scale   = QB_checkdat(argv[4]);
	params.symprec           = (argc > 5) ? QB_checkdat(argv[5]) : 0.01;
	params.cell_scale        = (argc > 6) ? QB_checkdat(argv[6]) : 0.0;
	params.cutoff_factor     = (argc > 7) ? QB_checkdat(argv[7]) : 0.6;
	params.cell_damping      = 1.0;

	return Energy_Minimization_run(argv[1], argv[2], params);
}

int Energy_Minimization_run(const char* input, const char* output, const MinParams& params)
{
	QB_tools QB;
	QB_init(&QB);
	QB_read_file(&QB, input);

	int    max_step      = params.max_step;
	double scale         = params.repulsion_scale;
	double symprec       = params.symprec;
	double cell_scale    = params.cell_scale;
	double cutoff_factor = params.cutoff_factor;
	double cell_damping  = params.cell_damping;

	QSPGDataset *ds = NULL;
	QSPG_get_symmetry(&QB, &ds, symprec);
	if (!ds || ds->n_atoms == 0)
	{
		if (ds) { QSPGDataset_free_dataset(ds); ds = NULL; }
		QB_vector *vel = (QB_vector*)malloc(QB.TotalNumber * sizeof(QB_vector));
		double vecc[3]; double vecf[3]; double dis; double force;
		int active_flag;
		for (int ii = 0; ii < max_step; ii++)
		{
			active_flag = 0;
			for (int i = 0; i < QB.TotalNumber; i++)
				vel[i].x = vel[i].y = vel[i].z = 0;
			for (int i = 0; i < QB.TotalNumber; i++)
			for (int j = i + 1; j < QB.TotalNumber; j++)
			{
				vecc[0] = QB.atom[j].x - QB.atom[i].x;
				vecc[1] = QB.atom[j].y - QB.atom[i].y;
				vecc[2] = QB.atom[j].z - QB.atom[i].z;
				QB_c2f(&QB, vecc, vecf);
				while (vecf[0] > 0.5)vecf[0] -= 1;
				while (vecf[1] > 0.5)vecf[1] -= 1;
				while (vecf[2] > 0.5)vecf[2] -= 1;
				while (vecf[0] < -0.5)vecf[0] += 1;
				while (vecf[1] < -0.5)vecf[1] += 1;
				while (vecf[2] < -0.5)vecf[2] += 1;
				QB_f2c(&QB, vecf, vecc);
				dis = 1.0 / sqrt(vecc[0] * vecc[0] + vecc[1] * vecc[1] + vecc[2] * vecc[2]);
				{
					force = -scale * dis * dis;
					vel[i].x += vecc[0] * force;
					vel[i].y += vecc[1] * force;
					vel[i].z += vecc[2] * force;
					vel[j].x -= vecc[0] * force;
					vel[j].y -= vecc[1] * force;
					vel[j].z -= vecc[2] * force;
					active_flag = 1;
				}
			}
			for (int i = 0; i < QB.TotalNumber; i++)
			{
				QB.atom[i].x += vel[i].x;
				QB.atom[i].y += vel[i].y;
				QB.atom[i].z += vel[i].z;
				QB_wrap(&QB, i);
			}
			if (!active_flag)break;
		}
		free(vel);
		for (int i = 0; i < QB.TotalNumber; i++) { QB_wrap(&QB, i); }
		QB_dump_vasp_Direct(&QB, output);
		return 0;
	}

	int n_atoms = QB.TotalNumber;
	if (n_atoms != ds->n_atoms)
	{
		QSPGDataset_free_dataset(ds);
		QB_dump_vasp_Direct(&QB, output);
		return 0;
	}
	int *is_mother = (int*)malloc(n_atoms * sizeof(int));
	int *mother_idx = (int*)malloc(n_atoms * sizeof(int));
	int n_mothers = 0;
	for (int i = 0; i < n_atoms; i++)
	{
		if (ds->equivalent_atoms[i] == i)
		{
			is_mother[i] = 1;
			mother_idx[i] = n_mothers;
			n_mothers++;
		}
		else
		{
			is_mother[i] = 0;
			mother_idx[i] = -1;
		}
	}

	double(*fpos_init)[3] = (double(*)[3])malloc(n_atoms * sizeof(double[3]));
	double *atom_radius = (double*)malloc(n_atoms * sizeof(double));
	for (int i = 0; i < n_atoms; i++)
	{
		double cpos[3] = { QB.atom[i].x, QB.atom[i].y, QB.atom[i].z };
		QB_c2f(&QB, cpos, fpos_init[i]);
		char ename[32];
		QB_load_elename(&QB, QB.atom[i].type - 1, ename);
		atom_radius[i] = covalent_radius(ename);
	}

	typedef struct { int mother; int op; } SymMap;
	SymMap *sym_map = (SymMap*)malloc(n_atoms * sizeof(SymMap));
	int map_failures = 0;
	for (int j = 0; j < n_atoms; j++)
	{
		if (is_mother[j])
		{
			sym_map[j].mother = j;
			sym_map[j].op = -1;
		}
		else
		{
			int mother = ds->equivalent_atoms[j];
			sym_map[j].mother = mother;
			sym_map[j].op = find_sym_op(ds, mother, j, fpos_init, symprec);
			if (sym_map[j].op < 0)map_failures++;
		}
	}
	if (map_failures > 0)
	{
		free(is_mother); free(mother_idx); free(fpos_init);
		free(atom_radius); free(sym_map);
		QSPGDataset_free_dataset(ds);
		QB_dump_vasp_Direct(&QB, output);
		return 0;
	}

	double *au_vel = (double*)calloc(n_mothers * 3, sizeof(double));
	double *virial = (double*)calloc(9, sizeof(double));
	double dir[3];
	double dist;
	double force_mag;
	double cutoff;
	int active_flag;

	double max_expand = 1.02;
	if (params.mode == MODE_EVO_MUTATION) {
		max_expand = 1.0 + cell_damping * 0.02;
	}

	for (int step = 0; step < max_step; step++)
	{
		active_flag = 0;
		for (int m = 0; m < n_mothers * 3; m++)au_vel[m] = 0.0;
		for (int v = 0; v < 9; v++)virial[v] = 0.0;

		for (int i = 0; i < n_atoms; i++)
		for (int j = i + 1; j < n_atoms; j++)
		{
			dist = pbc_distance(&QB, i, j, dir);

			cutoff = cutoff_factor * (atom_radius[i] + atom_radius[j]);
			if (dist > cutoff)continue;

			if (dist < 1e-8)dist = 1e-8;
			force_mag = -scale / (dist * dist);

			int mother_i = ds->equivalent_atoms[i];
			int mother_j = ds->equivalent_atoms[j];

			double fx = force_mag * dir[0];
			double fy = force_mag * dir[1];
			double fz = force_mag * dir[2];

			if (is_mother[mother_i])
			{
				int mi = mother_idx[mother_i];
				au_vel[mi * 3 + 0] += fx;
				au_vel[mi * 3 + 1] += fy;
				au_vel[mi * 3 + 2] += fz;
			}
			if (is_mother[mother_j])
			{
				int mj = mother_idx[mother_j];
				au_vel[mj * 3 + 0] -= fx;
				au_vel[mj * 3 + 1] -= fy;
				au_vel[mj * 3 + 2] -= fz;
			}

			double rx = dir[0] * dist;
			double ry = dir[1] * dist;
			double rz = dir[2] * dist;
			virial[0] += fx * rx; virial[1] += fx * ry; virial[2] += fx * rz;
			virial[3] += fy * rx; virial[4] += fy * ry; virial[5] += fy * rz;
			virial[6] += fz * rx; virial[7] += fz * ry; virial[8] += fz * rz;

			active_flag = 1;
		}

		if (!active_flag)break;

		for (int i = 0; i < n_atoms; i++)
		{
			if (!is_mother[i])continue;
			int mi = mother_idx[i];
			QB.atom[i].x += au_vel[mi * 3 + 0];
			QB.atom[i].y += au_vel[mi * 3 + 1];
			QB.atom[i].z += au_vel[mi * 3 + 2];
			QB_wrap(&QB, i);
		}

		for (int j = 0; j < n_atoms; j++)
		{
			if (is_mother[j])continue;
			int mother = sym_map[j].mother;
			int op = sym_map[j].op;
			if (op < 0)continue;

			double m_cpos[3] = { QB.atom[mother].x, QB.atom[mother].y, QB.atom[mother].z };
			double m_fpos[3];
			QB_c2f(&QB, m_cpos, m_fpos);

			double new_fpos[3];
			for (int a = 0; a < 3; a++)
			{
				new_fpos[a] = ds->translations[op][a];
				for (int b = 0; b < 3; b++)
					new_fpos[a] += ds->rotations[op][a][b] * m_fpos[b];
				new_fpos[a] -= floor(new_fpos[a]);
				if (new_fpos[a] >= 1.0)new_fpos[a] -= 1.0;
				if (new_fpos[a] < 0.0)new_fpos[a] += 1.0;
			}

			double new_cpos[3];
			QB_f2c(&QB, new_fpos, new_cpos);
			QB.atom[j].x = new_cpos[0];
			QB.atom[j].y = new_cpos[1];
			QB.atom[j].z = new_cpos[2];
		}

		if (cell_scale > 0.0)
		{
			double trace = virial[0] + virial[4] + virial[8];
			if (trace > 1e-12)
			{
				double expand_factor = 1.0 + (cell_scale * trace);

				if (expand_factor > max_expand) expand_factor = max_expand;

				for (int a = 0; a < 3; a++)
				{
					for (int b = 0; b < 3; b++)
					{
						QB.mat[a][b] *= expand_factor;
					}
				}
			}
		}
	}

	free(is_mother);
	free(mother_idx);
	free(fpos_init);
	free(atom_radius);
	free(sym_map);
	free(au_vel);
	free(virial);
	QSPGDataset_free_dataset(ds);

	for (int i = 0; i < QB.TotalNumber; i++)
	{
		QB_wrap(&QB, i);
	}
	QSPG_refined(&QB, &QB, symprec);
	QB_dump_vasp_Direct(&QB, output);
	return 0;
}
