#include <iostream>
#include <sstream>
#include <thread>
#include <mutex>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include "database.h"
#include "insert.h"
#include "select.h"
#include "delete.h"

using namespace std;

int main() {
    Database database;
    mutex threadLock;
    loadConfig(database, "schema.json");
    createFilesAndFolders(database);
    cout << "Сервер запускается..." << '\n';
    int mainSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (mainSocket == -1) {
        cout << "НЕУДАЧА! Ошибка создания сокета" << '\n';
        return 1;
    }
    sockaddr_in serverConfig;
    serverConfig.sin_family = AF_INET;
    serverConfig.sin_addr.s_addr = INADDR_ANY;
    serverConfig.sin_port = htons(7432);
    if (bind(mainSocket, (struct sockaddr*)&serverConfig, sizeof(serverConfig)) < 0) {
        cout << "НЕУДАЧА! Ошибка привязки сокета" << '\n';
        close(mainSocket);
        return 1;
    }
    if (listen(mainSocket, 10) < 0) {
        cout << "НЕУДАЧА! Ошибка прослушивания" << '\n';
        close(mainSocket);
        return 1;
    }
    cout << "Ожидание клиентских подключений..." << '\n';
    while (true) {
        sockaddr_in clientConfig;
        socklen_t clientConfigSize = sizeof(clientConfig);
        int clientSocket = accept(mainSocket, (struct sockaddr*)&clientConfig, &clientConfigSize);
        if (clientSocket < 0) {
            cout << "НЕУДАЧА! Не удалось принять подключение" << '\n';
            break;
        }
        cout << "Новое соединение установлено" << '\n';
        thread([clientSocket, &database, &threadLock]() {
            string welcomeMessage = "Подключение к серверу успешно!\nВведите SQL команды (INSERT, SELECT, DELETE) или 'выход' для выхода.\n";
            send(clientSocket, welcomeMessage.c_str(), welcomeMessage.length(), 0);
            char inputBuffer[512] = {0};
            while (true) {
                memset(inputBuffer, 0, sizeof(inputBuffer));
                int bytesRead = read(clientSocket, inputBuffer, 1024);
                if (bytesRead <= 0) {
                    cout << "Клиент отключился" << '\n';
                    close(clientSocket);
                    break;
                }      
                string clientCommand(inputBuffer, bytesRead);
                clientCommand = clientCommand.substr(0, clientCommand.find_last_not_of("\n\r") + 1);               
                string serverResponse;
                {
                    lock_guard<mutex> lockGuard(threadLock);               
                    stringstream commandStream(clientCommand);
                    string firstWord;
                    commandStream >> firstWord;
                    if (firstWord == "выход") {
                        serverResponse = "Сессия завершается...\n";
                        send(clientSocket, serverResponse.c_str(), serverResponse.length(), 0);
                        close(clientSocket);
                        break;
                    } else if (clientCommand.find("INSERT") == 0) {
                        processInsert(clientCommand, database);
                        serverResponse = "Команда INSERT выполнена\n";
                    } else if (clientCommand.find("SELECT") == 0) {
                        stringstream outputStream;
                        streambuf* oldBuffer = cout.rdbuf();
                        cout.rdbuf(outputStream.rdbuf());   
                        processSelect(clientCommand, database);
                        cout.rdbuf(oldBuffer);
                        serverResponse = outputStream.str();
                    } else if (clientCommand.find("DELETE") == 0) {
                        processDelete(clientCommand, database);
                        serverResponse = "Команда DELETE выполнена\n";
                    } else {
                        serverResponse = "НЕУДАЧА! Неизвестная команда\n";
                    }
                } 
                send(clientSocket, serverResponse.c_str(), serverResponse.length(), 0);
            }
        }).detach();
    }
    close(mainSocket);
    return 0;
}