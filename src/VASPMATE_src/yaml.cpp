#include "../../include/VASPMATE_include/yaml.h"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <stdexcept>
#include <sstream>

using namespace std;

int YamlHandler::operator_yaml(int argc, char* argv[])
{
    int p_read; 
    int p_write;
    bool operationPerformed = false;
    int check_read = check_para(argc, argv, "-read", 1 , &p_read);
    int check_write = check_para(argc, argv, "-write", 2 , &p_write);
    if (check_read == 1)
    {
        string result = YamlHandler::ReadFromYaml(string(argv[2]), string(argv[p_read + 1]));
        cout << "Read successfully: " << argv[p_read + 1] << " = " << result << endl;
        operationPerformed = true;
    }
    else if (check_read == 0)
    {
        cout << "Error: Insufficient parameters for read operation" << endl;
        return 1;
    }
    if (check_write == 1)
    {
        YamlHandler::WriteToYaml(string(argv[2]), string(argv[p_write + 1]), string(argv[p_write + 2]));
        cout << "Write successfully: " << argv[p_write + 1] << " = " << argv[p_write + 2] << endl;
        operationPerformed = true;
    }
    else if (check_write == 0)
    {
        cout << "Error: Insufficient parameters for write operation" << endl;
        return 1;
    }
    if (!operationPerformed)
    {
        cout << "Error: No operation specified" << endl;
        return 1;
    }
    return 0;
}

vector<string> YamlHandler::SplitKeyPath(const string& key)
{
    vector<string> keys;
    stringstream ss(key);
    string item;
    while (getline(ss, item, '.'))
    {
        if (!item.empty())
            keys.push_back(item);
    }
    return keys;
}

string YamlHandler::ReadFromYaml(const string& filePath, const string& key)
{
    try {
        YAML::Node config = YAML::LoadFile(filePath);
        vector<string> keys = SplitKeyPath(key);
        YAML::Node currentNode = config;
        for (const auto& k : keys)
        {
            if (currentNode[k])
                currentNode = currentNode[k];
            else
                throw runtime_error("Key not found: " + k);
        }
        if (currentNode.IsScalar())
            return currentNode.as<string>();
        else
            throw runtime_error("Key is not a scalar value: " + key);
    } catch (const exception& e) {
        throw runtime_error("YAML read error: " + string(e.what()));
    }
}

string YamlHandler::Trim(const string& str)
{
    size_t start = str.find_first_not_of(" \t");
    size_t end = str.find_last_not_of(" \t");
    return (start == string::npos) ? "" : str.substr(start, end - start + 1);
}

void YamlHandler::WriteToYaml(const string& filePath, const string& key, const string& value)
{
    ifstream fin(filePath);
    if (!fin.is_open())
        throw runtime_error("Cannot open file: " + filePath);
    vector<string> lines;
    string line;
    while (getline(fin, line))
    {
        lines.push_back(line);
    }
    fin.close();
    vector<string> keys = SplitKeyPath(key);
    int expectedIndent = 0;
    size_t startLine = 0;
    bool foundAndModified = false;
    for (size_t level = 0; level < keys.size(); ++level)
    {
        bool found = false;
        for (size_t i = startLine; i < lines.size(); ++i)
        {
            string currentLine = lines[i];
            int indent = 0;
            while (indent < currentLine.size() && (currentLine[indent] == ' ' || currentLine[indent] == '\t'))
            {
                indent++;
            }
            string content = currentLine.substr(indent);
            if (content.empty() || content[0] == '#') continue;
            size_t colonPos = content.find(':');
            if (colonPos == string::npos) continue;
            string currentKey = Trim(content.substr(0, colonPos));
            if (currentKey != keys[level] || indent != expectedIndent) continue;
            if (level == keys.size() - 1)
            {
                string newLine = currentLine.substr(0, indent) + keys[level] + ": " + value;
                size_t commentPos = content.find('#', colonPos);
                if (commentPos != string::npos)
                    newLine += " " + content.substr(commentPos);
                lines[i] = newLine;
                foundAndModified = true;
                break;
            }
            else
            {
                found = true;
                expectedIndent = indent + 2;
                startLine = i + 1;
                break;
            }
        }
        if (!found && level < keys.size() - 1)
            throw runtime_error("Key path not found: " + key);
    }
    if (!foundAndModified)
        throw runtime_error("Target key not found: " + key);
    ofstream fout(filePath);
    if (!fout.is_open())
        throw runtime_error("Cannot write to file: " + filePath);
    for (const auto& l : lines)
        fout << l << endl;
    fout.close();
}