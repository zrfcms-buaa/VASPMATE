#include <iostream>
#include <sstream>
#include <string.h>
#include "../../include/Stochastics_include/Stochastics_main.h"
#include "../../include/Energy_Minimization/Energy_Minimization_main.h"
#include "../../include/Stochastics_include/generate.h"
#include "../../include/Stochastics_include/icsd_proto.h"
#include <cmath>
#include <cstdlib>

class sto_Generate
{
public:
	sto_Generate(int argc, char* argv[]);
	std::vector<int> init_atom;
	std::vector<string> init_element;
	int POPULATION_NUM = 0, max_step = 10000, md = 1;
	double init_volume = 0, scale = 0.1;
	bool use_proto = false;
	bool show_info = false;
	bool parse_ok = true;
	std::vector<int> target_sys;
	std::vector<int> target_sg;
	std::vector<int> sys_weights;
	std::vector<int> sys_token_sizes;
	std::vector<int> sg_weights;
	std::vector<int> sg_token_sizes;
};

// template<typename T>
// std::vector<T> Parse(const char temp[])
// {
//     vector<T> ans;
//     stringstream ss((std::string)temp);
//     string item;
//     while (getline(ss, item, ','))
// 	{
//         stringstream converter(item);
//         T a;
//         if (converter >> a)
//             ans.push_back(a);
//     }
//     return ans;
// }
template<typename T>
std::vector<T> Parse(const char temp[])
{
    vector<T> ans;
    stringstream ss((std::string)temp);
    string item;

    while (getline(ss, item, ','))
    {
        size_t dash_pos = item.find('-');

        if (dash_pos != string::npos && dash_pos > 0 && dash_pos < item.length() - 1) {
            T start, end;
            stringstream ss_start(item.substr(0, dash_pos));
            stringstream ss_end(item.substr(dash_pos + 1));

            if ((ss_start >> start) && (ss_end >> end)) {

                if (start <= end) {
                    for (T i = start; i <= end; ++i) ans.push_back(i);
                } else {
                    for (T i = start; i >= end; --i) ans.push_back(i);
                }
            }
        }

        else {
            stringstream converter(item);
            T a;
            if (converter >> a) {
                ans.push_back(a);
            }
        }
    }
    return ans;
}


sto_Generate::sto_Generate(int argc, char* argv[])
{
	int ato_numb = 2;
	int ele_numb = 0;
	int sto_num = 0;
	for (int i = 0; i < argc; i++)
	{
		if (!strcmp("-atom", argv[i]))
			ato_numb = i;
		else if (!strcmp("-elem", argv[i]))
			ele_numb = i;
		else if (!strcmp("-num", argv[i]) && i + 1 < argc)
			POPULATION_NUM = atoi(argv[i + 1]);
		else if (!strcmp("-fav", argv[i]))
		{
			if (i + 1 >= argc)
			{
				printf("ERROR!!! -fav requires a target cell volume in Angstrom^3, e.g. -fav 50.\n");
				parse_ok = false;
			}
			else
			{
				char* end = NULL;
				const double value = strtod(argv[i + 1], &end);
				if (end == argv[i + 1] || *end != '\0' || !std::isfinite(value))
				{
					printf("ERROR!!! Invalid -fav value '%s'; expected a non-negative volume in Angstrom^3.\n", argv[i + 1]);
					parse_ok = false;
				}
				else if (value < 0.0)
				{
					printf("ERROR!!! -fav value must be non-negative, but '%s' was given.\n", argv[i + 1]);
					parse_ok = false;
				}
				else
					init_volume = value;
				if (i + 2 < argc && argv[i + 2][0] != '-')
				{
					printf("ERROR!!! -fav accepts a single value. Replace '-fav %s %s' with '-fav %s'.\n",
					       argv[i + 1], argv[i + 2], argv[i + 2]);
					parse_ok = false;
				}
			}
		}
		else if (!strcmp("-min", argv[i]) && i + 1 < argc)
		{
			if (atoi(argv[i + 1]) == 0 && i + 3 < argc)
			{
				md = 0;
				max_step = atoi(argv[i + 2]);
				scale = atof(argv[i + 3]);
			}
			else if (atoi(argv[i + 1]) == 1)
				md = 1 ;
		}
		else if (!strcmp("-sys", argv[i]) && i + 1 < argc)
		{
			while (i + 1 < argc && argv[i + 1][0] != '-') {
				vector<int> v = Parse<int>(argv[++i]);
				int n = (int)v.size();
				target_sys.insert(target_sys.end(), v.begin(), v.end());
				sys_token_sizes.push_back(n);
			}
		}
		else if (!strcmp("-sg", argv[i]) && i + 1 < argc)
		{
			while (i + 1 < argc && argv[i + 1][0] != '-') {
				vector<int> v = Parse<int>(argv[++i]);
				int n = (int)v.size();
				target_sg.insert(target_sg.end(), v.begin(), v.end());
				sg_token_sizes.push_back(n);
			}
		}
		else if (!strcmp("-proto", argv[i]))
		{
			use_proto = true;
		}
		else if (!strcmp("-info", argv[i]))
		{
			show_info = true;
		}
		else if (!strcmp("-weight", argv[i]))
		{
			while (i + 1 < argc && argv[i + 1][0] != '-') {
				int w = atoi(argv[++i]);
				sys_weights.push_back(w);
				sg_weights.push_back(w);
			}
		}
	}
	sto_num = ele_numb - ato_numb - 1;
	if (sto_num <= 0) {
		if (!show_info && !use_proto)
			printf("Please enter the number of atoms for each element!\n");
		// Mode B: parse elements directly from -elem args
		if (use_proto) {
			for (int i = ele_numb + 1; i < argc && argv[i][0] != '-'; i++) {
				init_element.push_back(argv[i]);
			}
			sto_num = 0;
		} else {
			sto_num = 0;
		}
	}
	init_atom.resize(sto_num);
	init_element.resize(std::max(sto_num, (int)init_element.size()));
	for (int i = 0; i < sto_num; i++)
	{
		init_atom[i] = atoi(argv[ato_numb + i + 1]);
		init_element[i]	= argv[ele_numb + i + 1];
	}
}

int Stochastics_main(int argc, char* argv[])
{
	srand(time(0));
	sto_Generate gen(argc, argv);
	if (!gen.parse_ok) return 1;

	if (gen.show_info && gen.use_proto) {
		print_icsd_info();
		return 0;
	}

	//std::vector<string> output = gene_first_population_Random(gen.init_atom, gen.init_element, gen.POPULATION_NUM, gen.init_volume);
	vector<int> expanded_sw, expanded_gw;
for (size_t t = 0, wi = 0; t < gen.sys_token_sizes.size(); t++) {
	int w = (wi < gen.sys_weights.size()) ? gen.sys_weights[wi++] : 1;
	for (int k = 0; k < gen.sys_token_sizes[t]; k++) expanded_sw.push_back(w);
}
for (size_t t = 0, wi = 0; t < gen.sg_token_sizes.size(); t++) {
	int w = (wi < gen.sg_weights.size()) ? gen.sg_weights[wi++] : 1;
	for (int k = 0; k < gen.sg_token_sizes[t]; k++) expanded_gw.push_back(w);
}
std::vector<string> output = gene_first_population_Random(
	gen.init_atom, gen.init_element, gen.POPULATION_NUM,
	gen.init_volume,
	gen.target_sys, gen.target_sg, expanded_sw, expanded_gw,
	gen.use_proto);
	if (!gen.md)
	{
		cout << "start md..." << endl ;

		MinParams params;
		params.mode            = MODE_STO_INIT;
		params.max_step        = gen.max_step;
		params.repulsion_scale = gen.scale;
		params.symprec         = 0.01;
		params.cell_scale      = 0.0;
		params.cutoff_factor   = 0.6;
		params.cell_damping    = 1.0;

		for (string f : output)
		{
			string f_md = f + string("_md");
			Energy_Minimization_run(f.c_str(), f_md.c_str(), params);
		}
	}
	return 0;
}
