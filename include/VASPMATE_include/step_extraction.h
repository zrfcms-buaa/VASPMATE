#pragma once
#ifndef _STEP_EXTRACTION_
#define _STEP_EXTRACTION_

#include<stdio.h>
#include<stdlib.h>
#include<vector>
#include<map>
#include<string>
#include<string.h>
#include<regex>
#include"tools.h"
#include"read_write.h"
#include"spa_plot.h"

using namespace std;

namespace _stepextra
{
    struct StcStep {
        int ele_step;
        double ele_free_energy_TOTEN;
        double ele_energy_without_entropy;
        double ele_energy_sigma_0;
    };

    struct RlxStep {
        int ion_step;
        vector<StcStep> ele_steps;
        double ion_free_energy_TOTEN;
        double ion_energy_without_entropy;
        double ion_energy_sigma_0;
        double ion_enthalpy_is_TOTEN;
        double ion_P_V;
        double total_drift;
        vector<double> force;
        vector<double> stress;
    };

    class StepExtractor
    {
        public:
            StepExtractor(string FILENAME = "OUTCAR");
            int operator_step_extraction(int argc, char* argv[]);
            int write_relax_data_energy(const vector<RlxStep>& steps, const string& filename);
            int write_relax_data_force(const vector<RlxStep>& steps, const string& filename);
            int write_relax_data_stress(const vector<RlxStep>& steps, const string& filename);
            int write_static_data_energy(const vector<StcStep>& steps,const string& filename);

            int draw_relax_data_energy(const vector<RlxStep>& steps, const string& filename);
            int draw_static_data_energy(const vector<StcStep>& steps, const string& filename);

            const vector<RlxStep>& get_relax_steps() const { return rlx_info; }
            const vector<StcStep>& get_static_steps() const { return stc_info; }

            bool has_relax_data() const { return !rlx_info.empty(); }
            bool has_static_data() const { return !stc_info.empty(); }
        private:
            vector<RlxStep> rlx_info;
            vector<StcStep> stc_info;
            string readfile;

            vector<RlxStep> read_relax_steps(const string& filename);
            vector<StcStep> read_static_steps(const string& filename);
    };
}

#endif