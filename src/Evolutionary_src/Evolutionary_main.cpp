#include<vector>
#include<string>
#include<iostream>
#include "../../include/Evolutionary_include/Evolutionary_main.h"
#include "../../include/Energy_Minimization/Energy_Minimization_main.h"
#include "../../include/Evolutionary_include/variant.h"
using namespace std;
vector<string> Variant{ "Stripple","Permustrain","Randmove","Slip","Twist","Rotstrain","Crossover"};
class evo_Generate
{
public:
	evo_Generate(int argc, char* argv[]);
	int POPULATION_NUM = 0, formula_num = 0, max_step = 10000, md = 1;
	double scale = 0.1;
	char parent1[256], parent2[256];
	vector<int> var;
};

evo_Generate::evo_Generate(int argc, char* argv[])
{
	var = { 1, 1, 1, 1, 1, 1, 1};
	parent1[0] = '\0';
	parent2[0] = '\0';
	for (int i = 0; i < argc; i++)
		if (!strcmp("crossover", argv[i]))
			strcpy(parent2, argv[3]);
	strcpy(parent1, argv[2]);
	for (int i = 0; i < argc; i++)
	{
		if (!strcmp("Stripple", argv[i]) || !strcmp("stripple", argv[i]))
			var[0] = 0;
		else if (!strcmp("Permustrain", argv[i]) || !strcmp("permustrain", argv[i]))
			var[1] = 0;
		else if (!strcmp("Randmove", argv[i]) || !strcmp("randmove", argv[i]))
			var[2] = 0;
		else if (!strcmp("Slip", argv[i]) || !strcmp("slip", argv[i]))
			var[3] = 0;
		else if (!strcmp("Twist", argv[i]) || !strcmp("twist", argv[i]))
			var[4] = 0;
		else if (!strcmp("Rotstrain", argv[i]) || !strcmp("rotstrain", argv[i]))
			var[5] = 0;
		else if (!strcmp("Crossover", argv[i]) || !strcmp("crossover", argv[i]))
			var[6] = 0;
		else if (!strcmp("-n", argv[i]))
			POPULATION_NUM = atoi(argv[i + 1]);
		else if (!strcmp("-min", argv[i]))
		{
			if (atoi(argv[i + 1]) == 0)
			{
				md = 0;
				max_step = atoi(argv[i + 2]);
				scale = atof(argv[i + 3]);
			}
			else if (atoi(argv[i + 1]) == 1)
				md = 1 ;
		}
	}
}

int Evolutionary_main(int argc, char* argv[])
{
	srand(time(0));
	evo_Generate gen(argc , argv);
	string variant_log;
	for (int i = 0; i < 7; i++)
		if (gen.var[i] == 0)
			variant_log += (string)Variant[i] + " ";
	cout << variant_log << endl ;
	if (variant_log.empty())
	{
		variant_log = "No variant is chosen, please check!";
		return 0;
	}

	MinParams params;
	params.mode            = MODE_EVO_MUTATION;
	params.max_step        = gen.max_step;
	params.repulsion_scale = gen.scale * 0.5;
	params.symprec         = 0.15;
	params.cell_scale      = 0.3;
	params.cutoff_factor   = 0.6;
	params.cell_damping    = 0.3;

	for (int i = 0; i < gen.POPULATION_NUM; i++)
	{
		char POSCAR_Child[50];
		sprintf(POSCAR_Child, "POSCAR%d", i);
		int method = rand() % 7;
		while (gen.var[method] == 1)  method = rand() % 7;
		if (method != 6)
		{
			if (access(gen.parent1, 0))
				printf("Error: The %s File NOT Found.\n", gen.parent1 );
			else
				Variant_singer_parent(gen.parent1, POSCAR_Child, method, 1);
		}
		else
		{
			if (access(gen.parent1, 0) || access(gen.parent2, 0))
				printf("Error: The %s or %s File NOT Found.\n", gen.parent1, gen.parent2);
			else
				Variant_two_parent(gen.parent1, gen.parent2, POSCAR_Child, 1);
		}
		if (!gen.md)
		{
			string f_md = POSCAR_Child + string("_md");
			Energy_Minimization_run(POSCAR_Child, f_md.c_str(), params);
		}
	}
	return 0;
}
