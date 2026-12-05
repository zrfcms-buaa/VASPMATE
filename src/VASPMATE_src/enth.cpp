#include"../../include/VASPMATE_include/enth.h"
#include"../../include/VASPMATE_include/mapdata.h"
#include"../../include/VASPMATE_include/outcar.h"
#include <cmath>
using namespace enth;

//A convex hull depends on the complete set of relaxed energies, so a candidate is only used
//when its calculation state and its energy/structural data are complete and self-consistent.
static bool enth_file_nonempty(const char* path)
{
	FILE* fp = fopen(path, "rb");
	if (fp == NULL) return false;
	fseek(fp, 0, SEEK_END);
	long size = ftell(fp);
	fclose(fp);
	return size > 0;
}

static bool enth_check_candidate(double* energy, POSCAR* pos_out, string* reason)
{
	//The caller must already be inside the candidate directory.
	if (energy == NULL || pos_out == NULL || reason == NULL) return false;
	if (!enth_file_nonempty("OSZICAR"))
	{
		*reason = "OSZICAR is missing or empty";
		return false;
	}
	//Reject candidates whose convergence check explicitly reports a failure.
	if (enth_file_nonempty("Converge_INFO.dat"))
	{
		FILE* fp_conv = fopen("Converge_INFO.dat", "r");
		int conv_code = 0;
		if (fp_conv != NULL)
		{
			if (fscanf(fp_conv, "%d", &conv_code) == 1 && (conv_code == 3 || conv_code == 4))
			{
				fclose(fp_conv);
				*reason = "convergence check reports an unconverged calculation";
				return false;
			}
			fclose(fp_conv);
		}
	}
	*energy = get_energy_oszi();
	if (!std::isfinite(*energy))
	{
		*reason = "total energy is not finite";
		return false;
	}
	if (std::fabs(*energy) < 1e-12)
	{
		*reason = "total energy could not be parsed from OSZICAR (zero)";
		return false;
	}
	const char* pos_file = NULL;
	if (enth_file_nonempty("CONTCAR")) pos_file = "CONTCAR";
	else if (enth_file_nonempty("POSCAR")) pos_file = "POSCAR";
	if (pos_file == NULL)
	{
		*reason = "CONTCAR/POSCAR is missing or empty";
		return false;
	}
	FILE* fp = fopen(pos_file, "r");
	if (fp == NULL)
	{
		*reason = "CONTCAR/POSCAR cannot be opened";
		return false;
	}
	readposcar(fp, *pos_out);
	fclose(fp);
	if (pos_out->nant[0] <= 0 || pos_out->nant[1] != 2)
	{
		*reason = "the structure is not a valid two-element candidate";
		return false;
	}
	if (pos_out->typenum[0] <= 0 || pos_out->typenum[1] <= 0)
	{
		*reason = "the composition is incomplete (zero atoms for one element)";
		return false;
	}
	if (string(pos_out->elemsym[0]) == string(pos_out->elemsym[1]))
	{
		*reason = "the two element labels are identical";
		return false;
	}
	return true;
}

static bool enth_check_reference(const vector<double>& ref_en)
{
	for (size_t i = 0; i < ref_en.size(); i++)
	{
		if (!std::isfinite(ref_en[i]))
		{
			printf("ERROR!!! The reference energy for element %d is not finite.\n", (int)i + 1);
			return false;
		}
	}
	return true;
}

int enth::operator_enth(int argc, char* argv[])
{
	int p; int path;
	double en1 = 0; double en2 = 0;
	int check_par = check_para(argc, argv, "-ref", 1 , &p); //The fourth parameter is the minimum number of input parameters required.
	int check_path = check_para(argc, argv, "-path", 1 , &path); //The fourth parameter is the minimum number of input parameters required.
	string path_;
	vector<double> ref_en; ref_en.resize(0);
	bool is_muple = true;
    //if -ref exit, get number to table; else ulse enthalpies table
    if (check_par == 1)
	{
		for (int i = p + 1; i < argc; i++)
		{
			if (VM_isnumb(argv[i]))
				ref_en.push_back(atof(argv[i]));
			else
				break;
		}
	}
    //if -path exits, get hull; else signle enth
	if (check_path == 1)
	    path_ = string(argv[path + 1]);
	else if (check_path == 0)
        path_ = "./";
	else
		is_muple = false;
	if (is_muple)
		enth::micid_convexhull(path_, ref_en);
	else
		enth::Formation_Enthalpy(ref_en);
	return 0;
}

void enth::micid_convexhull(string path_, vector<double> ref_en)
{
	if (!enth_check_reference(ref_en)) return;
	chdir(path_.c_str());
	int foldername = 1;
	vector<double> ratio;
	vector<double> result;
	ratio.push_back(0); result.push_back(0); //(0,0)
	ratio.push_back(1); result.push_back(0); //(1,0)
	bool reference_applied = false;
	string first_elem0, first_elem1;
	int valid_candidates = 0;
	while(foldername)
	{
		string index_name = string(4 - to_string(foldername).length(), '0') + to_string(foldername);
        if (!access(index_name.c_str(), 0))
			chdir(index_name.c_str());
		else
			break;
		double energy = 0;
		POSCAR pos_hull;
		string reason;
		if (!enth_check_candidate(&energy, &pos_hull, &reason))
		{
			printf("WARNING!!! %s is skipped in AHULL: %s.\n", index_name.c_str(), reason.c_str());
			foldername++;
			chdir("..");
			continue;
		}
		if (!reference_applied)
		{
			if (ref_en.size() < 2)
			{
				printf("Lack input reference values! Use the default elemental energy!\n");
			}
			for (int i = 0; i < ((int)ref_en.size() < pos_hull.nant[1] ? (int)ref_en.size() : pos_hull.nant[1]); i++)
				enthalpies[string(pos_hull.elemsym[i])] = ref_en[i];
			first_elem0 = string(pos_hull.elemsym[0]);
			first_elem1 = string(pos_hull.elemsym[1]);
			reference_applied = true;
			printf("The reference values for elements are: ");
			for (int i = 0; i < pos_hull.nant[1]; i++)
				printf("%2s %f;", pos_hull.elemsym[i], enthalpies[string(pos_hull.elemsym[i])]);
			printf("\n\n");
		}
		else if (first_elem0 != string(pos_hull.elemsym[0]) || first_elem1 != string(pos_hull.elemsym[1]))
		{
			printf("WARNING!!! %s is skipped in AHULL: element order differs from the first candidate.\n", index_name.c_str());
			foldername++;
			chdir("..");
			continue;
		}
		if (enthalpies.find(first_elem0) == enthalpies.end() || enthalpies.find(first_elem1) == enthalpies.end())
		{
			printf("WARNING!!! %s is skipped in AHULL: no reference enthalpy for %s or %s.\n",
			       index_name.c_str(), first_elem0.c_str(), first_elem1.c_str());
			foldername++;
			chdir("..");
			continue;
		}
		double en1 = enthalpies[first_elem0];
		double en2 = enthalpies[first_elem1];
		double rato = static_cast<double>(pos_hull.typenum[0]) / pos_hull.nant[0];
		double formation = (energy - en1*pos_hull.typenum[0] - en2*pos_hull.typenum[1]) / pos_hull.nant[0];
		if (!std::isfinite(rato) || rato < 0.0 || rato > 1.0 || !std::isfinite(formation))
		{
			printf("WARNING!!! %s is skipped in AHULL: invalid composition or formation energy.\n", index_name.c_str());
			foldername++;
			chdir("..");
			continue;
		}
		ratio.push_back(rato);
		result.push_back(formation);
		valid_candidates++;
		chdir("..");
		foldername++;
	}
	if (valid_candidates == 0)
	{
		printf("ERROR!!! No valid candidate was found in %s; convex_hull.csv is not written.\n", path_.c_str());
		return;
	}
	FILE* fp_csv = fopen("convex_hull.csv", "w");
	fprintf(fp_csv,"ratio,formation_energy/(eV/atom)\n");
	for (int i = 0; i< ratio.size(); i++)
	{
		fprintf(fp_csv,"%lf,%lf\n", ratio[i], result[i]);
	}
	fclose(fp_csv);
	printf("Written convex_hull.csv file!\n");
}

void enth::Formation_Enthalpy(vector<double> ref_en)
{
	double energy = 0;
	if(VM_fileexist("OSZICAR"))
		energy = get_energy_oszi();
	else
	{
		printf("There is no OSZICAR file to read energy!\n");
		return;
	}
	char pos_file[10];
	if(VM_fileexist("CONTCAR"))
		strcpy(pos_file, "CONTCAR");
	else if (VM_fileexist("POSCAR"))
		strcpy(pos_file, "POSCAR");
	else
	{
		printf("There is no CONTCAR/POSCAR file to read POS!\n");
		return;
	}
	FILE* fp = fopen(pos_file, "r");
	POSCAR pos;
	readposcar(fp, pos);
	for (int i = 0; i < ((ref_en.size() < pos.nant[1]) ? ref_en.size() : pos.nant[1]); i++)
		enthalpies[string(pos.elemsym[i])] = ref_en[i];
	for (int i = 0; i < pos.nant[1]; i++)
		energy -= pos.typenum[i] * enthalpies[string(pos.elemsym[i])];
	energy /= pos.nant[0];
	FILE* fp_wri = fopen("ENTH_INFO.dat" , "w");
	printf("%lf\n", energy);
	fprintf(fp_wri, "%lf\n\n", energy);
	fprintf(fp_wri, "# The reference values for elements are:\n");
	for (int i = 0; i < pos.nant[1]; i++)
		fprintf(fp_wri, "# %2s %lf\n", pos.elemsym[i], enthalpies[string(pos.elemsym[i])]);
	fclose(fp_wri);
	printf("Written ENTH_INFO.dat file!\n");
}

void enth::daemon_convexhull_ssh(string& remote_dir, string& local_dir, vector<double>& ref_en, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops)
{
    ssh_ops->ensure_sftp_ready();

    ssh_ops->create_local_path(local_dir);

    string remote_oszicar = remote_dir + "/OSZICAR";
    string remote_contcar = remote_dir + "/CONTCAR";
    string remote_poscar  = remote_dir + "/POSCAR";

    string local_oszicar = local_dir + "/OSZICAR";
    string local_poscar  = local_dir + "/POSCAR";

    bool has_oszicar = ssh_ops->remote_file_exists_and_nonempty(remote_oszicar);
    bool has_contcar = ssh_ops->remote_file_exists_and_nonempty(remote_contcar);
    bool has_poscar  = ssh_ops->remote_file_exists_and_nonempty(remote_poscar);

    if (has_oszicar)
        ssh_ops->download_file_no_print(remote_oszicar, local_oszicar);
    else
        printf("No OSZICAR in %s, skip data collection.\n", remote_dir.c_str());

    if (has_contcar)
        ssh_ops->download_file_no_print(remote_contcar, local_poscar);
    else if (has_poscar)
        ssh_ops->download_file_no_print(remote_poscar, local_poscar);
    else
        printf("No CONTCAR/POSCAR in %s, skip data collection.\n", remote_dir.c_str());

    if (!has_oszicar || (!has_contcar && !has_poscar))
    {
        printf("WARNING!!! %s is skipped in AHULL: incomplete calculation output.\n", remote_dir.c_str());
        return;
    }

    chdir(local_dir.c_str());
    double energy = 0.0;
    POSCAR pos_hull;
    string reason;
    if (!enth_check_candidate(&energy, &pos_hull, &reason))
    {
        printf("WARNING!!! %s is skipped in AHULL: %s.\n", remote_dir.c_str(), reason.c_str());
        return;
    }
    if (!enth_check_reference(ref_en))
        return;

    if (ref_en.size() < 2)
        printf("Lack reference energies! Using defaults.\n");

    for (int i = 0; i < min((int)ref_en.size(), pos_hull.nant[1]); ++i)
        enthalpies[pos_hull.elemsym[i]] = ref_en[i];

    const string elem0 = string(pos_hull.elemsym[0]);
    const string elem1 = string(pos_hull.elemsym[1]);
    if (enthalpies.find(elem0) == enthalpies.end() || enthalpies.find(elem1) == enthalpies.end())
    {
        printf("WARNING!!! %s is skipped in AHULL: no reference enthalpy for %s or %s.\n",
               remote_dir.c_str(), elem0.c_str(), elem1.c_str());
        return;
    }
    double en1 = enthalpies[elem0];
    double en2 = enthalpies[elem1];
    double ratio = (double)pos_hull.typenum[0] / pos_hull.nant[0];
    double formation_energy = (energy - en1 * pos_hull.typenum[0] - en2 * pos_hull.typenum[1]) / pos_hull.nant[0];
    if (!std::isfinite(ratio) || ratio < 0.0 || ratio > 1.0 || !std::isfinite(formation_energy))
    {
        printf("WARNING!!! %s is skipped in AHULL: invalid composition or formation energy.\n", remote_dir.c_str());
        return;
    }

    string local_convex = local_dir + "/convex_hull.dat";
    bool file_exists = enth_file_nonempty(local_convex.c_str());

    FILE* fp_data = fopen(local_convex.c_str(), file_exists ? "a" : "w");
    if (!fp_data)
    {
        printf("Failed to open convex_hull.dat for writing.\n");
        return;
    }
    if (!file_exists)
    {
        fprintf(fp_data, "ratio formation_energy/(eV/atom)\n");
        fprintf(fp_data, "0.000000 0.000000\n");
        fprintf(fp_data, "1.000000 0.000000\n");
    }
    fprintf(fp_data, "%lf %lf\n", ratio, formation_energy);
    fclose(fp_data);
    printf("Appended data to convex_hull.dat: ratio=%lf, Eform=%lf\n", ratio, formation_energy);
}


void enth::daemon_convexhull(string path1, string path2, vector<double> ref_en)
{
	chdir(path1.c_str());
	double energy = 0;
	POSCAR pos_hull;
	string reason;
	if (!enth_check_candidate(&energy, &pos_hull, &reason))
	{
		printf("WARNING!!! %s is skipped in AHULL: %s.\n", path1.c_str(), reason.c_str());
		chdir(path2.c_str());
		return;
	}
	if (!enth_check_reference(ref_en))
	{
		chdir(path2.c_str());
		return;
	}
	if (ref_en.size() < 2)
		printf("Lack input reference values! Use the default elemental energy!\n");
	for (int i = 0; i < ((int)ref_en.size() < pos_hull.nant[1] ? (int)ref_en.size() : pos_hull.nant[1]); i++)
		enthalpies[string(pos_hull.elemsym[i])] = ref_en[i];
	const string elem0 = string(pos_hull.elemsym[0]);
	const string elem1 = string(pos_hull.elemsym[1]);
	if (enthalpies.find(elem0) == enthalpies.end() || enthalpies.find(elem1) == enthalpies.end())
	{
		printf("WARNING!!! %s is skipped in AHULL: no reference enthalpy for %s or %s.\n",
		       path1.c_str(), elem0.c_str(), elem1.c_str());
		chdir(path2.c_str());
		return;
	}
	double en1 = enthalpies[elem0];
	double en2 = enthalpies[elem1];
	double rato = static_cast<double>(pos_hull.typenum[0]) / pos_hull.nant[0];
	double formation_energy = (energy - en1*pos_hull.typenum[0] - en2*pos_hull.typenum[1]) / pos_hull.nant[0];
	if (!std::isfinite(rato) || rato < 0.0 || rato > 1.0 || !std::isfinite(formation_energy))
	{
		printf("WARNING!!! %s is skipped in AHULL: invalid composition or formation energy.\n", path1.c_str());
		chdir(path2.c_str());
		return;
	}
	string fp_path2_data = path2 + "convex_hull.dat";
	bool hull_exists = enth_file_nonempty(fp_path2_data.c_str());
	FILE* fp_data = fopen(fp_path2_data.c_str(), hull_exists ? "a" : "w");
	if (!fp_data)
	{
		printf("Failed to open convex_hull.dat for writing.\n");
		chdir(path2.c_str());
		return;
	}
	if (!hull_exists)
	{
		fprintf(fp_data, "ratio formation_energy/(eV/atom)\n");
		fprintf(fp_data, "0.000000 0.000000\n");
		fprintf(fp_data, "1.000000 0.000000\n");
	}
	fprintf(fp_data, "%lf %lf\n", rato, formation_energy);
	fclose(fp_data);
	printf("Appended data to convex_hull.dat: ratio=%lf, Eform=%lf\n", rato, formation_energy);
	chdir(path2.c_str());
}