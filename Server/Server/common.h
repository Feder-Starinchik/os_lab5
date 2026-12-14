#pragma once
#include <windows.h>

const wchar_t* PIPE_NAME = L"\\\\.\\pipe\\EmployeeMultiNamedPipe";

struct employee {
    int num;        // идентификационный номер сотрудника
    char name[10];  // имя сотрудника
    double hours;   // количество отработанных часов
};

enum RequestType {
    REQ_READ = 1,       // Запрос на чтение записи (установка read-lock)
    REQ_WRITE_LOCK = 2, // Запрос на модификацию (установка write-lock)
    REQ_WRITE_SAVE = 3, // Отправка измененной записи на сервер
    REQ_UNLOCK = 4,     // Завершение доступа к записи (снятие блокировки)
    REQ_EXIT = 5        // Завершение работы клиента
};

struct Message {
    RequestType type;
    int key;          // ID сотрудника
    employee emp;     // Данные сотрудника
    bool found;       // Найдена ли запись
};