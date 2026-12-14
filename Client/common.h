#pragma once
#include <windows.h>

const wchar_t* PIPE_NAME = L"\\\\.\\pipe\\EmployeeMultiNamedPipe";

struct employee {
    int num;        
    char name[10];  
    double hours;   
};

enum RequestType {
    REQ_READ = 1,       
    REQ_WRITE_LOCK = 2, 
    REQ_WRITE_SAVE = 3, 
    REQ_UNLOCK = 4,     
    REQ_EXIT = 5       
};

struct Message {
    RequestType type;
    int key;         
    employee emp;     
    bool found;       
};