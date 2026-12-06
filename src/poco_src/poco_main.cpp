#include "../../include/poco_include/poco_main.h"
#include "../../include/poco_include/MyServerApp.h"

using namespace std;

int poco_main(int argc, char** argv)
{
    MyServerApp app;
    return app.run(argc, argv);
}