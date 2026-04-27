#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "../../include/common.h"

int sock;
char name[32];

// Поток для приема сообщений от сервера
void *receive_messages(void *arg) {
    (void)arg;
    char buffer[BUFFER_SIZE];
    int bytes;
    
    while((bytes = recv(sock, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes] = '\0';
        printf("%s", buffer);
        fflush(stdout);
        printf("> ");
        fflush(stdout);
    }
    return NULL;
}

int main() {
    printf("=== ЧАТ-КЛИЕНТ ===\n");
    
    // Подключение к серверу
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if(sock < 0) {
        perror("socket");
        exit(1);
    }
    
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    
    if(connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("connect");
        printf("Убедитесь что сервер запущен!\n");
        exit(1);
    }
    
    // Получаем приглашение ввести имя
    char buffer[BUFFER_SIZE];
    recv(sock, buffer, sizeof(buffer), 0);
    printf("%s", buffer);
    
    fgets(name, sizeof(name), stdin);
    name[strcspn(name, "\n")] = 0;
    send(sock, name, strlen(name), 0);
    
    printf("\n=== Добро пожаловать в чат, %s! ===\n", name);
    printf("Команды: /exit - выход\n\n");
    
    // Запускаем поток для приема сообщений
    pthread_t recv_thread;
    pthread_create(&recv_thread, NULL, receive_messages, NULL);
    pthread_detach(recv_thread);
    
    // Главный поток для отправки сообщений
    while(1) {
        printf("> ");
        fflush(stdout);
        
        fgets(buffer, sizeof(buffer), stdin);
        buffer[strcspn(buffer, "\n")] = 0;
        
        if(strcmp(buffer, "/exit") == 0) {
            send(sock, buffer, strlen(buffer), 0);
            break;
        }
        
        if(strlen(buffer) > 0) {
            send(sock, buffer, strlen(buffer), 0);
        }
    }
    
    close(sock);
    printf("Выход из чата\n");
    return 0;
}
