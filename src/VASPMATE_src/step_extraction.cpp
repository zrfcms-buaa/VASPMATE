#include"../../include/VASPMATE_include/step_extraction.h"

_stepextra::StepExtractor::StepExtractor(string FILENAME)
{
    if (VM_fileexist(FILENAME.c_str()))
    {
        readfile = FILENAME;
        cout<< "VASPMATE will obtain the ion/ele-step information from " << FILENAME << " ." <<endl;
    }
    else if(VM_fileexist("OUTCAR") && FILENAME != "OUTCAR")
    {
        readfile = "OUTCAR";
        cout<< "VASPMATE will obtain the ion/ele-step information from OUTCAR." <<endl;
    }
    else if(VM_fileexist("OSZICAR") && FILENAME != "OSZICAR")
    {
        readfile = "OSZICAR";
        cout<< "No OUTCAR! VASPMATE will obtain the ion/ele-step information from OSZICAR." << endl;
    }
    else
        throw runtime_error("No OUTCAR/OSZICAR is found!");
    rlx_info = read_relax_steps(readfile);
    stc_info = read_static_steps(readfile);
}

// VASPMATE --step -rlx; VASPMATE --step -stc
int _stepextra::StepExtractor::operator_step_extraction(int argc, char* argv[])
{
    int p_rlx; int p_stc;
    int check_rlx = check_para(argc, argv, "-rlx", 0 , &p_rlx);
    int check_stc = check_para(argc, argv, "-stc", 0 , &p_stc);
    
    if (check_rlx == 1 && check_stc == 1)
        return -1;
    if (check_rlx == 1)
    {
        if (has_relax_data())
        {
            if(get_relax_steps().size() <= 1)
                cout<< "Warning: VASPMATE does not consider this a relaxtion process!" << endl;
            
            int p_ion;
            int check_ion = check_para(argc, argv, "-ion", 1 , &p_ion);
            if (check_ion == 1)
            {
                string filename_write = "Energy_step_rlx_ion" + string(argv[p_ion + 1]) + ".dat";
                string filename_draw = "Energy_step_rlx_ion" + string(argv[p_ion + 1]) + ".spco";
                _stepextra::StepExtractor::write_static_data_energy(get_relax_steps()[atoi(argv[p_ion + 1])].ele_steps, filename_write);
                _stepextra::StepExtractor::draw_static_data_energy(get_relax_steps()[atoi(argv[p_ion + 1])].ele_steps, filename_draw);
            }
            _stepextra::StepExtractor::write_relax_data_energy(get_relax_steps(), "Energy_step_rlx.dat");
            _stepextra::StepExtractor::draw_relax_data_energy(get_relax_steps(), "Energy_step_rlx.spco");
            if (readfile == "OUTCAR")
            {
                _stepextra::StepExtractor::write_relax_data_force(get_relax_steps(), "Force_step_rlx.dat");
                _stepextra::StepExtractor::write_relax_data_stress(get_relax_steps(), "Stress_step_rlx.dat");
            }
        }
        else
            cout<< "Error: No data has been extracted! Please check the OUTCAR/OSZICAR!" << endl;
    }
    else if (check_stc == 1)
    {
        if (has_static_data())
        {
            if(get_relax_steps().size() > 1)
                cout<< "Warning: VASPMATE does not consider this a self-consistent process!" << endl;

            _stepextra::StepExtractor::write_static_data_energy(get_static_steps(), "Energy_step_stc.dat");
            _stepextra::StepExtractor::draw_static_data_energy(get_static_steps(), "Energy_step_stc.spco");
        }
        else
            cout<< "Error: No data has been extracted! Please check the OUTCAR/OSZICAR!" << endl;
    }
    return 0;
}

vector<_stepextra::RlxStep> _stepextra::StepExtractor::read_relax_steps(const string& filename)
{
    vector<RlxStep> _rlx_info;
    if (filename == "OUTCAR")
    {
        FILE *fp = fopen("OUTCAR", "r");
        char buf[1024]; RlxStep current_ion = {-1};
        //Iteration      4(   1)
        regex ion_pattern(R"(Iteration\s+(\d+)\s*\(\s*(\d+)\s*\))");
        vector<double> ans(6);//11          22          33          23          13          12
        cmatch match;
        while (fgets(buf, 1024, fp) != NULL)
        {
            if (regex_search(buf, match, ion_pattern)) 
            {
                int ion = stoi(match[1]);
                int ele = stoi(match[2]);

                //New ion
                if (ion != current_ion.ion_step) 
                {
                    if (current_ion.ion_step != -1)
                        _rlx_info.push_back(current_ion);
                    current_ion = RlxStep{ion, {}, NAN, NAN, NAN, NAN, NAN, {}, {}};
                }
                current_ion.ele_steps.push_back(StcStep{ele, NAN, NAN, NAN});
            }
            if (strstr(buf, "Free energy of the ion-electron system (eV)")) 
            {
                string block;
                while (fgets(buf, 1024, fp)) 
                {
                    block += buf;
                    if (strstr(buf, "energy without entropy")) break;
                }

                //free energy    TOTEN  =
                regex tot_en(R"(free\s+energy\s+TOTEN\s+=\s+([-\d.]+))");
                if (regex_search(block.c_str(), match, tot_en)) 
                {
                    double val = stod(match[1]);
                    if (!current_ion.ele_steps.empty())
                        current_ion.ele_steps.back().ele_free_energy_TOTEN = val;
                }

                //energy without entropy =
                regex no_entropy(R"(energy\s+without\s+entropy\s*=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, no_entropy)) 
                {
                    double val = stod(match[1]);
                    if (!current_ion.ele_steps.empty())
                        current_ion.ele_steps.back().ele_energy_without_entropy = val;
                }
                
                //energy(sigma->0) =
                regex sigma0(R"(energy\(sigma->0\)\s*=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, sigma0)) 
                {
                    double val = stod(match[1]);
                    if (!current_ion.ele_steps.empty())
                        current_ion.ele_steps.back().ele_energy_sigma_0 = val;
                }
            }
            if (strstr(buf, "FREE ENERGIE OF THE ION-ELECTRON SYSTEM (eV)")) 
            {
                string block;
                bool found_end = false;
                while (fgets(buf, 1024, fp) != NULL) 
                {
                    if (regex_search(buf, match, ion_pattern)) 
                    {
                        fseek(fp, -strlen(buf), SEEK_CUR);
                        break;
                    }
                    block += buf;
                    if (strstr(buf, "energy without entropy")) 
                    {
                        found_end = true;
                        break;
                    }
                }

                //free energy    TOTEN  = [value] eV
                regex tot_en(R"(free\s+energy\s+TOTEN\s*=\s*([-\d.]+)\s*eV?)");
                if (regex_search(block.c_str(), match, tot_en))
                    current_ion.ion_free_energy_TOTEN = stod(match[1]);

                //energy without entropy = [value]
                regex no_entropy(R"(energy\s+without\s+entropy=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, no_entropy)) 
                    current_ion.ion_energy_without_entropy = stod(match[1]);
                
                //energy(sigma->0) = [value]
                regex sigma0(R"(energy\(sigma->0\)\s*=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, sigma0)) 
                    current_ion.ion_energy_sigma_0 = stod(match[1]);
                
                //enthalpy is TOTEN = [value] eV
                regex enthalpy(R"(enthalpy\s+is\s+TOTEN\s*=\s*([-\d.]+)\s*eV)");
                if (regex_search(block.c_str(), match, enthalpy))
                    current_ion.ion_enthalpy_is_TOTEN = stod(match[1]);

                //P V= [value]
                regex pv(R"(P\s*V=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, pv))
                    current_ion.ion_P_V = stod(match[1]);
            }
            if (strstr(buf, "TOTAL-FORCE"))
            {
                vector<vector<double>> atom_forces;
                vector<double> total_drift;
                while (fgets(buf, 1024, fp) != NULL) 
                {
                    if (strstr(buf, "----")) continue;
                    if (strstr(buf, "total drift:")) 
                    {
                        double dx, dy, dz;
                        if (sscanf(buf, "%*s%*s%lf%lf%lf", &dx, &dy, &dz) == 3) 
                            total_drift = {dx, dy, dz};
                        break;
                    }
                    double x, y, z, fx, fy, fz;
                    if (sscanf(buf, "%lf%lf%lf%lf%lf%lf", &x, &y, &z, &fx, &fy, &fz) == 6)
                        atom_forces.push_back({fx, fy, fz});
                }
                for (const auto& f : atom_forces) 
                {
                    double magnitude = sqrt(f[0]*f[0] + f[1]*f[1] + f[2]*f[2]);
                    current_ion.force.push_back(magnitude);
                }
                if (!total_drift.empty()) 
                {
                    double drift_magnitude = sqrt(total_drift[0]*total_drift[0] + total_drift[1]*total_drift[1] + total_drift[2]*total_drift[2]);
                    current_ion.total_drift = drift_magnitude;
                }
            }
            if (strstr(buf, "in kB"))
            {
                //XX          YY          ZZ          XY          YZ          ZX
                sscanf(buf, "%*s%*s%lf%lf%lf%lf%lf%lf", &ans[0], &ans[1], &ans[2], &ans[5], &ans[3], &ans[4]);
                current_ion.stress = ans;
            }
        }
        if (current_ion.ion_step != -1)
            _rlx_info.push_back(current_ion);
        fclose(fp);
    }
    else if (filename == "OSZICAR")
    {
        FILE *fp = fopen("OSZICAR", "r");
        char buf[1024];
        RlxStep current_ion = RlxStep{-1, {}, NAN, NAN, NAN, NAN, NAN, {}, {}};
        while (fgets(buf, 1024, fp) != NULL)
        {
            if (strstr(buf, ":"))
            {
                StcStep ele_step = StcStep{-1, NAN, NAN, NAN};
                sscanf(buf, "%*s%d%lf", &ele_step.ele_step, &ele_step.ele_free_energy_TOTEN);
                current_ion.ele_steps.push_back(ele_step);
            }
            if (strstr(buf, "F="))
            {
                sscanf(buf, "%d%*s%lf%*s%lf", &current_ion.ion_step, &current_ion.ion_free_energy_TOTEN, &current_ion.ion_energy_sigma_0);
                _rlx_info.push_back(current_ion);
                current_ion = RlxStep{-1, {}, NAN, NAN, NAN, NAN, NAN, {}, {}};
            }
        }
        fclose(fp);
    }
    return _rlx_info;
}

vector<_stepextra::StcStep> _stepextra::StepExtractor::read_static_steps(const string& filename)
{
    vector<StcStep> _stc_info;
    if (filename == "OUTCAR")
    {
        FILE *fp = fopen("OUTCAR", "r");
        char buf[1024]; StcStep current_ele;
        //Iteration      1(   1)
        regex ion_pattern(R"(Iteration\s+(\d+)\s*\(\s*(\d+)\s*\))");
        cmatch match;
        while (fgets(buf, 1024, fp) != NULL)
        {
            if (regex_search(buf, match, ion_pattern)) 
            {
                int ion = stoi(match[1]);
                int ele = stoi(match[2]);
                current_ele = StcStep{ele, NAN, NAN, NAN};
            }
            if (strstr(buf, "Free energy of the ion-electron system (eV)")) 
            {
                string block;
                while (fgets(buf, 1024, fp)) 
                {
                    block += buf;
                    if (strstr(buf, "energy without entropy")) break;
                }

                //free energy    TOTEN  =
                regex tot_en(R"(free\s+energy\s+TOTEN\s+=\s+([-\d.]+))");
                if (regex_search(block.c_str(), match, tot_en)) 
                {
                    double val = stod(match[1]);
                    current_ele.ele_free_energy_TOTEN = val;
                }

                //energy without entropy =
                regex no_entropy(R"(energy\s+without\s+entropy\s*=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, no_entropy)) 
                {
                    double val = stod(match[1]);
                    current_ele.ele_energy_without_entropy = val;
                }
                
                //energy(sigma->0) =
                regex sigma0(R"(energy\(sigma->0\)\s*=\s*([-\d.]+))");
                if (regex_search(block.c_str(), match, sigma0)) 
                {
                    double val = stod(match[1]);
                    current_ele.ele_energy_sigma_0 = val;
                }
                if (current_ele.ele_step != -1)
                    _stc_info.push_back(current_ele);        
            }
        }
    }
    else if (filename == "OSZICAR")
    {
        FILE *fp = fopen("OSZICAR", "r");
        char buf[1024];
        RlxStep current_ion = RlxStep{-1, {}, NAN, NAN, NAN, NAN, NAN, {}, {}};
        while (fgets(buf, 1024, fp) != NULL)
        {
            if (strstr(buf, ":"))
            {
                StcStep ele_step = StcStep{-1, NAN, NAN, NAN};
                sscanf(buf, "%*s%d%lf", &ele_step.ele_step, &ele_step.ele_free_energy_TOTEN);
                _stc_info.push_back(ele_step);
            }
        }
        fclose(fp);
    }
    return _stc_info;
}

int _stepextra::StepExtractor::write_relax_data_energy(const vector<RlxStep>& steps, const string& filename)
{
    FILE* fp_energy = fopen(filename.c_str(), "w");
    if (readfile  == "OUTCAR")
    {
        fprintf(fp_energy, "%-8s  %-17s  %-20s  %-15s  %-18s  %-18s\n", "ion_step", "free_energy_TOTEN", "energy_without_entropy", "energy_sigma_0", "enthalpy_is_TOTEN", "P_V");
        for(size_t i = 0; i < steps.size(); i++)
        {
            fprintf(fp_energy, "%8d %18.8lf %18.8lf %18.8lf %18.8lf %18.8lf\n", steps[i].ion_step, steps[i].ion_free_energy_TOTEN, steps[i].ion_energy_without_entropy, 
                                                                                        steps[i].ion_energy_sigma_0, steps[i].ion_enthalpy_is_TOTEN, steps[i].ion_P_V);
        }
    }
    else if (readfile  == "OSZICAR")
    {
        fprintf(fp_energy, "%-8s  %-17s  %-15s\n", "ion_step", "free_energy_TOTEN", "energy_sigma_0");
        for(size_t i = 0; i < steps.size(); i++)
        {
            fprintf(fp_energy, "%8d %18.8lf %18.8lf\n", steps[i].ion_step, steps[i].ion_free_energy_TOTEN, steps[i].ion_energy_sigma_0);
        }
    }
    fclose(fp_energy);
    printf("Written %s file!\n", filename.c_str());
    return 0;
}

int _stepextra::StepExtractor::write_relax_data_force(const vector<RlxStep>& steps, const string& filename)
{
    FILE* fp_force = fopen(filename.c_str(), "w");
    fprintf(fp_force, "%-8s  %-11s", "ion_step", "drift_force");
    for (size_t i = 0; i < steps[0].force.size(); ++i)
        fprintf(fp_force, "  %-11s", ("atom" + to_string(i+1)).c_str());
    fprintf(fp_force, "\n");

    for (const auto& step : steps) 
    {
        fprintf(fp_force, "%8d  %10.6lf", step.ion_step, step.total_drift);
        for (double force : step.force)
            fprintf(fp_force, "  %10.6lf", force);
        fprintf(fp_force, "\n");
    }
    fclose(fp_force);
    printf("Written %s file!\n", filename.c_str());   
    return 0;
}

int _stepextra::StepExtractor::write_relax_data_stress(const vector<RlxStep>& steps, const string& filename)
{
    FILE* fp_stress = fopen(filename.c_str(), "w");
    fprintf(fp_stress, "%-8s  %-11s  %-11s  %-11s  %-11s  %-11s  %-11s\n", "ion_step", "XX", "YY", "ZZ", "XY", "YZ", "ZX");
    for(const auto& step : steps)
    {
        fprintf(fp_stress, "%8d  ", step.ion_step);
        for (double stress : step.stress)
            fprintf(fp_stress, "  %10.5lf", stress);
        fprintf(fp_stress, "\n");
    }
    fclose(fp_stress);
    printf("Written %s file!\n", filename.c_str());
    return 0;
}

int _stepextra::StepExtractor::write_static_data_energy(const vector<StcStep>& steps, const string& filename)
{
    FILE* fp_energy = fopen(filename.c_str(), "w");
    if (readfile  == "OUTCAR")
    {
        fprintf(fp_energy, "%-8s  %-17s  %-20s  %-15s\n", "ele_step", "free_energy_TOTEN", "energy_without_entropy", "energy_sigma_0");
        for(size_t i = 0; i < steps.size(); i++)
        {
            fprintf(fp_energy, "%8d %18.8lf %18.8lf %18.8lf\n", steps[i].ele_step, steps[i].ele_free_energy_TOTEN, steps[i].ele_energy_without_entropy, steps[i].ele_energy_sigma_0);
        }
    }
    if (readfile  == "OSZICAR")
    {
        fprintf(fp_energy, "%-8s  %-17s\n", "ele_step", "free_energy_TOTEN");
        for(size_t i = 0; i < steps.size(); i++)
        {
            fprintf(fp_energy, "%8d %18.8lf\n", steps[i].ele_step, steps[i].ele_free_energy_TOTEN);
        }
    }
    fclose(fp_energy);
    printf("Written %s file!\n", filename.c_str());
    return 0;
}

int _stepextra::StepExtractor::draw_relax_data_energy(const vector<RlxStep>& steps, const string& filename)
{
    int maxnub = steps.size();

    vector<int> X;
    vector<string> legend_names;
    vector<vector<double>> Y;

    if (steps.empty()) return 0;
    
    const auto& first_step = steps[0];
    bool has_TOTEN           = !isnan(first_step.ion_free_energy_TOTEN);
    bool has_without_entropy = !isnan(first_step.ion_energy_without_entropy);
    bool has_sigma_0         = !isnan(first_step.ion_energy_sigma_0);
    bool has_enthalpy        = !isnan(first_step.ion_enthalpy_is_TOTEN);
    bool has_P_V             = !isnan(first_step.ion_P_V);

    X.reserve(maxnub);
    vector<double> Y_TOTEN, Y_without_entropy, Y_sigma_0, Y_enthalpy, Y_P_V;
    if (has_TOTEN)           Y_TOTEN.resize(maxnub, NAN);
    if (has_without_entropy) Y_without_entropy.resize(maxnub, NAN);
    if (has_sigma_0)         Y_sigma_0.resize(maxnub, NAN);
    if (has_enthalpy)        Y_enthalpy.resize(maxnub, NAN);
    if (has_P_V)             Y_P_V.resize(maxnub, NAN);

    for (size_t i = 0; i < steps.size(); ++i) 
    {
        const auto& step = steps[i];
        X.push_back(step.ion_step);

        if (has_TOTEN)           Y_TOTEN[i]           = step.ion_free_energy_TOTEN;
        if (has_without_entropy) Y_without_entropy[i] = step.ion_energy_without_entropy;
        if (has_sigma_0)         Y_sigma_0[i]         = step.ion_energy_sigma_0;
        if (has_enthalpy)        Y_enthalpy[i]        = step.ion_enthalpy_is_TOTEN;
        if (has_P_V)             Y_P_V[i]             = step.ion_P_V;
    }

    if (has_TOTEN)           { Y.push_back(Y_TOTEN);           legend_names.push_back("free_energy_TOTEN");}
    if (has_without_entropy) { Y.push_back(Y_without_entropy); legend_names.push_back("energy_without_entropy");}
    if (has_sigma_0)         { Y.push_back(Y_sigma_0);         legend_names.push_back("energy_sigma_0");}
    if (has_enthalpy)        { Y.push_back(Y_enthalpy);        legend_names.push_back("enthalpy_is_TOTEN");}
    if (has_P_V)             { Y.push_back(Y_P_V);             legend_names.push_back("P_V");}

    PlotMultiCurves(X, Y, "Step", "Energy(eV)", legend_names, filename);
    printf("Written %s file!\n", filename.c_str());
    return 0;
}

int _stepextra::StepExtractor::draw_static_data_energy(const vector<StcStep>& steps, const string& filename)
{
    int maxnub = steps.size();

    vector<int> X;
    vector<string> legend_names;
    vector<vector<double>> Y;

    if (steps.empty()) return 0;
    
    const auto& first_step = steps[0];
    bool has_TOTEN           = !isnan(first_step.ele_free_energy_TOTEN);
    bool has_without_entropy = !isnan(first_step.ele_energy_without_entropy);
    bool has_sigma_0         = !isnan(first_step.ele_energy_sigma_0);

    X.reserve(maxnub);
    vector<double> Y_TOTEN, Y_without_entropy, Y_sigma_0, Y_enthalpy, Y_P_V;
    if (has_TOTEN)           Y_TOTEN.resize(maxnub, NAN);
    if (has_without_entropy) Y_without_entropy.resize(maxnub, NAN);
    if (has_sigma_0)         Y_sigma_0.resize(maxnub, NAN);

    for (size_t i = 0; i < steps.size(); ++i) 
    {
        const auto& step = steps[i];
        X.push_back(i + 1);

        if (has_TOTEN)           Y_TOTEN[i]           = step.ele_free_energy_TOTEN;
        if (has_without_entropy) Y_without_entropy[i] = step.ele_energy_without_entropy;
        if (has_sigma_0)         Y_sigma_0[i]         = step.ele_energy_sigma_0;
    }

    if (has_TOTEN)           { Y.push_back(Y_TOTEN);           legend_names.push_back("free_energy_TOTEN");}
    if (has_without_entropy) { Y.push_back(Y_without_entropy); legend_names.push_back("energy_without_entropy");}
    if (has_sigma_0)         { Y.push_back(Y_sigma_0);         legend_names.push_back("energy_sigma_0");}

    PlotMultiCurves(X, Y, "Step", "Energy(eV)", legend_names, filename);
    printf("Written %s file!\n", filename.c_str());
    return 0;
}