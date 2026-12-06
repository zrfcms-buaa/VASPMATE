#pragma once
#ifndef _ENTH_
#define _ENTH_

#include<stdio.h>
#include<stdlib.h>
#include<vector>
#include<map>
#include<string>
#include<string.h>
#include"tools.h"
#include"read_write.h"
#include "../../include/ssh_include/session.h"
#include "../../include/ssh_include/operator.h"

using namespace std;
namespace enth
{
    int operator_enth(int argc, char* argv[]);
    void micid_convexhull(string path_, vector<double> ref_en); //Search for folders named 0001, 0002, 0003, ... in the path, then enter them to extract data.
    void Formation_Enthalpy(vector<double> ref_en);
    void daemon_convexhull(string path1, string path2, vector<double> ref_en); //Save the calculation results in 1 to the convex_hull.data file in 2.
    void daemon_convexhull_ssh(string& path1, string& path2, vector<double>& ref_en, shared_ptr<VASPMATE_SSH::SSH_operator> ssh_ops); //Save the calculation results(ssh) in 1 to the convex_hull.data file in 2.
}

#endif