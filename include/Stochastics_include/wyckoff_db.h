#ifndef WYCKOFF_DB_H
#define WYCKOFF_DB_H

struct WyckoffOp {
    double M[3][3];
    double T[3];
};

struct WyckoffSite {
    const char* letter;
    int multiplicity;
    int dof;
    int num_ops;
    const WyckoffOp* ops;
};

struct SpaceGroupDB {
    int sg_num;
    int num_sites;
    const WyckoffSite* sites;
};

extern const SpaceGroupDB Wyckoff_Database[230];

#endif