#include "../../include/Stochastics_include/icsd_proto.h"
#include "../../include/Stochastics_include/tools.h"
#include <cmath>
#include <cstring>
#include <sstream>
#include <algorithm>

// ============================================================
// Empirical atomic volume
// ============================================================
static double get_empirical_volume(int atomic_number) {
    static const double v[119] = {
        0.0,5.0,15.0,21.6,8.1,7.6,5.7,5.0,11.0,11.0,
        20.0,39.4,23.2,16.6,20.0,28.0,25.8,30.0,35.0,
        75.3,43.5,25.0,17.6,13.9,12.0,12.2,11.8,11.1,10.9,11.8,
        15.2,19.6,22.6,21.5,27.3,35.0,40.0,
        92.4,56.1,33.0,23.3,18.0,15.6,14.3,13.5,13.8,14.7,17.1,
        21.6,26.1,27.0,30.2,34.0,42.0,50.0,
        117.0,63.0
    };
    if (atomic_number > 0 && atomic_number <= 56) return v[atomic_number];
    else if (atomic_number > 56 && atomic_number <= 71) return 32.0;
    else if (atomic_number > 71 && atomic_number <= 86) return 22.0;
    else if (atomic_number > 86) return 35.0;
    return 15.0;
}

// ============================================================
// Parse helpers
// ============================================================
static std::vector<double> parse_doubles(const std::string& s) {
    std::vector<double> v;
    std::istringstream iss(s);
    double val;
    while (iss >> val) v.push_back(val);
    return v;
}
static std::vector<int> parse_ints(const std::string& s) {
    std::vector<int> v;
    std::istringstream iss(s);
    int val;
    while (iss >> val) v.push_back(val);
    return v;
}
static double det3(const double m[3][3]) {
    return m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])
         - m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])
         + m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
}
static void scale_lattice(double lat[3][3], double factor) {
    for (int i=0;i<3;i++) for (int j=0;j<3;j++) lat[i][j]*=factor;
}

// ============================================================
// Count distinct site_type values. Returns number of distinct types.
// type_ids[] stores the actual type IDs (0..n_types-1 after compaction)
// ============================================================
static int count_site_types(const std::string& st_str, int counts[5], int type_ids[5]) {
    std::vector<int> st = parse_ints(st_str);
    int raw_counts[5] = {0};
    for (int v : st) {
        if (v >= 0 && v < 5) raw_counts[v]++;
    }
    // Compact: only keep non-zero types, map to consecutive 0..k-1
    int n = 0;
    for (int i = 0; i < 5; i++) {
        if (raw_counts[i] > 0) {
            counts[n] = raw_counts[i];
            type_ids[n] = i;      // actual type ID → compact index
            n++;
        }
    }
    return n;
}

// ============================================================
// Enumerate all valid element-to-site_type mappings
// ============================================================
static void enumerate_perms(
    int depth, int n_elems, int sc,
    const int site_counts[5],
    const std::vector<int>& atom_counts,
    std::vector<int>& current,
    std::vector<bool>& used,
    std::vector<std::vector<int>>& results)
{
    if (depth == n_elems) {
        for (int i = 0; i < n_elems; i++) {
            if (atom_counts[i] > site_counts[current[i]] * sc) return;
        }
        results.push_back(current);
        return;
    }
    for (int t = 0; t < n_elems; t++) {
        if (used[t]) continue;
        used[t] = true;
        current[depth] = t;
        if (atom_counts[depth] <= site_counts[t] * sc) {
            enumerate_perms(depth+1, n_elems, sc, site_counts,
                           atom_counts, current, used, results);
        }
        used[t] = false;
    }
}

// ============================================================
// NEW: Query prototypes — match by number of site_types
// Returns ProtoRecord list with valid_perms populated
// ============================================================
std::vector<ProtoRecord> query_icsd_prototypes(
    const std::vector<int>& atom_counts,
    const std::vector<std::string>& elements,
    int max_supercell)
{
    std::vector<ProtoRecord> results;
    int n_elems = (int)elements.size();
    bool mode_b = atom_counts.empty();

    int total_atoms = 0;
    if (!mode_b) for (int c : atom_counts) total_atoms += c;

    if (mode_b)
        printf("[ICSD] Mode B: querying all %d-element prototypes...\n", n_elems);
    else
        printf("[ICSD] Querying %d-element system (%d atoms total)...\n",
               n_elems, total_atoms);

    for (int i = 0; i < ICSD_DB_SIZE; i++) {
        const IcsdStaticTemplate& t = ICSD_DB[i];

        // Guard: skip entries with zero atoms
        if (t.num_atoms <= 0) continue;

        // Count distinct site_types (compacted, non-zero only)
        int site_counts[5] = {0};
        int type_ids[5] = {0};
        int n_types = count_site_types(t.site_types, site_counts, type_ids);

        // Must match number of user elements, and types must be consecutive
        if (n_types != n_elems) continue;
        bool has_gaps = false;
        for (int j = 0; j < n_types; j++) {
            if (type_ids[j] != j) { has_gaps = true; break; }
        }
        if (has_gaps) continue;

        int sc = 1;
        std::vector<int> eff_atom_counts = atom_counts;

        if (!mode_b) {
            // Mode A: supercell compatibility with user-provided atom counts
            if (total_atoms % t.num_atoms != 0) continue;
            sc = total_atoms / t.num_atoms;
            if (sc < 1 || sc > max_supercell) continue;
        } else {
            // Mode B: atom_counts = site_counts (exact match, no supercell)
            eff_atom_counts.resize(n_elems);
            for (int j = 0; j < n_elems; j++) eff_atom_counts[j] = site_counts[j];
        }

        // Check site types parsed count
        std::vector<int> st = parse_ints(t.site_types);
        if ((int)st.size() != t.num_atoms) continue;

        // Enumerate valid element-to-site_type mappings
        std::vector<std::vector<int>> valid_perms;
        if (mode_b) {
            // Mode B: all n! permutations are valid (atom_counts = site_counts)
            std::vector<int> base(n_elems);
            for (int j = 0; j < n_elems; j++) base[j] = j;
            do { valid_perms.push_back(base); } while (std::next_permutation(base.begin(), base.end()));
        } else {
            std::vector<int> current(n_elems);
            std::vector<bool> used(n_elems, false);
            enumerate_perms(0, n_elems, sc, site_counts, eff_atom_counts,
                           current, used, valid_perms);
        }

        if (valid_perms.empty()) continue;

        ProtoRecord pr;
        pr.icsd_id         = t.icsd_id;
        pr.spacegroup       = t.spacegroup;
        pr.num_atoms        = t.num_atoms;
        pr.wyckoff_sequence = t.wyckoff_sequence;
        pr.site_types_str   = t.site_types;
        pr.lattice_str      = t.lattice;
        pr.frac_coords_str  = t.coords;
        pr.num_types        = n_types;
        for (int j = 0; j < 5; j++) { pr.site_counts[j] = site_counts[j]; pr.type_ids[j] = type_ids[j]; }
        pr.valid_perms      = valid_perms;
        results.push_back(pr);
    }

    printf("[ICSD] Found %zu compatible prototypes\n", results.size());

    // Sort: prefer larger prototypes (closer match → less supercell)
    std::sort(results.begin(), results.end(),
        [](const ProtoRecord& a, const ProtoRecord& b) {
            return a.num_atoms > b.num_atoms;
        });

    return results;
}

// ============================================================
// Generate POSCAR with a specific element-to-site_type mapping
// ============================================================
bool generate_from_prototype(
    const ProtoRecord& proto,
    const std::vector<int>& atom_counts,
    const std::vector<std::string>& elements,
    double target_volume,
    const char* output_file,
    const std::vector<int>& elem_to_type)
{
    int total_atoms = 0;
    for (int c : atom_counts) total_atoms += c;

    std::vector<double> lat_vec = parse_doubles(proto.lattice_str);
    std::vector<double> frac_all = parse_doubles(proto.frac_coords_str);
    std::vector<int>    site_types = parse_ints(proto.site_types_str);

    if (lat_vec.size() != 9 || frac_all.size() != (size_t)(3*proto.num_atoms)
        || site_types.size() != (size_t)proto.num_atoms) {
        fprintf(stderr, "[ICSD] Bad data for %s\n", proto.icsd_id.c_str());
        return false;
    }

    double proto_lat[3][3];
    for (int i=0;i<3;i++) for(int j=0;j<3;j++) proto_lat[i][j]=lat_vec[i*3+j];

    int sc = total_atoms / proto.num_atoms; if (sc<1) sc=1;

    // --- Determine type-to-element mapping ---
    // elem_to_type[e] = t means user element e → prototype site_type t
    // We want: site_type_type t → user element elem
    int type_to_elem[5];
    for (int e = 0; e < proto.num_types; e++) {
        type_to_elem[e] = -1;
    }
    for (int e = 0; e < (int)elem_to_type.size(); e++) {
        int t = elem_to_type[e];
        type_to_elem[t] = e;
    }

    // Verify all types mapped
    for (int t = 0; t < proto.num_types; t++) {
        if (type_to_elem[t] < 0) {
            fprintf(stderr, "[ICSD] Incomplete mapping for %s\n", proto.icsd_id.c_str());
            return false;
        }
    }

    // Target volume
    double V_target = 0.0;
    for (int i = 0; i < (int)atom_counts.size(); i++) {
        char buf[3]; strncpy(buf, elements[i].c_str(), 2); buf[2] = '\0';
        int an_e; getAtomNum(buf, an_e);
        V_target += atom_counts[i] * get_empirical_volume(an_e);
    }
    if (target_volume > 0.0) V_target = target_volume;

    // Supercell grid
    int sc_a=1, sc_b=1, sc_c=1;
    { int rem=sc; int d[3]={1,1,1};
      for(int dv=2; rem>1 && dv<=sc; dv++) {
        while(rem%dv==0){
            int* m=&d[0];
            if(d[1]<*m)m=&d[1];
            if(d[2]<*m)m=&d[2];
            *m*=dv; rem/=dv;
        }
      }
      sc_a=d[0]; sc_b=d[1]; sc_c=d[2]; }

    double out_lat[3][3];
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) out_lat[i][j]=proto_lat[i][j];
    for(int j=0;j<3;j++) out_lat[0][j]*=sc_a;
    for(int j=0;j<3;j++) out_lat[1][j]*=sc_b;
    for(int j=0;j<3;j++) out_lat[2][j]*=sc_c;
    double scale = pow(V_target / fabs(det3(out_lat)), 1.0/3.0);
    scale_lattice(out_lat, scale);

    // Build POSCAR
    POSCAR pos; memset(&pos, 0, sizeof(POSCAR));

    // Title shows ICSD id + mapping
    std::ostringstream title_ss;
    title_ss << "ICSD-" << proto.icsd_id << " spg=" << proto.spacegroup
             << " map=";
    for (int e = 0; e < (int)elem_to_type.size(); e++) {
        if (e > 0) title_ss << ",";
        title_ss << elements[e] << "->" << elem_to_type[e];
    }
    std::string title_str = title_ss.str();
    snprintf(pos.title, MAX_NCHAR, "%s", title_str.c_str());

    pos.latt = 1.0; pos.ifix = 1; pos.iflg = 0;
    for (int i=0;i<3;i++) for(int j=0;j<3;j++) pos.vec[i][j]=out_lat[i][j];
    pos.nant[0] = total_atoms;
    pos.nant[1] = proto.num_types;

    // Set element info per mapped type
    for (int t = 0; t < proto.num_types; t++) {
        int e = type_to_elem[t];
        pos.typenum[t] = atom_counts[e];
        strcpy(pos.elemsym[t], elements[e].c_str());
        char buf[3]; strncpy(buf, elements[e].c_str(), 2); buf[2] = '\0';
        getAtomNum(buf, pos.elemnum[t]);
    }

    // Place atoms with supercell replication
    int idx = 0;
    for (int ci=0;ci<sc_c;ci++) for(int bj=0;bj<sc_b;bj++) for(int ak=0;ak<sc_a;ak++)
        for (int p=0;p<proto.num_atoms;p++) {
            if (idx >= total_atoms) break;
            pos.xyz[idx][0]=(frac_all[p*3+0]+ak)/sc_a;
            pos.xyz[idx][1]=(frac_all[p*3+1]+bj)/sc_b;
            pos.xyz[idx][2]=(frac_all[p*3+2]+ci)/sc_c;
            pos.fix[idx][0]=pos.fix[idx][1]=pos.fix[idx][2]='F';
            idx++;
        }

    FILE* fp = fopen(output_file, "w");
    if (!fp) { fprintf(stderr, "[ICSD] Cannot write %s\n", output_file); return false; }
    savposcar(fp, pos.title, pos.latt, pos.ifix, pos.iflg,
              pos.nant, pos.typenum, pos.elemnum, pos.elemsym,
              pos.vec, pos.xyz, pos.fix);
    fclose(fp);
    return true;
}

// ============================================================
// Crystal system helper (same as generate.cpp)
// ============================================================
static int get_crystal_system(int sg) {
    if (sg >= 1 && sg <= 2) return 1;
    if (sg >= 3 && sg <= 15) return 2;
    if (sg >= 16 && sg <= 74) return 3;
    if (sg >= 75 && sg <= 142) return 4;
    if (sg >= 143 && sg <= 167) return 5;
    if (sg >= 168 && sg <= 194) return 6;
    if (sg >= 195 && sg <= 230) return 7;
    return 0;
}

// ============================================================
// print_icsd_info — global ICSD database statistics
// ============================================================
void print_icsd_info() {
    printf("\n==================================================\n");
    printf(" ICSD Prototype Database Statistics\n");
    printf("==================================================\n");
    printf(" Total entries:           %d\n", ICSD_DB_SIZE);
    printf("\n");

    // Counters
    int n_elem_counts[6] = {0};        // 1~5 elements
    int cs_counts[8] = {0};            // 1~7 crystal systems
    int sg_counts[231] = {0};          // 1~230 space groups
    int min_atoms = 999999, max_atoms = 0;
    int total_site_type_sum = 0;

    for (int i = 0; i < ICSD_DB_SIZE; i++) {
        const IcsdStaticTemplate& t = ICSD_DB[i];

        // Safety: skip obviously invalid entries
        if (t.spacegroup < 1 || t.spacegroup > 230) continue;
        if (t.num_atoms < 1 || t.num_atoms > 10000) continue;
        if (!t.site_types || !t.site_types[0]) continue;
        if (strlen(t.site_types) > 100000) continue;   // sanity: no real site_types > 100KB

        // Element count: parse site_types, count distinct values
        std::vector<int> st = parse_ints(t.site_types);
        int max_type = -1;
        for (int v : st) {
            if (v > max_type) max_type = v;
        }
        int n_elem = max_type + 1;
        if (n_elem >= 1 && n_elem <= 5) n_elem_counts[n_elem]++;
        total_site_type_sum += n_elem;

        // Crystal system
        int cs = get_crystal_system(t.spacegroup);
        if (cs >= 1 && cs <= 7) cs_counts[cs]++;

        // Space group
        if (t.spacegroup >= 1 && t.spacegroup <= 230)
            sg_counts[t.spacegroup]++;

        // Atom count range
        if (t.num_atoms < min_atoms) min_atoms = t.num_atoms;
        if (t.num_atoms > max_atoms) max_atoms = t.num_atoms;
    }

    // Print by element count
    const char* elem_labels[6] = {"", "1-element (unary)",
        "2-element (binary)", "3-element (ternary)",
        "4-element", "5-element"};
    printf(" By element count:\n");
    for (int n = 1; n <= 5; n++) {
        printf("   %-22s %5d  (%4.1f%%)\n", elem_labels[n],
               n_elem_counts[n], 100.0*n_elem_counts[n]/ICSD_DB_SIZE);
    }
    printf("\n");

    // Print by crystal system
    const char* cs_names[8] = {"", "Triclinic", "Monoclinic",
        "Orthorhombic", "Tetragonal", "Trigonal",
        "Hexagonal", "Cubic"};
    printf(" By crystal system:\n");
    for (int c = 1; c <= 7; c++) {
        printf("   %-15s  %5d  (%4.1f%%)\n", cs_names[c],
               cs_counts[c], 100.0*cs_counts[c]/ICSD_DB_SIZE);
    }
    printf("\n");

    // Atom count range
    printf(" Atom count range: %d ~ %d atoms/proto\n", min_atoms, max_atoms);
    printf("\n");

    // Top 10 space groups
    printf(" Top 10 space groups:\n");
    // Collect (sg, count) pairs
    std::vector<std::pair<int,int>> sg_sorted;
    for (int sg = 1; sg <= 230; sg++) {
        if (sg_counts[sg] > 0)
            sg_sorted.push_back({sg_counts[sg], sg});
    }
    std::sort(sg_sorted.begin(), sg_sorted.end(),
              std::greater<std::pair<int,int>>());
    for (int k = 0; k < 10 && k < (int)sg_sorted.size(); k++) {
        printf("   %3d  %-30s : %4d\n",
               sg_sorted[k].second, "",
               sg_sorted[k].first);
    }

    printf("==================================================\n\n");
}
