#pragma once
#ifndef _POTCAR_
#define _POTCAR_

#include<stdio.h>
#include<string.h>
#include<stdlib.h>
#include<string>
#include<unistd.h>
#include<vector>
#include<algorithm>
#if defined(__MINGW32__) || defined(_WIN32)
#include <windows.h>
#else
#include <sys/uio.h>
#endif
#include<read_write.h>
#include<sys/types.h>
#if defined(__MINGW32__) || defined(_WIN32)
#include <shlobj.h>
#else
#include <pwd.h>
#include <unistd.h>
#endif
using namespace std;
void pot_merge(const char file[], char mode[], vector<string> label);

void pot_merge_element(vector<string> element, char mode[], vector<string> label);

void check();

void check_one(int filenumb);

#endif