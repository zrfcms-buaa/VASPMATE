#include"../../include/Stochastics_include/variant.h"
#include"../../include/Stochastics_include/generate.h"
#include"../../include/Stochastics_include/icsd_proto.h"
#include <vector>
#include <cstdlib>
#include <algorithm>
#include "../../include/Stochastics_include/wyckoff_db.h"
#define MAX_SITE_3D 4096
#define SYMPREC 1e-3
using namespace std;
const double MY_PI = acos(-1);

#define STO_DEBUG 0

#if STO_DEBUG
#define DEBUG_LOG(...) fprintf(stderr, __VA_ARGS__)
#else
#define DEBUG_LOG(...) do {} while (0)
#endif
static std::vector<int> compatible_sg_list;
static bool is_sg_pool_ready = false;
static std::vector<int> last_target_sys;
static std::vector<int> last_target_sg;
static std::vector<int> last_atom_counts;

double get_empirical_volume(int atomic_number) {
    static const double empirical_volumes[119] = {
        0.0,   // 0: Dummy
        5.0,   // 1: H
        15.0,  // 2: He
        21.6,  // 3: Li
        8.1,   // 4: Be
        7.6,   // 5: B
        5.7,   // 6: C
        5.0,   // 7: N
        11.0,  // 8: O
        11.0,  // 9: F
        20.0,  // 10: Ne
        39.4,  // 11: Na
        23.2,  // 12: Mg
        16.6,  // 13: Al
        20.0,  // 14: Si
        28.0,  // 15: P
        25.8,  // 16: S
        30.0,  // 17: Cl
        35.0,  // 18: Ar
        75.3,  // 19: K
        43.5,  // 20: Ca
        25.0,  // 21: Sc
        17.6,  // 22: Ti
        13.9,  // 23: V
        12.0,  // 24: Cr
        12.2,  // 25: Mn
        11.8,  // 26: Fe
        11.1,  // 27: Co
        10.9,  // 28: Ni
        11.8,  // 29: Cu
        15.2,  // 30: Zn
        19.6,  // 31: Ga
        22.6,  // 32: Ge
        21.5,  // 33: As
        27.3,  // 34: Se
        35.0,  // 35: Br
        40.0,  // 36: Kr
        92.4,  // 37: Rb
        56.1,  // 38: Sr
        33.0,  // 39: Y
        23.3,  // 40: Zr
        18.0,  // 41: Nb
        15.6,  // 42: Mo
        14.3,  // 43: Tc
        13.5,  // 44: Ru
        13.8,  // 45: Rh
        14.7,  // 46: Pd
        17.1,  // 47: Ag
        21.6,  // 48: Cd
        26.1,  // 49: In
        27.0,  // 50: Sn
        30.2,  // 51: Sb
        34.0,  // 52: Te
        42.0,  // 53: I
        50.0,  // 54: Xe
        117.0, // 55: Cs
        63.0   // 56: Ba
    };

    if (atomic_number > 0 && atomic_number <= 56) {
        return empirical_volumes[atomic_number];
    } else if (atomic_number > 56 && atomic_number <= 71) {
        return 32.0;
    } else if (atomic_number > 71 && atomic_number <= 86) {
        return 22.0;
    } else if (atomic_number > 86) {
        return 35.0;
    }
    return 15.0;
}

int get_crystal_system(int sg) {
    if (sg >= 1 && sg <= 2) return 1;       // Triclinic
    if (sg >= 3 && sg <= 15) return 2;      // Monoclinic
    if (sg >= 16 && sg <= 74) return 3;     // Orthorhombic
    if (sg >= 75 && sg <= 142) return 4;    // Tetragonal
    if (sg >= 143 && sg <= 167) return 5;   // Trigonal
    if (sg >= 168 && sg <= 194) return 6;   // Hexagonal
    if (sg >= 195 && sg <= 230) return 7;   // Cubic
    return 0;
}


// --- Wyckoff DB helpers (new, based on wyckoff_db.h) ---

static inline const WyckoffSite* get_sites_for_sg(int sg, int& num_sites) {
    const SpaceGroupDB& db = Wyckoff_Database[sg - 1];
    num_sites = db.num_sites;
    return db.sites;
}

static inline bool is_special_position(const WyckoffSite* site) {
    return site->dof == 0;
}

static void generate_wyckoff_orbit(const WyckoffSite* site, double u, double v, double w,
                                   vector<vector<double>>& out_coords) {
    out_coords.clear();
    out_coords.reserve(site->multiplicity);
    for (int op = 0; op < site->num_ops; op++) {
        const WyckoffOp& wo = site->ops[op];
        double x = wo.M[0][0]*u + wo.M[0][1]*v + wo.M[0][2]*w + wo.T[0];
        double y = wo.M[1][0]*u + wo.M[1][1]*v + wo.M[1][2]*w + wo.T[1];
        double z = wo.M[2][0]*u + wo.M[2][1]*v + wo.M[2][2]*w + wo.T[2];
        x -= floor(x); y -= floor(y); z -= floor(z);
        out_coords.push_back({x, y, z});
    }
}

static inline double get_covalent_radius(int atomic_number) {
    static const double radii[119] = {
        0.00, 0.31, 0.28, 1.28, 0.96, 0.84, 0.76, 0.71, 0.66, 0.57,
        0.58, 1.66, 1.41, 1.21, 1.11, 1.07, 1.05, 1.02, 1.06,
        2.03, 1.76, 1.70, 1.60, 1.53, 1.39, 1.39, 1.32, 1.26, 1.24, 1.32, 1.22,
        1.22, 1.20, 1.19, 1.20, 1.20, 1.16,
        2.20, 1.95, 1.90, 1.75, 1.64, 1.54, 1.47, 1.46, 1.42, 1.39, 1.45, 1.44,
        1.42, 1.39, 1.39, 1.38, 1.39, 1.40,
        2.44, 2.15, 2.07,
        2.04, 2.03, 2.01, 1.98, 1.98, 1.96, 1.94, 1.92, 1.92, 1.89, 1.90, 1.87, 1.87,
        1.75, 1.70, 1.62, 1.51, 1.44, 1.41, 1.36, 1.36, 1.32,
        1.45, 1.46, 1.48, 1.40, 2.06, 1.96, 1.87,
    };
    if (atomic_number < 0 || atomic_number > 118) return 1.50;
    return radii[atomic_number];
}

// --- PyXtal-style: enumerate multiplicity partitions, randomly pick one ---
struct WycPartState {
    int   mult;     // multiplicity value
    int   max_use;  // max times this multiplicity can be used
};

struct WycSolution {
    vector<int> counts;  // how many of each multiplicity used
};

static void wyc_enumerate(const vector<WycPartState>& basis, int pos, int rem,
                          vector<int>& cur, vector<WycSolution>& sols) {
    if (rem == 0) { WycSolution s; s.counts = cur; sols.push_back(s); return; }
    if (pos >= (int)basis.size()) return;
    int m = basis[pos].mult;
    int max_c = basis[pos].max_use;
    if (max_c > rem / m) max_c = rem / m;
    for (int c = max_c; c >= 0; c--) {
        cur.push_back(c);
        wyc_enumerate(basis, pos + 1, rem - c * m, cur, sols);
        cur.pop_back();
    }
}

static int max_use_for_mult(int m, int target, const WyckoffSite* sites, int num_sites, const vector<bool>& used_special) {
    int special_avail = 0;
    bool has_general = false;
    for (int i = 0; i < num_sites; i++) {
        if (sites[i].multiplicity == m) {
            if (is_special_position(&sites[i])) {
                if (!used_special[i]) special_avail++;
            } else {
                has_general = true;
            }
        }
    }
    if (has_general) return target / m;
    return min(target / m, special_avail);
}

static bool find_wyckoff_combo_random(const WyckoffSite* sites, int num_sites,
    int target, vector<int>& selected, vector<bool>& used_special, int) {

    vector<WycPartState> basis;
    for (int i = 0; i < num_sites; i++) {
        int m = sites[i].multiplicity;
        if (m > target) continue;
        bool found = false;
        for (int b = 0; b < (int)basis.size(); b++) {
            if (basis[b].mult == m) { found = true; break; }
        }
        if (!found) {
            WycPartState ps;
            ps.mult = m;
            ps.max_use = max_use_for_mult(m, target, sites, num_sites, used_special);
            if (ps.max_use > 0) basis.push_back(ps);
        }
    }

    vector<WycSolution> sols;
    vector<int> cur;
    wyc_enumerate(basis, 0, target, cur, sols);
    if (sols.empty()) return false;

    WycSolution& sol = sols[rand() % sols.size()];

    // Shuffle site order for random mapping
    vector<int> avail_sites(num_sites);
    for(int i = 0; i < num_sites; i++) avail_sites[i] = i;
    for(int i = num_sites - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        swap(avail_sites[i], avail_sites[j]);
    }

    for (int b = 0; b < (int)basis.size(); b++) {
        int need = sol.counts[b];
        if (need == 0) continue;
        int m = basis[b].mult;
        for (int i : avail_sites) {
            if (need <= 0) break;
            if (sites[i].multiplicity != m) continue;
            bool is_sp = is_special_position(&sites[i]);
            if (is_sp && used_special[i]) continue;
            if (is_sp) used_special[i] = true;
            selected.push_back(i);
            need--;
        }
    }
    return true;
}

// --- Greedy first-match Wyckoff combo (used for pre-filtering only) ---
static bool find_wyckoff_combo(const WyckoffSite* sites, int num_sites,
                                int target, vector<int>& selected,
                                vector<bool>& used_special, int start) {
    if (target == 0) return true;
    if (target < 0) return false;
    for (int i = start; i < num_sites; i++) {
        int mult = sites[i].multiplicity;
        if (is_special_position(&sites[i]) && used_special[i]) continue;
        if (mult <= target) {
            selected.push_back(i);
            if (is_special_position(&sites[i])) used_special[i] = true;
            if (find_wyckoff_combo(sites, num_sites, target - mult, selected, used_special, i))
                return true;
            selected.pop_back();
            if (is_special_position(&sites[i])) used_special[i] = false;
        }
    }
    return false;
}

static bool check_collision_27mirror(const vector<vector<double>>& all_coords,
                                      const vector<double>& radii,
                                      double lattice[3][3], double min_ratio) {
    int n = (int)all_coords.size();
    vector<vector<double>> cart(n, vector<double>(3));
    for (int idx = 0; idx < n; idx++) {
        double x = all_coords[idx][0], y = all_coords[idx][1], z = all_coords[idx][2];
        cart[idx][0] = lattice[0][0]*x + lattice[0][1]*y + lattice[0][2]*z;
        cart[idx][1] = lattice[1][0]*x + lattice[1][1]*y + lattice[1][2]*z;
        cart[idx][2] = lattice[2][0]*x + lattice[2][1]*y + lattice[2][2]*z;
    }
    for (int i = 0; i < n; i++) {
        for (int j = i+1; j < n; j++) {
            double min_dist2 = 1e100;
            for (int dx = -1; dx <= 1; dx++) {
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dz = -1; dz <= 1; dz++) {
                        double cx = cart[j][0] + dx*lattice[0][0] + dy*lattice[0][1] + dz*lattice[0][2];
                        double cy = cart[j][1] + dx*lattice[1][0] + dy*lattice[1][1] + dz*lattice[1][2];
                        double cz = cart[j][2] + dx*lattice[2][0] + dy*lattice[2][1] + dz*lattice[2][2];
                        double d2 = (cart[i][0]-cx)*(cart[i][0]-cx)+(cart[i][1]-cy)*(cart[i][1]-cy)+(cart[i][2]-cz)*(cart[i][2]-cz);
                        if (d2 < min_dist2) min_dist2 = d2;
                    }
                }
            }
            double limit = (radii[i] + radii[j]) * min_ratio;
            if (min_dist2 < limit * limit) return false;
        }
    }
    return true;
}

string GetValueAfterEqual(char buf[])
{
	int iat = 0;
	string value;
	for (int i = 0; i < strlen(buf); i++)
	{
		if (buf[i] == '#')
			break;
		if (buf[i] == '=')
			iat = 1;
		if (iat)
		{
			if (buf[i] != '=' && buf[i] != ' ' && buf[i] != '\t' && buf[i] != '\n' && buf[i] != '\r')
				value.push_back(buf[i]);
		}
	}
	return value;
}

void write_POTCAT(int atom[], int num)
{
	FILE* fp_POT = fopen("evops.in", "r");
	char route[80] = { 0 };
	while (!feof(fp_POT))
	{
		char temp[80];
		fgets(temp, 80, fp_POT);
		if (strstr(temp, "POT_DIR"))
			strcpy(route, GetValueAfterEqual(temp).c_str());
	}
	for (int i = 0; i < num; i++)
	{
		char arg[100];
		sprintf(arg, "cat  %s/POT_%d  >> POTCAR", route, atom[i]);
		system(arg);
	}
}

void read(const char poscar[], int atom[], int& num)
{
	FILE* fp_olog = fopen("olog", "at+");
	FILE* fp = fopen(poscar, "r");
	if (fp == NULL) fprintf(fp_olog, "cannot open %s \n", poscar);
	char   title[MAX_FNAME];                   // title of the system
	double latt;                     // Scaling Lattice parameter 
	int    ifix;                     // Select 0 or normal 1
	int    iflg;                     // Direct 0 or Cartes 1
	int    nant[2];                      // nant[0];nant[1] number of atoms and types
	int    typenum[MAX_NELEM];                 // number of atoms for each ion type
	int    elemnum[MAX_NELEM];                 // atomic number of each element
	char   elemsym[MAX_NELEM][3];              // atomic symbol of each element
	double vec[3][3];                 // lattice vectors
	double(*xyz)[3] = new double[MAX_NATOM][3];  // atomic coordinate
	char(*fix)[3] = new char[MAX_NATOM][3];  // Selective fix on each atom
	readposcar(fp,
		title,                   // title of the system
		latt,                     // Scaling Lattice parameter 
		ifix,                     // Select 0 or normal 1
		iflg,                     // Direct 0 or Cartes 1
		nant,                      // nant[0],nant[1] number of atoms and types
		typenum,                 // number of atoms for each ion type
		elemnum,                 // atomic number of each element
		elemsym,              // atomic symbol of each element
		vec,                 // lattice vectors
		xyz,                  // atomic coordinates
		fix);                 // Selective fix on each atom
	fclose(fp);
	num = nant[1];
	for (int i = 0; i < num; i++)
		atom[i] = elemnum[i];
	fclose(fp_olog);
	delete[] xyz;
	delete[] fix;
}

void gene_first_population()  // , const char *ratio)
{
	FILE* fp_olog = fopen("../olog", "at+");
	static int counts = 0;
	counts += 1;
	fprintf(fp_olog, "first generation: pid:	%d counts %d \n", getpid(), counts);
	// cd prototype libiary 
	char lib_dir[MAX_FNAME];
	//		strcat( lib_dir,ratio);
	// access all structue and  substitute
	FILE* fp1;
	FILE* fp2;
	char   title[MAX_FNAME];                   // title of the system
	double latt;                     // Scaling Lattice parameter 
	int    ifix;                     // Select 0 or normal 1
	int    iflg;                     // Direct 0 or Cartes 1
	int    nant[2];                      // nant[0];nant[1] number of atoms and types
	int    typenum[MAX_NELEM];                 // number of atoms for each ion type
	int    elemnum[MAX_NELEM];                 // atomic number of each element
	char   elemsym[MAX_NELEM][3];              // atomic symbol of each element
	double vec[3][3];                 // lattice vectors
	double(*xyz)[3] = new double[MAX_NATOM][3];  // atomic coordinate
	char(*fix)[3] = new char[MAX_NATOM][3];  // Selective fix on each atom
	char name[9];
	int j = 0;
	DIR* dir_ptr;
	struct dirent* direntp;
	if ((dir_ptr = opendir("../lib/")) == NULL)
		fprintf(fp_olog, "lib cannot open\n");
	else
	{
		FILE* fp3 = fopen("../corre", "w");
		vector<string> filename;
		while ((direntp = readdir(dir_ptr)) != NULL)
		{
			string str1(direntp->d_name);
			if (str1 == "." || str1 == "..") continue;
			filename.push_back(str1);
		}
		sort(filename.begin(), filename.end(), [](string file1, string file2) {
			return atoi(file1.substr(0, file1.find('.')).c_str()) < atoi(file2.substr(0, file2.find('.')).c_str());
			});
		for (string name : filename)
		{
			string bin = "../lib/" + name;
			fp1 = fopen(bin.c_str(), "r");
			readposcar(fp1,
				title,                   // title of the system
				latt,                     // Scaling Lattice parameter 
				ifix,                     // Select 0 or normal 1
				iflg,                     // Direct 0 or Cartes 1
				nant,                      // nant[0],nant[1] number of atoms and types
				typenum,                 // number of atoms for each ion type
				elemnum,                 // atomic number of each element
				elemsym,              // atomic symbol of each element
				vec,                 // lattice vectors
				xyz,                  // atomic coordinates
				fix);                 // Selective fix on each atom
			fclose(fp1);
			fprintf(fp_olog, "reading:%s %d\n", name.c_str(), j);
			string savefile = "1st_" + to_string(j++);
			strcpy(title, " 1th generation");
			fprintf(fp3, "%s:	%s\n", savefile.c_str(), bin.c_str());
			//fp2=fopen(direntp->d_name,"w");
			fp2 = fopen(savefile.c_str(), "w");
			//fprintf(fp2,"%s %s\n",elemsym[0],elemsym[1] );
			savposcar(fp2,
				title,                   // title of the system
				latt,                     // Scaling Lattice parameter 
				ifix,                     // Select 0 or normal 1
				iflg,                     // Direct 0 or Cartes 1
				nant,                      // nant[0],nant[1] number of atoms and types
				typenum,                 // number of atoms for each ion type
				elemnum,                 // atomic number of each element
				elemsym,              // atomic symbol of each element
				vec,                 // lattice vectors
				xyz,                  // atomic coordinates
				fix);   				// Selective fix on each atom
			fclose(fp2);
		}
		fclose(fp_olog);
		fclose(fp3);
		closedir(dir_ptr);
	}
	delete[] xyz;
	delete[] fix;
}

void getbox(int mode, int R_flag, double lattice[3][3], double ia, double ib, double ic, double ialpha, double ibeta, double igamma)
{
	double metric[3][3];
	metric[0][0] = ia * ia;
	metric[0][1] = ia * ib * cos(igamma / 180 * MY_PI);
	metric[0][2] = ia * ic * cos(ibeta / 180 * MY_PI);
	metric[1][0] = ia * ib * cos(igamma / 180 * MY_PI);
	metric[1][1] = ib * ib;
	metric[1][2] = ib * ic * cos(ialpha / 180 * MY_PI);
	metric[2][0] = ia * ic * cos(ibeta / 180 * MY_PI);
	metric[2][1] = ib * ic * cos(ialpha / 180 * MY_PI);
	metric[2][2] = ic * ic;

	if (mode == 1)//set_tricli(lattice, metric);
	{
		double a, b, c, alpha, beta, gamma, cg, cb, ca, sg;

		a = sqrt(metric[0][0]);
		b = sqrt(metric[1][1]);
		c = sqrt(metric[2][2]);
		alpha = acos(metric[1][2] / b / c);
		beta = acos(metric[0][2] / a / c);
		gamma = acos(metric[0][1] / a / b);

		cg = cos(gamma);
		cb = cos(beta);
		ca = cos(alpha);
		sg = sin(gamma);

		lattice[0][0] = a;
		lattice[0][1] = b * cg;
		lattice[0][2] = c * cb;
		lattice[1][1] = b * sg;
		lattice[1][2] = c * (ca - cb * cg) / sg;
		lattice[2][2] = c * sqrt(1 - ca * ca - cb * cb - cg * cg +
			2 * ca * cb * cg) / sg;
	}

	if (mode == 2)//set_monocli(lattice, metric);
	{
		/* Lattice is expected to be C centring */
		double a, b, c, beta;

		a = sqrt(metric[0][0]);
		b = sqrt(metric[1][1]);
		c = sqrt(metric[2][2]);
		lattice[0][0] = a;
		lattice[1][1] = b;
		beta = acos(metric[0][2] / a / c);
		lattice[0][2] = c * cos(beta);
		lattice[2][2] = c * sin(beta);
	}

	if (mode == 3)//set_ortho(lattice, metric);
	{
		double a, b, c;
		a = sqrt(metric[0][0]);
		b = sqrt(metric[1][1]);
		c = sqrt(metric[2][2]);
		lattice[0][0] = a;
		lattice[1][1] = b;
		lattice[2][2] = c;
	}

	if (mode == 4)//set_tetra(lattice, metric);
	{
		double a, b, c;
		a = sqrt(metric[0][0]);
		b = sqrt(metric[1][1]);
		c = sqrt(metric[2][2]);
		lattice[0][0] = (a + b) / 2;
		lattice[1][1] = (a + b) / 2;
		lattice[2][2] = c;
	}

	if (mode == 5)//set_rhomb(lattice, metric);
	{
		if (R_flag)
		{
			double a, b, c, angle, ahex, chex;

			a = sqrt(metric[0][0]);
			b = sqrt(metric[1][1]);
			c = sqrt(metric[2][2]);
			angle = acos((metric[0][1] / a / b +
				metric[0][2] / a / c +
				metric[1][2] / b / c) / 3);

			/* Reference, http://cst-www.nrl.navy.mil/lattice/struk/rgr.html */
			ahex = 2 * (a + b + c) / 3 * sin(angle / 2);
			chex = (a + b + c) / 3 * sqrt(3 * (1 + 2 * cos(angle)));
			lattice[0][0] = ahex / 2;
			lattice[1][0] = -ahex / (2 * sqrt(3));
			lattice[2][0] = chex / 3;
			lattice[1][1] = ahex / sqrt(3);
			lattice[2][1] = chex / 3;
			lattice[0][2] = -ahex / 2;
			lattice[1][2] = -ahex / (2 * sqrt(3));
			lattice[2][2] = chex / 3;
		}
		else//set_trigo(lattice, metric);
		{
			double a, b, c;

			a = sqrt(metric[0][0]);
			b = sqrt(metric[1][1]);
			c = sqrt(metric[2][2]);
			lattice[0][0] = (a + b) / 2;
			lattice[0][1] = -(a + b) / 4;
			lattice[1][1] = (a + b) / 4 * sqrt(3);
			lattice[2][2] = c;
		}
	}
	if (mode == 6)//set_trigo(lattice, metric);
	{
		double a, b, c;

		a = sqrt(metric[0][0]);
		b = sqrt(metric[1][1]);
		c = sqrt(metric[2][2]);
		lattice[0][0] = (a + b) / 2;
		lattice[0][1] = -(a + b) / 4;
		lattice[1][1] = (a + b) / 4 * sqrt(3);
		lattice[2][2] = c;
	}

	if (mode == 7)//set_cubic(lattice, metric);
	{
		double a, b, c;

		a = sqrt(metric[0][0]);
		b = sqrt(metric[1][1]);
		c = sqrt(metric[2][2]);
		lattice[0][0] = (a + b + c) / 3;
		lattice[1][1] = (a + b + c) / 3;
		lattice[2][2] = (a + b + c) / 3;
	}
    double temp;
    temp = lattice[0][1]; lattice[0][1] = lattice[1][0]; lattice[1][0] = temp;
    temp = lattice[0][2]; lattice[0][2] = lattice[2][0]; lattice[2][0] = temp;
    temp = lattice[1][2]; lattice[1][2] = lattice[2][1]; lattice[2][1] = temp;
}



void set_lattice(int type, double& a, double& b, double& c, double& alpha, double& beta, double& gamma)
{
	bool valid = false;
	while (!valid)
	{
		a = rand() % 10000 / 1000.0 + 2.0;
		b = rand() % 10000 / 1000.0 + 2.0;
		c = rand() % 10000 / 1000.0 + 2.0;

		if (type == 4 || type == 5 || type == 6) b = a;
		if (type == 7) b = c = a;

		double max_abc = std::max({a, b, c});
		double min_abc = std::min({a, b, c});
		if (max_abc / min_abc > 3.0) continue;

		if (type == 1)
		{
			alpha = rand() % 6000 / 100.0 + 60.0;
			beta  = rand() % 6000 / 100.0 + 60.0;
			gamma = rand() % 6000 / 100.0 + 60.0;

			if (alpha + beta <= gamma + 2.0 || alpha + gamma <= beta + 2.0 || beta + gamma <= alpha + 2.0) continue;
			if (alpha + beta + gamma >= 358.0) continue;
		}
		else if (type == 2)
		{
			alpha = gamma = 90.0;
			beta = rand() % 6000 / 100.0 + 60.0;
			if (fabs(beta - 90.0) < 1.0) continue;
		}
		else if (type == 3 || type == 4 || type == 7)
		{
			alpha = beta = gamma = 90.0;
		}
		else if (type == 5 || type == 6)
		{
			alpha = beta = 90.0;
			gamma = 120.0;
		}

		valid = true;
	}
}

static void debug_matrix3(const char* name, double m[3][3])
{
    fprintf(stderr, "%s:\n", name);
    for (int i = 0; i < 3; i++) {
        fprintf(stderr, "  %.12f %.12f %.12f\n",
                m[i][0], m[i][1], m[i][2]);
    }
}

static void debug_pos3(const char* name, double xyz[][3], int n)
{
    fprintf(stderr, "%s, n = %d\n", name, n);
    int show = n < 10 ? n : 10;
    for (int i = 0; i < show; i++) {
        fprintf(stderr, "  %d: %.12f %.12f %.12f\n",
                i, xyz[i][0], xyz[i][1], xyz[i][2]);
    }
}
static bool can_sum_to_target(const vector<int>& mults, int target) {
    if (target < 0) return false;
    if (target == 0) return true;
    
    vector<bool> dp(target + 1, false);
    dp[0] = true;
    
    for (int m : mults) {
        for (int j = target; j >= m; j--) {
            if (dp[j - m]) dp[j] = true;
        }
    }
    return dp[target];
}


static bool check_sg_compatible_db(int sg, const vector<int>& atom) {
    int num_sites;
    const WyckoffSite* sites = get_sites_for_sg(sg, num_sites);
    if (!sites || num_sites <= 0) return false;
    // Cross-element shared used_special: Ti positions blocked for C
    vector<bool> used_special(num_sites, false);
    for (size_t e = 0; e < atom.size(); e++) {
        vector<int> tmp;
        if (!find_wyckoff_combo(sites, num_sites, atom[e], tmp, used_special, 0)) {
            return false;
        }
    }
    return true;
}

bool gene_Random_structrue(vector<int> atom, vector<string> element, const char* file, double input_volume, int forced_sg)
{
    if (atom.size() != element.size()) return false;

    POSCAR pos = {};
    int total_num = 0;
    for (size_t i = 0; i < atom.size(); i++) total_num += atom[i];
    if (total_num <= 0 || total_num > MAX_NATOM) return false;

    if (compatible_sg_list.empty()) return false;

    // --- Pure uniform random sampling ---
    // SG is locked by caller - no OUTER loop needed
    int sg = (forced_sg > 0) ? forced_sg : compatible_sg_list[rand() % compatible_sg_list.size()];
    int mode = get_crystal_system(sg);
    if (mode <= 0) return false;

    int num_sites;
    const WyckoffSite* sites = get_sites_for_sg(sg, num_sites);
    if (!sites || num_sites <= 0) return false;

    const int INNER = 50;  // more attempts for hard SGs
    double scale_boost = 1.0;

    for (int inner = 0; inner < INNER; inner++) {
            double ia, ib, ic, ialpha, ibeta, igamma;
            set_lattice(mode, ia, ib, ic, ialpha, ibeta, igamma);

            double lattice[3][3] = {0};
            // Always use hexagonal setting - Wyckoff ops are defined for hexagonal axes
            int r_flag = 0;
            getbox(mode, r_flag, lattice, ia, ib, ic, ialpha, ibeta, igamma);

            double cur_vol = fabs(lattice[0][0]*(lattice[1][1]*lattice[2][2]-lattice[1][2]*lattice[2][1])
                                 -lattice[0][1]*(lattice[1][0]*lattice[2][2]-lattice[1][2]*lattice[2][0])
                                 +lattice[0][2]*(lattice[1][0]*lattice[2][1]-lattice[1][1]*lattice[2][0]));
            if (cur_vol < 1e-8) continue;

            double target_vol = input_volume;
            if (target_vol == 0) {
                for (int i = 0; i < (int)element.size(); i++) {
                    int an; getAtomNum((char*)element[i].c_str(), an);
                    target_vol += atom[i] * get_empirical_volume(an);
                }
            }
            target_vol *= scale_boost;

            double sf = pow(target_vol / cur_vol, 1.0/3.0);
            for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) lattice[i][j] *= sf;

            // --- PyXtal-style iterative fill: pick one WP at a time ---
            vector<vector<double>> all_coords;
            vector<double> all_radii;
            bool fill_ok = true;
            vector<bool> used_positions(num_sites, false);

            for (size_t e = 0; e < atom.size(); e++) {
                int need = atom[e];
                int an; getAtomNum((char*)element[e].c_str(), an);
                double cov_r = get_covalent_radius(an);
                int fail_count = 0;

                while (need > 0 && fail_count < 100) {
                    // Pick one random WP with multiplicity <= remaining
                    vector<int> candidates;
                    for (int i = 0; i < num_sites; i++) {
                        // General positions (dof>0) can be reused - only check used_positions for special positions
                        bool blocked = (sites[i].dof == 0) && used_positions[i];
                        if (sites[i].multiplicity <= need && !blocked) {
                            candidates.push_back(i);
                        }
                    }
                    if (candidates.empty()) { fail_count++; continue; }

                    int wp_idx = candidates[rand() % candidates.size()];
                    const WyckoffSite* site = &sites[wp_idx];

                    // Generate random coords with ASU bounds
                    bool site_ok = false;
                    for (int pr = 0; pr < 50; pr++) {
                        double asu_x = 1.0, asu_y = 1.0, asu_z = 1.0;
                        if (mode == 7)      { asu_x = 0.5; asu_y = 0.5; asu_z = 0.5; }
                        else if (mode == 6||mode == 5||mode == 4) { asu_x = 0.5; asu_y = 0.5; asu_z = 1.0; }
                        else if (mode == 3) { asu_x = 0.5; asu_y = 0.5; asu_z = 0.5; }
                        else if (mode == 2) { asu_x = 0.5; asu_y = 1.0; asu_z = 1.0; }

                        double u = asu_x * (double)rand()/RAND_MAX;
                        double v = asu_y * (double)rand()/RAND_MAX;
                        double w = asu_z * (double)rand()/RAND_MAX;
                        if (site->dof == 0) { u = v = w = 0.0; }

                        vector<vector<double>> orbit;
                        generate_wyckoff_orbit(site, u, v, w, orbit);
                        if (orbit.empty()) continue;

                        // Internal orbit collision check
                        bool internal_ok = true;
                        for (int oi = 0; oi < (int)orbit.size() && internal_ok; oi++) {
                            for (int oj = oi+1; oj < (int)orbit.size(); oj++) {
                                double dx2 = orbit[oi][0]-orbit[oj][0]; dx2-=round(dx2);
                                double dy2 = orbit[oi][1]-orbit[oj][1]; dy2-=round(dy2);
                                double dz2 = orbit[oi][2]-orbit[oj][2]; dz2-=round(dz2);
                                if (dx2*dx2+dy2*dy2+dz2*dz2 < 1e-6) { internal_ok = false; break; }
                            }
                        }
                        if (!internal_ok) continue;

                        // Quick check against existing atoms (fractional distance)
                        bool overlap = false;
                        for (int oi = 0; oi < (int)orbit.size() && !overlap; oi++) {
                            for (int aj = 0; aj < (int)all_coords.size(); aj++) {
                                double dx = orbit[oi][0] - all_coords[aj][0]; dx -= round(dx);
                                double dy = orbit[oi][1] - all_coords[aj][1]; dy -= round(dy);
                                double dz = orbit[oi][2] - all_coords[aj][2]; dz -= round(dz);
                                if (dx*dx+dy*dy+dz*dz < 1e-4) { overlap = true; break; }
                            }
                        }
                        if (overlap) continue;

                        // Accept this WP
                        for (int oi = 0; oi < (int)orbit.size(); oi++) {
                            all_coords.push_back(orbit[oi]);
                            all_radii.push_back(cov_r);
                        }
                        // Only mark special positions (dof=0) as used; general positions can be reused
                        if (site->dof == 0) used_positions[wp_idx] = true;
                        need -= site->multiplicity;
                        fail_count = 0;
                        site_ok = true;
                        break;
                    }
                    if (!site_ok) fail_count++;
                }
                if (need > 0) { fill_ok = false; break; }
            }
            if (!fill_ok || (int)all_coords.size() != total_num) {
                scale_boost *= 1.05;
                continue;
            }

            if (!check_collision_27mirror(all_coords, all_radii, lattice, 0.45)) {
                scale_boost *= 1.05;
                continue;
            }

            pos.nant[0] = total_num;
            pos.nant[1] = (int)element.size();
            for (size_t i = 0; i < all_coords.size(); i++) {
                pos.xyz[i][0] = all_coords[i][0]; pos.xyz[i][1] = all_coords[i][1]; pos.xyz[i][2] = all_coords[i][2];
            }
            for (size_t i = 0; i < element.size(); i++) {
                pos.typenum[i] = atom[i];
                strcpy(pos.elemsym[i], element[i].c_str());
                int an; getAtomNum(pos.elemsym[i], an);
                pos.elemnum[i] = an;
            }
            for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) pos.vec[i][j] = lattice[i][j];
            sprintf(pos.title, "%s TARGET_SG=%d PROGRAM=VASPMATE", file, sg);
            pos.latt = 1.0; pos.ifix = 1; pos.iflg = 0;

            // Round coordinates to suppress floating-point noise (< 1e-8)
            for (int i = 0; i < total_num; i++) {
                pos.xyz[i][0] = round(pos.xyz[i][0] * 1e8) / 1e8;
                pos.xyz[i][1] = round(pos.xyz[i][1] * 1e8) / 1e8;
                pos.xyz[i][2] = round(pos.xyz[i][2] * 1e8) / 1e8;
            }

            FILE* fp = fopen(file, "w");
            if (fp) {
                savposcar(fp, pos.title, pos.latt, pos.ifix, pos.iflg, pos.nant, pos.typenum, pos.elemnum, pos.elemsym, pos.vec, pos.xyz, pos.fix);
                fclose(fp);
            }
            return true;
        }
    return false;
}
vector<string> gene_first_population_Random(
    vector<int> atom,
    vector<string> element,
    int POPULATION_NUM,
    double input_volume,
    vector<int> target_sys,
    vector<int> target_sg,
    vector<int> sys_weights,
    vector<int> sg_weights,
    bool use_proto
)
{
    vector<string> ans(POPULATION_NUM);

    // ================================================================
    // ICSD Prototype-driven generation
    // ================================================================
    if (use_proto) {
        printf("\n==================================================\n");
        printf("ICSD Prototype Mode: querying database...\n");

        std::vector<ProtoRecord> prototypes = query_icsd_prototypes(
            atom, element);

        if (!prototypes.empty()) {
            // Count total possible structures (sum of valid_perms across all prototypes)
            int total_possible = 0;
            int min_perms = 9999, max_perms = 0;
            for (const auto& pr : prototypes) {
                int np = (int)pr.valid_perms.size();
                total_possible += np;
                if (np < min_perms) min_perms = np;
                if (np > max_perms) max_perms = np;
            }
            printf("Loaded %zu prototypes, up to %d structures possible (perms=%d~%d per proto).\n",
                   prototypes.size(), total_possible, min_perms, max_perms);
            if (total_possible < POPULATION_NUM) {
                printf("[WARNING] Only %d unique structures available; requested %d.\n",
                       total_possible, POPULATION_NUM);
            }
            printf("Generating...\n");

            const double target_volume = (input_volume > 0) ? input_volume : 0.0;

            int generated = 0;
            int proto_idx = 0;

            bool mode_b = atom.empty();

            while (generated < POPULATION_NUM && proto_idx < (int)prototypes.size()) {
                const ProtoRecord& pr = prototypes[proto_idx];

                // Generate ONE structure per valid permutation
                for (size_t pi = 0; pi < pr.valid_perms.size() && generated < POPULATION_NUM; pi++) {
                    char file[50];
                    sprintf(file, "POSCAR%d", generated);
                    remove(file);

                    // Mode B: derive atom_counts from site_counts + permutation
                    std::vector<int> eff_atom = atom;
                    if (mode_b) {
                        eff_atom.resize(pr.num_types);
                        for (int e = 0; e < pr.num_types; e++) {
                            int t = pr.valid_perms[pi][e];
                            eff_atom[e] = pr.site_counts[t];
                        }
                    }

                    if (generate_from_prototype(pr, eff_atom, element,
                            target_volume, file, pr.valid_perms[pi])) {
                        ans[generated] = file;
                        generated++;
                    }
                }
                proto_idx++;
            }

            printf("Prototype-generated: %d structures.\n", generated);

            // If we got enough, skip random generation
            if (generated >= POPULATION_NUM) {
                printf("All structures generated from ICSD protoypes.\n");
                printf("==================================================\n\n");
                return ans;
            }

            // Prototype pool exhausted - warn and return what we have
            fprintf(stderr, "\n[WARNING] Prototype pool exhausted: only %d/%d structures generated.\n",
                    generated, POPULATION_NUM);
            fprintf(stderr, "All %zu prototypes in the ICSD database have been used.\n",
                    prototypes.size());
            fprintf(stderr, "Action: reduce -num or use a larger prototype database.\n");
            printf("==================================================\n\n");
            ans.resize(generated);
            return ans;
        } else {
            printf("No matching ICSD prototypes found. Falling back to random generation.\n");
            printf("==================================================\n\n");
            // Fall through to random generation
        }
    }
    bool need_rebuild = !is_sg_pool_ready;
    if (is_sg_pool_ready) {
        if (target_sys != last_target_sys || target_sg != last_target_sg || atom != last_atom_counts) {
            need_rebuild = true;
        }
    }

    if (need_rebuild) {
        printf("\n==================================================\n");
        printf("Starting Pre-filtering: Checking Wyckoff compatibilities for SGs...\n");

        last_target_sys  = target_sys;
        last_target_sg   = target_sg;
        last_atom_counts = atom;
        compatible_sg_list.clear();
        
        for (int sg = 1; sg <= 230; sg++) {
            
            if (!target_sg.empty()) {
                if (std::find(target_sg.begin(), target_sg.end(), sg) == target_sg.end()) {
                    continue;
                }
            }
            else if (!target_sys.empty()) {
                int sys = get_crystal_system(sg);
                if (std::find(target_sys.begin(), target_sys.end(), sys) == target_sys.end()) {
                    continue;
                }
            } 

            else {
                if (sg < 16) continue;
            }

            {
                if (check_sg_compatible_db(sg, atom)) {
                    compatible_sg_list.push_back(sg);
                }
            }
        }

        is_sg_pool_ready = true;
        printf("Compatible SG list:");
        for (size_t i = 0; i < compatible_sg_list.size(); ++i)
        printf(" %d", compatible_sg_list[i]);
        printf("\n");

        if (compatible_sg_list.empty()) {
            fprintf(stderr, "\n[FATAL ERROR]: Generation Failed!\n");
            fprintf(stderr, "Reason: The specified Space Groups (-sg) or Crystal Systems (-sys)\n");
            fprintf(stderr, "are completely INCOMPATIBLE with your input atom numbers (stoichiometry).\n");
            fprintf(stderr, "No valid Wyckoff positions could be found to accommodate the atoms.\n");
            fprintf(stderr, "Action: Please check your -sg/-sys parameters, or remove them to search globally.\n");
            fprintf(stderr, "==================================================\n\n");
            exit(1);
        }
        printf("==================================================\n\n");
    }

    // --- Quota-based weighted distribution ---
    int N = (int)compatible_sg_list.size();
	int total = 0;

	if (!sg_weights.empty() && !target_sg.empty()) {
	    // Per-SG quota: weight directly controls each SG's output
	    int total_w = 0;
	    for (size_t s = 0; s < target_sg.size() && s < sg_weights.size(); s++)
	        total_w += sg_weights[s];
	    for (size_t s = 0; s < target_sg.size() && s < sg_weights.size(); s++) {
	        int sg = target_sg[s];
	        bool found = false; for (int k = 0; k < N; k++) if (compatible_sg_list[k] == sg) { found = true; break; }
	        if (!found) continue;
	        int quota = POPULATION_NUM * sg_weights[s] / total_w;
	        for (int n = 0; n < quota; n++) {
	            char file[50]; sprintf(file, "POSCAR%d", total); remove(file);
	            for (int attempt = 0; attempt < 50; attempt++) {
	                if (gene_Random_structrue(atom, element, file, input_volume, sg)) {
	                    ans[total] = file; total++; break;
	                }
	            }
	        }
	    }
	    while (total < POPULATION_NUM) {
	        for (int k = 0; k < N && total < POPULATION_NUM; k++) {
	            char file[50]; sprintf(file, "POSCAR%d", total); remove(file);
	            for (int attempt = 0; attempt < 10; attempt++) {
	                if (gene_Random_structrue(atom, element, file, input_volume, compatible_sg_list[k])) {
	                    ans[total] = file; total++; break;
	                }
	            }
	        }
	    }
	} else if (!sys_weights.empty() && !target_sys.empty()) {
	    // Group SGs by system, count per system
	    vector<vector<int>> sys_sgs(target_sys.size());
	    for (int k = 0; k < N; k++) {
	        int cs = get_crystal_system(compatible_sg_list[k]);
	        for (size_t s = 0; s < target_sys.size(); s++)
	            if (cs == target_sys[s]) { sys_sgs[s].push_back(compatible_sg_list[k]); break; }
	    }

	    int total_w = 0;
	    for (size_t s = 0; s < target_sys.size() && s < sys_weights.size(); s++)
	        total_w += sys_weights[s];

	    printf("\nGenerating %d structures with weighted distribution...\n", POPULATION_NUM);
	    for (size_t s = 0; s < target_sys.size() && s < sys_weights.size(); s++) {
	        int ns = (int)sys_sgs[s].size();
	        if (ns == 0) continue;
	        int quota = POPULATION_NUM * sys_weights[s] / total_w;
	        int per_sg = quota / ns;
	        int rem = quota % ns;
	        for (int i = ns - 1; i > 0; i--) { int j = rand()%(i+1); swap(sys_sgs[s][i], sys_sgs[s][j]); }

	        for (int k = 0; k < ns && total < POPULATION_NUM; k++) {
	            int sg = sys_sgs[s][k];
	            int need = per_sg + (k < rem ? 1 : 0);
	            for (int n = 0; n < need && total < POPULATION_NUM; n++) {
	                char file[50]; sprintf(file, "POSCAR%d", total); remove(file);
	                for (int attempt = 0; attempt < 50; attempt++) {
	                    if (gene_Random_structrue(atom, element, file, input_volume, sg)) {
	                        ans[total] = file; total++; break;
	                    }
	                }
	            }
	        }
	    }
	    while (total < POPULATION_NUM) {
	        for (int k = 0; k < N && total < POPULATION_NUM; k++) {
	            char file[50]; sprintf(file, "POSCAR%d", total); remove(file);
	            for (int attempt = 0; attempt < 10; attempt++) {
	                if (gene_Random_structrue(atom, element, file, input_volume, compatible_sg_list[k])) {
	                    ans[total] = file; total++; break;
	                }
	            }
	        }
	    }
	} else {
	    for (int i = N - 1; i > 0; i--) { int j = rand()%(i+1); swap(compatible_sg_list[i], compatible_sg_list[j]); }
	    printf("\nGenerating %d structures across %d SGs...\n", POPULATION_NUM, N);
	    while (total < POPULATION_NUM) {
	        for (int k = 0; k < N && total < POPULATION_NUM; k++) {
	            int sg = compatible_sg_list[k];
	            char file[50]; sprintf(file, "POSCAR%d", total); remove(file);
	            for (int attempt = 0; attempt < 10; attempt++) {
	                if (gene_Random_structrue(atom, element, file, input_volume, sg)) {
	                    ans[total] = file; total++; break;
	                }
	            }
	        }
	        if (total % 200 == 0 && total > 0) printf("  [%d/%d]\n", total, POPULATION_NUM);
	    }
	}
	printf("Done. Generated %d structures.\n", total);
	return ans;
}
