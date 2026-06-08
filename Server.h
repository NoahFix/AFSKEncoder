//
// Created by NoahFix on 2025/07/08.
//

#ifndef MATHPLOT_SERVER_H
#define MATHPLOT_SERVER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <fcntl.h>

class Server {
private:
    int port = 9991;
    int sock_fd = -1;
    int clientSock = -1;
public:
    explicit Server(int port = 9991) {
        sock_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (sock_fd == -1) {
            perror("socket");
            exit(-1);
        }

        int yes = 1;
        setsockopt(sock_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        sockaddr_in serverAddr = { 0 };
        serverAddr.sin_port = htons(port);
        serverAddr.sin_family = AF_INET;
        inet_pton(AF_INET, "0.0.0.0", &serverAddr.sin_addr);

        if (bind(sock_fd, (sockaddr*)&serverAddr, sizeof(serverAddr)) == -1) {
            perror("bind");
            exit(-1);
        }
        if (listen(sock_fd, 5) == -1) {
            perror("listen");
//        close(sock_fd);
            exit(-1);
        }
    }

    ~Server() {
        closeCurrentConnection();
        close(sock_fd);
    }

    void accept() {
        sockaddr_in clientAddr = { 0 };
        auto _len = sizeof(clientAddr);
        clientSock = ::accept(sock_fd, (sockaddr*)&clientAddr, (socklen_t*)&_len);
        if (clientSock == -1) {
            perror("accept");
            exit(-1);
        }
        int oldSocketFlag = fcntl(clientSock, F_GETFL, 0);
        int newSocketFlag = oldSocketFlag | O_NONBLOCK;
        fcntl(clientSock, F_SETFL,  newSocketFlag);
    }


    void closeCurrentConnection() const {
        close(clientSock);
    }

    size_t write(char *buf, int size) const {
        return ::write(clientSock, buf, size);
    }

    void putchar(char ch) const {
        ::write(clientSock, &ch, sizeof(char));
    }
};


#endif //MATHPLOT_SERVER_H
