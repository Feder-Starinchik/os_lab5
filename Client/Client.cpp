#include <iostream>
#include <string>
#include "common.h"

using namespace std;

int main() {
    setlocale(LC_ALL, "Russian");

    HANDLE hPipe = INVALID_HANDLE_VALUE;

    while (true) {
        hPipe = CreateFileW(
            PIPE_NAME,
            GENERIC_READ | GENERIC_WRITE,
            0,
            NULL,
            OPEN_EXISTING,
            0,
            NULL
        );

        if (hPipe != INVALID_HANDLE_VALUE) {
            break;
        }

        if (GetLastError() != ERROR_PIPE_BUSY) {
            cerr << "Не удалось подключиться к серверу! Код: " << GetLastError() << endl;
            system("pause");
            return 1;
        }

        
        if (!WaitNamedPipeW(PIPE_NAME, 5000)) {
            cerr << "Таймаут ожидания канала." << endl;
            system("pause");
            return 1;
        }
    }

    cout << "Клиент (PID: " << GetCurrentProcessId() << ") подключен к серверу!" << endl;

    Message msg;
    DWORD bytesWritten, bytesRead;
    int choice;

    while (true) {
        cout << "\nВыберите операцию:\n"
            << "1. Модификация записи файла\n"
            << "2. Чтение записи файла\n"
            << "3. Выход из цикла\n"
            << "Ваш выбор: ";
        cin >> choice;

        if (choice == 3) {
            msg.type = REQ_EXIT;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            break;
        }

        if (choice == 1) {
            msg.type = REQ_WRITE_LOCK;
            cout << "Введите ID сотрудника для модификации: ";
            cin >> msg.key;

            cout << "Ожидание доступа к записи на сервере..." << endl;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            ReadFile(hPipe, &msg, sizeof(Message), &bytesRead, NULL);

            if (!msg.found) {
                cout << "Запись с ID = " << msg.key << " не найдена!" << endl;
                continue;
            }

            cout << "Текущие данные -> ID: " << msg.emp.num
                << " | Имя: " << msg.emp.name
                << " | Часы: " << msg.emp.hours << endl;

            cout << "Введите новое имя (до 9 символов): ";
            cin >> msg.emp.name;
            cout << "Введите новое количество часов: ";
            cin >> msg.emp.hours;

            cout << "Введите 's' для отправки измененной записи на сервер: ";
            string cmd;
            cin >> cmd;

            msg.type = REQ_WRITE_SAVE;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            ReadFile(hPipe, &msg, sizeof(Message), &bytesRead, NULL);
            cout << "Запись успешно обновлена на сервере." << endl;

            cout << "Введите 'e' для завершения доступа к записи (снятия блокировки): ";
            cin >> cmd;

            msg.type = REQ_UNLOCK;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            ReadFile(hPipe, &msg, sizeof(Message), &bytesRead, NULL);

        }
        else if (choice == 2) {
           
            msg.type = REQ_READ;
            cout << "Введите ID сотрудника для чтения: ";
            cin >> msg.key;

            cout << "Ожидание доступа к записи на сервере..." << endl;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            ReadFile(hPipe, &msg, sizeof(Message), &bytesRead, NULL);

            if (!msg.found) {
                cout << "Запись с ID = " << msg.key << " не найдена!" << endl;
                continue;
            }

            cout << "Полученная запись -> ID: " << msg.emp.num
                << " | Имя: " << msg.emp.name
                << " | Часы: " << msg.emp.hours << endl;

            cout << "Введите 'e' для завершения доступа к записи (снятия блокировки): ";
            string cmd;
            cin >> cmd;

            msg.type = REQ_UNLOCK;
            WriteFile(hPipe, &msg, sizeof(Message), &bytesWritten, NULL);
            ReadFile(hPipe, &msg, sizeof(Message), &bytesRead, NULL);

        }
        else {
            cout << "Неверный ввод. Попробуйте снова." << endl;
        }
    }

    CloseHandle(hPipe);
    return 0;
}