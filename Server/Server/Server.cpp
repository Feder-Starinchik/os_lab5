#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <windows.h>
#include "common.h"

using namespace std;

struct RecordLock {
    CRITICAL_SECTION cs;
    HANDLE hCanRead;   
    HANDLE hCanWrite;  
    int readersCount;
    bool isWriting;

    RecordLock() : readersCount(0), isWriting(false) {
        InitializeCriticalSection(&cs);
        hCanRead = CreateEventW(NULL, TRUE, TRUE, NULL);   
        hCanWrite = CreateEventW(NULL, TRUE, TRUE, NULL);  
    }

    ~RecordLock() {
        DeleteCriticalSection(&cs);
        CloseHandle(hCanRead);
        CloseHandle(hCanWrite);
    }

    void LockRead() {
        while (true) {
            WaitForSingleObject(hCanRead, INFINITE);
            EnterCriticalSection(&cs);
            if (!isWriting) {
                readersCount++;
                ResetEvent(hCanWrite); 
                LeaveCriticalSection(&cs);
                break;
            }
            LeaveCriticalSection(&cs);
        }
    }

    void UnlockRead() {
        EnterCriticalSection(&cs);
        readersCount--;
        if (readersCount == 0) {
            SetEvent(hCanWrite); 
        }
        LeaveCriticalSection(&cs);
    }

    void LockWrite() {
        while (true) {
            WaitForSingleObject(hCanWrite, INFINITE);
            EnterCriticalSection(&cs);
            if (!isWriting && readersCount == 0) {
                isWriting = true;
                ResetEvent(hCanRead);  
                ResetEvent(hCanWrite); 
                LeaveCriticalSection(&cs);
                break;
            }
            LeaveCriticalSection(&cs);
        }
    }

    void UnlockWrite() {
        EnterCriticalSection(&cs);
        isWriting = false;
        SetEvent(hCanRead);  
        SetEvent(hCanWrite); 
        LeaveCriticalSection(&cs);
    }
};
string g_filename;
vector<int> g_recordIds;         
vector<RecordLock*> g_locks;    
CRITICAL_SECTION g_fileCs;       
CRITICAL_SECTION g_consoleCs;   

void logMessage(const string& text) {
    EnterCriticalSection(&g_consoleCs);
    cout << text << endl;
    LeaveCriticalSection(&g_consoleCs);
}

int findRecordIndex(int id) {
    for (size_t i = 0; i < g_recordIds.size(); ++i) {
        if (g_recordIds[i] == id) return static_cast<int>(i);
    }
    return -1;
}

void printFile(const string& filename) {
    ifstream in(filename, ios::binary);
    if (!in) {
        cerr << "Ошибка открытия файла!" << endl;
        return;
    }
    cout << "\n--- Содержимое файла (" << filename << ") ---" << endl;
    employee emp;
    while (in.read(reinterpret_cast<char*>(&emp), sizeof(employee))) {
        cout << "ID: " << emp.num
            << " | Имя: " << emp.name
            << " | Часы: " << emp.hours << endl;
    }
    cout << "--------------------------------------\n" << endl;
    in.close();
}

DWORD WINAPI ClientHandlerThread(LPVOID lpParam) {
    HANDLE hPipe = (HANDLE)lpParam;

    if (!ConnectNamedPipe(hPipe, NULL)) {
        if (GetLastError() != ERROR_PIPE_CONNECTED) {
            CloseHandle(hPipe);
            return 1;
        }
    }

    DWORD threadId = GetCurrentThreadId();
    logMessage("[Поток " + to_string(threadId) + "] Клиент подключился.");

    Message msg;
    DWORD bytesRead, bytesWritten;
    int lockedIndex = -1;
    bool isWriteLocked = false;

    while (true) {
        if (!ReadFile(hPipe, &msg, sizeof(Message), &bytesRead, NULL) || bytesRead == 0) {
            break; 
        }

        if (msg.type == REQ_EXIT) {
            logMessage("[Поток " + to_string(threadId) + "] Клиент завершил работу.");
            break;
        }

        switch (msg.type) {
        case REQ_READ: {
            int idx = findRecordIndex(msg.key);
            if (idx == -1) {
                msg.found = false;
                WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
                break;
            }

            logMessage("[Поток " + to_string(threadId) + "] Запрос на ЧТЕНИЕ ID = " + to_string(msg.key) + " (ожидание блокировки...)");
            g_locks[idx]->LockRead();
            lockedIndex = idx;
            isWriteLocked = false;
            logMessage("[Поток " + to_string(threadId) + "] Доступ на ЧТЕНИЕ ID = " + to_string(msg.key) + " ПОЛУЧЕН.");

            EnterCriticalSection(&g_fileCs);
            ifstream in(g_filename, ios::binary);
            in.seekg(idx * sizeof(employee), ios::beg);
            in.read(reinterpret_cast<char*>(&msg.emp), sizeof(employee));
            in.close();
            LeaveCriticalSection(&g_fileCs);

            msg.found = true;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            break;
        }

        case REQ_WRITE_LOCK: {
            int idx = findRecordIndex(msg.key);
            if (idx == -1) {
                msg.found = false;
                WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
                break;
            }

            logMessage("[Поток " + to_string(threadId) + "] Запрос на МОДИФИКАЦИЮ ID = " + to_string(msg.key) + " (ожидание блокировки...)");
            g_locks[idx]->LockWrite();
            lockedIndex = idx;
            isWriteLocked = true;
            logMessage("[Поток " + to_string(threadId) + "] Монопольный доступ на ЗАПИСЬ ID = " + to_string(msg.key) + " ПОЛУЧЕН.");

            EnterCriticalSection(&g_fileCs);
            ifstream in(g_filename, ios::binary);
            in.seekg(idx * sizeof(employee), ios::beg);
            in.read(reinterpret_cast<char*>(&msg.emp), sizeof(employee));
            in.close();
            LeaveCriticalSection(&g_fileCs);

            msg.found = true;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            break;
        }

        case REQ_WRITE_SAVE: {
            if (lockedIndex != -1 && isWriteLocked) {
                EnterCriticalSection(&g_fileCs);
                fstream file(g_filename, ios::in | ios::out | ios::binary);
                file.seekp(lockedIndex * sizeof(employee), ios::beg);
                file.write(reinterpret_cast<char*>(&msg.emp), sizeof(employee));
                file.close();
                LeaveCriticalSection(&g_fileCs);

                logMessage("[Поток " + to_string(threadId) + "] Запись ID = " + to_string(msg.emp.num) + " перезаписана в файл.");
            }
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            break;
        }

        case REQ_UNLOCK: {
            if (lockedIndex != -1) {
                int unlockedId = g_recordIds[lockedIndex];
                if (isWriteLocked) {
                    g_locks[lockedIndex]->UnlockWrite();
                    logMessage("[Поток " + to_string(threadId) + "] Снята блокировка ЗАПИСИ с ID = " + to_string(unlockedId));
                }
                else {
                    g_locks[lockedIndex]->UnlockRead();
                    logMessage("[Поток " + to_string(threadId) + "] Снята блокировка ЧТЕНИЯ с ID = " + to_string(unlockedId));
                }
                lockedIndex = -1;
            }
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            break;
        }
        }
    }

    if (lockedIndex != -1) {
        if (isWriteLocked) g_locks[lockedIndex]->UnlockWrite();
        else g_locks[lockedIndex]->UnlockRead();
    }

    FlushFileBuffers(hPipe);
    DisconnectNamedPipe(hPipe);
    CloseHandle(hPipe);
    return 0;
}

int main() {
    setlocale(LC_ALL, "Russian");
    InitializeCriticalSection(&g_fileCs);
    InitializeCriticalSection(&g_consoleCs);

    cout << "Введите имя бинарного файла (например, data.bin): ";
    cin >> g_filename;

    int recordCount;
    cout << "Введите количество записей (сотрудников): ";
    cin >> recordCount;

    ofstream out(g_filename, ios::binary);
    if (!out) {
        cerr << "Ошибка создания файла!" << endl;
        return 1;
    }

    for (int i = 0; i < recordCount; ++i) {
        employee emp;
        cout << "\nСотрудник #" << i + 1 << endl;
        cout << "ID (целое число): ";
        cin >> emp.num;
        cout << "Имя (до 9 символов): ";
        cin >> emp.name;
        cout << "Количество часов: ";
        cin >> emp.hours;

        out.write(reinterpret_cast<char*>(&emp), sizeof(employee));
        g_recordIds.push_back(emp.num);
        g_locks.push_back(new RecordLock());
    }
    out.close();

    printFile(g_filename);

    int clientCount;
    cout << "Введите количество процессов-клиентов: ";
    cin >> clientCount;

    vector<HANDLE> hThreads;
    vector<PROCESS_INFORMATION> clientProcesses;

    for (int i = 0; i < clientCount; ++i) {
        HANDLE hPipe = CreateNamedPipeW(
            PIPE_NAME,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT,
            clientCount, 
            sizeof(Message),
            sizeof(Message),
            0,
            NULL
        );
        if (hPipe == INVALID_HANDLE_VALUE) {
            cerr << "Ошибка создания канала #" << i + 1 << ". Код: " << GetLastError() << endl;
            continue;
        }
        HANDLE hThread = CreateThread(NULL, 0, ClientHandlerThread, (LPVOID)hPipe, 0, NULL);
        if (hThread != NULL) {
            hThreads.push_back(hThread);
        }
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        ZeroMemory(&pi, sizeof(pi));

        wchar_t cmdLine[] = L"Client.exe";
        if (CreateProcessW(NULL, cmdLine, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, NULL, &si, &pi)) {
            clientProcesses.push_back(pi);
        }
        else {
            cerr << "Ошибка запуска Client.exe! Код: " << GetLastError() << endl;
        }
    }

    if (!hThreads.empty()) {
        WaitForMultipleObjects(static_cast<DWORD>(hThreads.size()), hThreads.data(), TRUE, INFINITE);
    }
    for (HANDLE h : hThreads) CloseHandle(h);
    for (auto& pi : clientProcesses) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }

    printFile(g_filename);

    for (RecordLock* lock : g_locks) delete lock;
    DeleteCriticalSection(&g_fileCs);
    DeleteCriticalSection(&g_consoleCs);
    cout << "Введите любой символ и нажмите Enter для завершения работы сервера: ";
    string exitCmd;
    cin >> exitCmd;

    return 0;
}
