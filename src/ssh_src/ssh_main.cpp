#include "../../include/ssh_include/operator.h"
#include "../../include/ssh_include/config.h"
#include "../../include/ssh_include/ssh_main.h"
#include"../../include/VASPMATE_include/tools.h"
#include <memory>
#include <cstring> // strcmp

using namespace std;

int ssh_main(int argc, char* argv[])
{
    string config_file;

    VASPMATE_SSH::SSH_Config config;
    //config_file
    int p_config;
    int check_config = check_para(argc, argv, "--ssh", 1 , &p_config);

    //operate
    int p_vec;
    vector<const char*> par_vec = {"-pwd", "-ls", "-rm", "-mv", "-md", "-mkdir", "-rd", "-cm", "-chmod", "-ucp", "-ucpd", "-bcp", "-bcpd", "-cmd", "-cmd_local", "-help", "-h"};
    int check_vec = check_mulpara(argc, argv, par_vec, 0 , &p_vec);

    if(check_config == 1 || (p_config == (p_vec - 1)))
    {
        config_file = string(argv[p_config + 1]);
        if (config_file.empty() || config_file[0] == '-')
        {
            cout << "No config file specified after '--ssh'; using default 'VASPMATE_ssh.yaml'." << endl;
            config_file = "VASPMATE_ssh.yaml";
        }
    }
    else
    {
        config_file = "VASPMATE_ssh.yaml";
        cout << "No config file specified; using default '" 
            << config_file << "'." << endl;
    }
    
    if (!VM_fileexist(config_file.c_str()))
    {
        cout << "No SSH config! A blank file will be generated!" << endl;
        ofstream out_file(config_file);
        if (!out_file)
        {
            cerr << "Error: Failed to create config file!" << endl;
            return 1;
        }
        out_file << R"(#ssh
connection:
  host: your_host
  port: 22
  username: 'your_user'
  password: 'your_password'
  timeout: 30
directories:
  local: ''
  remote: ''
authentication:
  key_path: ''
  passphrase: ''
advanced:
  compression: true
  log_level: warning
#login_script:
#  rules:
#  - expect: ''
#    send: ''
#  - expect: ''
#    send: ''
#  script: '')";
        out_file.close();
        cout << "SSH config file generated: " << config_file << endl;
        return 0;
    }

    if (!config.load_from_yaml(config_file.c_str()))
    {
        cerr << "Failed to load SSH config! A blank file will be generated!" << endl;
        return 1;
    }
    auto session = make_shared<VASPMATE_SSH::SSH_Session>();
    try {
        session->connect(config);
        session->set_remote_path(config.remotepath());
    } catch (const exception& e) {
        cerr << "SSH Error: " << e.what() << endl;
        return 1;
    }

    VASPMATE_SSH::SSH_operator ops(session);
    if(check_vec == 2)
    {
        cout << "Starting interactive session..." << endl;
        ops.run_interactive_session();
        cout << "Interactive session ended." << endl;
    }
    else if(check_vec == 1 && !strcmp("-bcp", argv[p_vec]))
    {
        if (p_vec == argc - 3)
            ops.download_file(argv[p_vec + 1], argv[p_vec + 2]);
        else if (p_vec == argc - 2)
            ops.download_file(argv[p_vec + 1], argv[p_vec + 1]);
        else
        {
            cerr << "SSH Error: Please enter the name of the file to download!" << endl;
            return 1;
        }
    }
    else if(check_vec == 1 && !strcmp("-bcpd", argv[p_vec]))
    {
        if (p_vec == argc - 3)
            ops.download_directory(argv[p_vec + 1], argv[p_vec + 2]);
        else if (p_vec == argc - 2)
            ops.download_directory(argv[p_vec + 1], argv[p_vec + 1]);
        else
        {
            cerr << "SSH Error: Please enter the name of the directory to download!" << endl;
            return 1;
        }
    }
    else if(check_vec == 1 && !strcmp("-ucp", argv[p_vec]))
    {
        if (p_vec == argc - 3)
            ops.upload_file(argv[p_vec + 1], argv[p_vec + 2]);
        else if (p_vec == argc - 2)
            ops.upload_file(argv[p_vec + 1], argv[p_vec + 1]);
        else
        {
            cerr << "SSH Error: Please enter the name of the file to upload!" << endl;
            return 1;
        }        
    }
    else if(check_vec == 1 && !strcmp("-ucpd", argv[p_vec]))
    {
        if (p_vec == argc - 3)
            ops.upload_directory(argv[p_vec + 1], argv[p_vec + 2]);
        else if (p_vec == argc - 2)
            ops.upload_directory(argv[p_vec + 1], argv[p_vec + 1]);
        else
        {
            cerr << "SSH Error: Please enter the name of the directory to upload!" << endl;
            return 1;
        }        
    }
    else if(check_vec == 1 && !strcmp("-cmd_local", argv[p_vec]))
    {
        if (p_vec == argc - 3)
            ops.process_remote_data(argv[p_vec + 1], argv[p_vec + 2]);
        else
        {
            cerr << "SSH Error: Please enter the name of the directory to upload!" << endl;
            return 1;
        }
    }
    else if(check_vec == 1 && !strcmp("-pwd", argv[p_vec]))
    {
        string output = ops.execute_command("pwd", true);
    }
    else if(check_vec == 1 && !strcmp("-ls", argv[p_vec]))
    {
        string output = ops.execute_command("ls", true);
    }
    else if(check_vec == 1 && !strcmp("-rm", argv[p_vec]))
    {
        if (p_vec == argc - 1)
        {
            cerr << "SSH Error: Please enter the name of the file to remove!" << endl;
            return 1;
        }
        string command = "rm " + string(argv[p_vec + 1]);
        string output = ops.execute_command(command, true);
    }
    else if(check_vec == 1 && !strcmp("-mv", argv[p_vec]))
    {
        if ((p_vec == argc - 1) || (p_vec == argc - 2))
        {
            cerr << "SSH Error: Please enter the filenames before and after mv!" << endl;
            return 1;
        }
        string command = "mv " + string(argv[p_vec + 1]) + " " + string(argv[p_vec + 2]);
        string output = ops.execute_command(command, true);
    }
    else if(check_vec == 1 && (!strcmp("-md", argv[p_vec]) || !strcmp("-mkdir", argv[p_vec])))
    {
        if (p_vec == argc - 1)
        {
            cerr << "SSH Error: Please enter the name of the directory to make!" << endl;
            return 1;
        }
        string command = "mkdir " + string(argv[p_vec + 1]);
        string output = ops.execute_command(command, true);
    }
    else if(check_vec == 1 && !strcmp("-rd", argv[p_vec]))
    {
        if (p_vec == argc - 1)
        {
            cerr << "SSH Error: Please enter the name of the directory to remove!" << endl;
            return 1;
        }
        string command = "rm -r " + string(argv[p_vec + 1]);
        string output = ops.execute_command(command, true);
    }
    else if(check_vec == 1 && (!strcmp("-cm", argv[p_vec]) || !strcmp("-chmod", argv[p_vec])))
    {
        if ((p_vec == argc - 1) || (p_vec == argc - 2))
        {
            cerr << "SSH Error: Please enter the permission (e.g. +x) and filename!" << endl;
            return 1;
        }
        string command = "chmod " + string(argv[p_vec + 1]) + " " + string(argv[p_vec + 2]);
        string output = ops.execute_command(command, true);
    }
    else if(check_vec == 1 && !strcmp("-cmd", argv[p_vec]))
    {
        if (p_vec == argc - 1)
        {
            cerr << "SSH Error: Please enter the command to execute!" << endl;
            return 1;
        }
        string command;
        for (int i = p_vec + 1; i < argc; i++)
            command += string(argv[i]) + " ";
        string output = ops.execute_command(command, true);
    }
    else if(check_vec == 1 && (!strcmp("-h", argv[p_vec]))|| !strcmp("-help", argv[p_vec]))
    {
		printf("************************************************************************************************************************\n");
		printf("***                                            VASPMATE Secure Shell (SSH) Module                                    ***\n");
		printf("***         Secure remote access, file transfer, and command execution via YAML-configured SSH connections           ***\n");
		printf("************************************************************************************************************************\n");
		printf("***------------------------------------------------------Syntax------------------------------------------------------***\n");
		printf("***                              VASPMATE --ssh [config_file] <-option> [arguments...]                               ***\n");
		printf("************************************************************************************************************************\n");
		printf("***-----------------------------------------------Connection & Terminal----------------------------------------------***\n");
		printf("*** (no option)         # Start interactive SSH terminal  |*| -pwd                      # Print remote CWD           ***\n");
		printf("*** -ls                 # List remote directory contents  |*| -cmd \"command\"            # Run remote command         ***\n");
		printf("************************************************************************************************************************\n");
		printf("***----------------------------------------------File Transfer (SFTP)------------------------------------------------***\n");
		printf("*** -bcp [file] [path]  # Download single file            |*| -ucp [file] [path]        # Upload single file         ***\n");
		printf("*** -bcpd [dir] [path]  # Download entire directory       |*| -ucpd [dir] [path]        # Upload entire dir          ***\n");
		printf("************************************************************************************************************************\n");
		printf("***---------------------------------------------Remote File Management-----------------------------------------------***\n");
		printf("*** -rm [file]                 # Remove remote file       |*| -mv [src] [dst]           # Move/Rename file           ***\n");
		printf("*** -cm / -chmod [perm] [path] # Change file permissions  |*| -md / -mkdir [dir]        # Create directory           ***\n");
		printf("*** -rd [dir]                  # Remove remote directory  |*|                                                        ***\n");
		printf("************************************************************************************************************************\n");
		printf("***--------------------------------------------------Configuration---------------------------------------------------***\n");
		printf("*** • Config file: YAML (default: VASPMATE_ssh.yaml)      |*| • Supports password or SSH key auth                    ***\n");
		printf("*** • Auto-generates template if config missing           |*| • Optional login_script for automation                 ***\n");
		printf("************************************************************************************************************************\n");
		printf("***                          For detailed explanation, please refer to Manual Section 3.20.                          ***\n");
		printf("************************************************************************************************************************\n");
    }
    else
    {
		printf("************************************************************************************************************************\n");
		printf("***                                            VASPMATE Secure Shell (SSH) Module                                    ***\n");
		printf("***         Secure remote access, file transfer, and command execution via YAML-configured SSH connections           ***\n");
		printf("************************************************************************************************************************\n");
		printf("***------------------------------------------------------Syntax------------------------------------------------------***\n");
		printf("***                              VASPMATE --ssh [config_file] <-option> [arguments...]                               ***\n");
		printf("************************************************************************************************************************\n");
		printf("***-----------------------------------------------Connection & Terminal----------------------------------------------***\n");
		printf("*** (no option)         # Start interactive SSH terminal  |*| -pwd                      # Print remote CWD           ***\n");
		printf("*** -ls                 # List remote directory contents  |*| -cmd \"command\"            # Run remote command         ***\n");
		printf("************************************************************************************************************************\n");
		printf("***----------------------------------------------File Transfer (SFTP)------------------------------------------------***\n");
		printf("*** -bcp [file] [path]  # Download single file            |*| -ucp [file] [path]        # Upload single file         ***\n");
		printf("*** -bcpd [dir] [path]  # Download entire directory       |*| -ucpd [dir] [path]        # Upload entire dir          ***\n");
		printf("************************************************************************************************************************\n");
		printf("***---------------------------------------------Remote File Management-----------------------------------------------***\n");
		printf("*** -rm [file]                 # Remove remote file       |*| -mv [src] [dst]           # Move/Rename file           ***\n");
		printf("*** -cm / -chmod [perm] [path] # Change file permissions  |*| -md / -mkdir [dir]        # Create directory           ***\n");
		printf("*** -rd [dir]                  # Remove remote directory  |*|                                                        ***\n");
		printf("************************************************************************************************************************\n");
		printf("***--------------------------------------------------Configuration---------------------------------------------------***\n");
		printf("*** • Config file: YAML (default: VASPMATE_ssh.yaml)      |*| • Supports password or SSH key auth                    ***\n");
		printf("*** • Auto-generates template if config missing           |*| • Optional login_script for automation                 ***\n");
		printf("************************************************************************************************************************\n");
		printf("***                          For detailed explanation, please refer to Manual Section 3.20.                          ***\n");
		printf("************************************************************************************************************************\n");
    }
    session->disconnect();
    return 0;
}