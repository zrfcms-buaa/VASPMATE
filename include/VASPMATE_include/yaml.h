#ifndef YAML_HANDLER_H
#define YAML_HANDLER_H

#include <string>
#include <vector>
#include "tools.h"
using namespace std;

class YamlHandler
{
    public:
        int operator_yaml(int argc, char* argv[]);
        static string ReadFromYaml(const string& filePath, const string& key);
        static void WriteToYaml(const string& filePath, const string& key, const string& value);
    private:
        static vector<string> SplitKeyPath(const string& key);
        static string Trim(const string& str);

};

#endif