#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/shm.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "../../include/common.h"

// Структура для клиента
typedef struct {
    int socket;
    char name[32];
    int active;
    int incognito;
} Client;

// Структура для статистики в разделяемой памяти
typedef struct {
    time_t start_time;
    int total_messages;
    int total_users_served;
} ServerStats;

Client clients[MAX_CLIENTS];
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
int server_socket;
int shmid;
ServerStats *stats = NULL;

// Инициализация разделяемой памяти
void init_shared_memory() {
    shmid = shmget(IPC_PRIVATE, sizeof(ServerStats), IPC_CREAT | 0666);
    if (shmid < 0) {
        perror("shmget");
        return;
    }
    
    stats = (ServerStats*)shmat(shmid, NULL, 0);
    if (stats == (void*)-1) {
        perror("shmat");
        return;
    }
    
    stats->start_time = time(NULL);
    stats->total_messages = 0;
    stats->total_users_served = 0;
}

// Отправить сообщение всем
void broadcast_message(char *message, int sender_socket) {
    pthread_mutex_lock(&clients_mutex);
    for(int i = 0; i < MAX_CLIENTS; i++) {
        if(clients[i].active && clients[i].socket != sender_socket) {
            send(clients[i].socket, message, strlen(message), 0);
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

// Личное сообщение
void send_private_message(char *recipient, char *message, int sender_sock) {
    pthread_mutex_lock(&clients_mutex);
    
    char sender_name[32] = "";
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].socket == sender_sock) {
            strcpy(sender_name, clients[i].name);
            break;
        }
    }
    
    char formatted[BUFFER_SIZE];
    int found = 0;
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && strcmp(clients[i].name, recipient) == 0) {
            snprintf(formatted, sizeof(formatted), "[Лично от %s]: %s\n", sender_name, message);
            send(clients[i].socket, formatted, strlen(formatted), 0);
            found = 1;
            break;
        }
    }
    
    if (found) {
        snprintf(formatted, sizeof(formatted), "[Лично %s]: %s\n", recipient, message);
        send(sender_sock, formatted, strlen(formatted), 0);
    } else {
        send(sender_sock, "Пользователь не найден\n", 23, 0);
    }
    
    pthread_mutex_unlock(&clients_mutex);
}

// Список пользователей
char *get_user_list() {
    pthread_mutex_lock(&clients_mutex);
    
    char *list = malloc(BUFFER_SIZE);
    list[0] = '\0';
    strcat(list, "Активные пользователи:\n");
    
    for(int i = 0; i < MAX_CLIENTS; i++) {
        if(clients[i].active) {
            strcat(list, "  - ");
            strcat(list, clients[i].name);
            if(clients[i].incognito) strcat(list, " (инкогнито)");
            strcat(list, "\n");
        }
    }
    
    pthread_mutex_unlock(&clients_mutex);
    return list;
}

// Обработчик команд бота
void handle_bot_command(char *command, char *response, int size) {
    if (strcmp(command, "/time") == 0) {
        time_t now = time(NULL);
        struct tm *tm_info = localtime(&now);
        strftime(response, size, "Текущее время сервера: %H:%M:%S\n", tm_info);
    }
    else if (strcmp(command, "/ping") == 0) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        snprintf(response, size, "PONG! (время ответа: %ld.%09ld сек)\n", ts.tv_sec, ts.tv_nsec);
    }
    else if (strcmp(command, "/stats") == 0) {
        if (stats) {
            time_t now = time(NULL);
            snprintf(response, size, "=== СТАТИСТИКА ===\nРаботает: %ld сек\nСообщений: %d\nВсего пользователей: %d\n", 
                     now - stats->start_time, stats->total_messages, stats->total_users_served);
        } else {
            snprintf(response, size, "Статистика недоступна\n");
        }
    }
    else {
        snprintf(response, size, "Неизвестная команда. Доступные: /time, /ping, /users, /stats, /msg имя сообщение, /incognito, /exit\n");
    }
}

// Обработчик клиента
void *handle_client(void *arg) {
    int client_sock = *(int*)arg;
    char buffer[BUFFER_SIZE];
    int bytes_read;
    
    send(client_sock, "Введите ваше имя: ", 18, 0);
    bytes_read = recv(client_sock, buffer, BUFFER_SIZE - 1, 0);
    if(bytes_read <= 0) {
        close(client_sock);
        return NULL;
    }
    buffer[bytes_read] = '\0';
    buffer[strcspn(buffer, "\n")] = 0;
    
    char client_name[32];
    strcpy(client_name, buffer);
    
    pthread_mutex_lock(&clients_mutex);
    int client_index = -1;
    for(int i = 0; i < MAX_CLIENTS; i++) {
        if(!clients[i].active) {
            clients[i].socket = client_sock;
            strcpy(clients[i].name, buffer);
            clients[i].active = 1;
            clients[i].incognito = 0;
            client_index = i;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
    
    if (stats) stats->total_users_served++;
    
    printf("[%s] подключился\n", client_name);
    
    char welcome_msg[BUFFER_SIZE];
    snprintf(welcome_msg, sizeof(welcome_msg), "=== %s присоединился к чату ===\n", client_name);
    broadcast_message(welcome_msg, client_sock);
    
    send(client_sock, "Доступные команды: /help, /time, /ping, /users, /stats, /msg имя сообщение, /incognito, /exit\n", 96, 0);
    
    while((bytes_read = recv(client_sock, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes_read] = '\0';
        buffer[strcspn(buffer, "\n")] = 0;
        
        if(strcmp(buffer, "/exit") == 0) {
            break;
        }
        
        if(strcmp(buffer, "/incognito") == 0) {
            pthread_mutex_lock(&clients_mutex);
            clients[client_index].incognito = !clients[client_index].incognito;
            int incognito_mode = clients[client_index].incognito;
            pthread_mutex_unlock(&clients_mutex);
            
            if (incognito_mode) {
                send(client_sock, "Вы в режиме инкогнито.\n", 23, 0);
            } else {
                send(client_sock, "Вы вышли из режима инкогнито.\n", 30, 0);
            }
            continue;
        }
        
        if(strcmp(buffer, "/users") == 0) {
            char *user_list = get_user_list();
            send(client_sock, user_list, strlen(user_list), 0);
            free(user_list);
            continue;
        }
        
        if(strcmp(buffer, "/help") == 0) {
            char help_msg[] = "=== Доступные команды ===\n/time - текущее время\n/ping - проверка связи\n/users - список пользователей\n/stats - статистика сервера\n/msg имя сообщение - личное сообщение\n/incognito - анонимный режим\n/exit - выход\n";
            send(client_sock, help_msg, strlen(help_msg), 0);
            continue;
        }
        
        if(strncmp(buffer, "/msg ", 5) == 0) {
            char *rest = buffer + 5;
            char *space = strchr(rest, ' ');
            if (space) {
                *space = '\0';
                char *recipient = rest;
                char *message = space + 1;
                send_private_message(recipient, message, client_sock);
            } else {
                send(client_sock, "Использование: /msg имя сообщение\n", 33, 0);
            }
            continue;
        }
        
        if(buffer[0] == '/') {
            char bot_response[BUFFER_SIZE];
            handle_bot_command(buffer, bot_response, BUFFER_SIZE);
            send(client_sock, bot_response, strlen(bot_response), 0);
            continue;
        }
        
        if(strlen(buffer) > 0) {
            pthread_mutex_lock(&clients_mutex);
            char display_name[32];
            if (clients[client_index].incognito) {
                snprintf(display_name, sizeof(display_name), "Аноним_%d", client_sock % 100);
            } else {
                strcpy(display_name, client_name);
            }
            pthread_mutex_unlock(&clients_mutex);
            
            if (stats) stats->total_messages++;
            
            char formatted[BUFFER_SIZE];
            snprintf(formatted, sizeof(formatted), "[%s]: %s\n", display_name, buffer);
            
            pthread_mutex_lock(&clients_mutex);
            for(int i = 0; i < MAX_CLIENTS; i++) {
                if(clients[i].active) {
                    send(clients[i].socket, formatted, strlen(formatted), 0);
                }
            }
            pthread_mutex_unlock(&clients_mutex);
            
            printf("%s", formatted);
        }
    }
    
    pthread_mutex_lock(&clients_mutex);
    char leave_msg[BUFFER_SIZE];
    snprintf(leave_msg, sizeof(leave_msg), "=== %s покинул чат ===\n", clients[client_index].name);
    broadcast_message(leave_msg, client_sock);
    clients[client_index].active = 0;
    pthread_mutex_unlock(&clients_mutex);
    
    printf("[%s] отключился\n", client_name);
    close(client_sock);
    return NULL;
}

void handle_signal(int sig) {
    if (sig == SIGUSR1) {
        if (stats) {
            time_t now = time(NULL);
            printf("\n=== СТАТИСТИКА СЕРВЕРА ===\n");
            printf("Время работы: %ld сек\n", now - stats->start_time);
            printf("Всего сообщений: %d\n", stats->total_messages);
            printf("Всего пользователей: %d\n", stats->total_users_served);
            
            FILE *log = fopen("/tmp/server_stats.log", "a");
            if (log) {
                fprintf(log, "%ld | работа: %ld сек | сообщений: %d | пользователей: %d\n", 
                        now, now - stats->start_time, stats->total_messages, stats->total_users_served);
                fclose(log);
            }
        }
        return;
    }
    
    printf("\nОстановка сервера...\n");
    if (stats) shmdt(stats);
    if (shmid >= 0) shmctl(shmid, IPC_RMID, NULL);
    close(server_socket);
    exit(0);
}

int main() {
    signal(SIGINT, handle_signal);
    signal(SIGUSR1, handle_signal);
    
    init_shared_memory();
    
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if(server_socket < 0) {
        perror("socket");
        exit(1);
    }
    
    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    
    if(bind(server_socket, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        exit(1);
    }
    
    if(listen(server_socket, MAX_CLIENTS) < 0) {
        perror("listen");
        exit(1);
    }
    
    printf("=== ЧАТ-СЕРВЕР ===\n");
    printf("Порт: %d\n", PORT);
    printf("PID: %d\n", getpid());
    printf("Для просмотра статистики: kill -USR1 %d\n", getpid());
    printf("Ожидание подключений...\n");
    
    memset(clients, 0, sizeof(clients));
    
    while(1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_sock = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);
        
        if(client_sock < 0) {
            perror("accept");
            continue;
        }
        
        printf("Новое подключение от %s\n", inet_ntoa(client_addr.sin_addr));
        
        pthread_t thread;
        pthread_create(&thread, NULL, handle_client, &client_sock);
        pthread_detach(thread);
    }
    
    close(server_socket);
    return 0;
}
