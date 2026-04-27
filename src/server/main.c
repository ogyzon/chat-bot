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

typedef struct {
    int socket;
    char name[32];
    int active;
    int incognito;

    char ip[64];
    int port;
    char join_time[64];
    int message_count;
} Client;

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

void get_time_short(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    strftime(buffer, size, "%H:%M:%S", tm_info);
}

void get_current_time_string(char *buffer, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    strftime(buffer, size, "%d.%m.%Y %H:%M:%S", tm_info);
}

void init_shared_memory() {
    shmid = shmget(IPC_PRIVATE, sizeof(ServerStats), IPC_CREAT | 0666);

    if (shmid < 0) {
        perror("shmget");
        return;
    }

    stats = (ServerStats*)shmat(shmid, NULL, 0);

    if (stats == (void*)-1) {
        perror("shmat");
        stats = NULL;
        return;
    }

    stats->start_time = time(NULL);
    stats->total_messages = 0;
    stats->total_users_served = 0;
}

void broadcast_message_to_all(const char *message) {
    pthread_mutex_lock(&clients_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            send(clients[i].socket, message, strlen(message), 0);
        }
    }

    pthread_mutex_unlock(&clients_mutex);
}

void broadcast_message_except_sender(const char *message, int sender_socket) {
    pthread_mutex_lock(&clients_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].socket != sender_socket) {
            send(clients[i].socket, message, strlen(message), 0);
        }
    }

    pthread_mutex_unlock(&clients_mutex);
}

void broadcast_users_update() {
    char message[BUFFER_SIZE];

    strcpy(message, "@@USERS@@");

    pthread_mutex_lock(&clients_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            strcat(message, clients[i].name);

            if (clients[i].incognito) {
                strcat(message, " (инкогнито)");
            }

            strcat(message, "|");
        }
    }

    strcat(message, "\n");

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            send(clients[i].socket, message, strlen(message), 0);
        }
    }

    pthread_mutex_unlock(&clients_mutex);
}

void send_private_message(char *recipient, char *message, int sender_sock) {
    pthread_mutex_lock(&clients_mutex);

    char sender_name[32] = "";

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && clients[i].socket == sender_sock) {
            strncpy(sender_name, clients[i].name, sizeof(sender_name) - 1);
            sender_name[sizeof(sender_name) - 1] = '\0';
            break;
        }
    }

    char time_str[16];
    get_time_short(time_str, sizeof(time_str));

    char formatted[BUFFER_SIZE];
    int found = 0;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active && strcmp(clients[i].name, recipient) == 0) {
            snprintf(
                formatted,
                sizeof(formatted),
                "[%s] ЛС от %s: %.800s\n",
                time_str,
                sender_name,
                message
            );

            send(clients[i].socket, formatted, strlen(formatted), 0);
            found = 1;
            break;
        }
    }

    if (found) {
        snprintf(
            formatted,
            sizeof(formatted),
            "[%s] ЛС для %s: %.800s\n",
            time_str,
            recipient,
            message
        );

        send(sender_sock, formatted, strlen(formatted), 0);
    } else {
        send(sender_sock, "Пользователь не найден\n", strlen("Пользователь не найден\n"), 0);
    }

    pthread_mutex_unlock(&clients_mutex);
}

char *get_user_list() {
    pthread_mutex_lock(&clients_mutex);

    char *list = malloc(BUFFER_SIZE);

    if (list == NULL) {
        pthread_mutex_unlock(&clients_mutex);
        return NULL;
    }

    list[0] = '\0';
    strcat(list, "Активные пользователи:\n");

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            strcat(list, "  - ");
            strcat(list, clients[i].name);

            if (clients[i].incognito) {
                strcat(list, " (инкогнито)");
            }

            strcat(list, "\n");
        }
    }

    pthread_mutex_unlock(&clients_mutex);
    return list;
}

void make_user_info(int index, char *info, size_t size) {
    snprintf(
        info,
        size,
        "=== Информация о пользователе ===\n"
        "Имя: %s\n"
        "IP: %s\n"
        "Порт: %d\n"
        "Время входа: %s\n"
        "Сообщений отправлено: %d\n"
        "Режим инкогнито: %s\n",
        clients[index].name,
        clients[index].ip,
        clients[index].port,
        clients[index].join_time,
        clients[index].message_count,
        clients[index].incognito ? "включен" : "выключен"
    );
}

void handle_bot_command(char *command, char *response, int size) {
    if (strcmp(command, "/time") == 0) {
        time_t now = time(NULL);
        struct tm *tm_info = localtime(&now);

        strftime(response, size, "Текущее время сервера: %H:%M:%S\n", tm_info);
    }
    else if (strcmp(command, "/ping") == 0) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);

        snprintf(
            response,
            size,
            "PONG! (время ответа: %ld.%09ld сек)\n",
            ts.tv_sec,
            ts.tv_nsec
        );
    }
    else if (strcmp(command, "/stats") == 0) {
        if (stats) {
            time_t now = time(NULL);

            snprintf(
                response,
                size,
                "=== СТАТИСТИКА ===\n"
                "Работает: %ld сек\n"
                "Сообщений: %d\n"
                "Всего пользователей: %d\n",
                now - stats->start_time,
                stats->total_messages,
                stats->total_users_served
            );
        } else {
            snprintf(response, size, "Статистика недоступна\n");
        }
    }
    else {
        snprintf(
            response,
            size,
            "Неизвестная команда. Доступные: "
            "/help, /time, /ping, /users, /info, /info имя, "
            "/stats, /msg имя сообщение, /incognito, /exit\n"
        );
    }
}

void *handle_client(void *arg) {
    int client_sock = *(int*)arg;
    free(arg);

    char buffer[BUFFER_SIZE];
    int bytes_read;
    char time_str[16];

    send(client_sock, "Введите ваше имя: ", strlen("Введите ваше имя: "), 0);

    bytes_read = recv(client_sock, buffer, BUFFER_SIZE - 1, 0);

    if (bytes_read <= 0) {
        close(client_sock);
        return NULL;
    }

    buffer[bytes_read] = '\0';
    buffer[strcspn(buffer, "\n")] = 0;

    char client_name[32];

    strncpy(client_name, buffer, sizeof(client_name) - 1);
    client_name[sizeof(client_name) - 1] = '\0';

    pthread_mutex_lock(&clients_mutex);

    int client_index = -1;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!clients[i].active) {
            clients[i].socket = client_sock;

            strncpy(clients[i].name, client_name, sizeof(clients[i].name) - 1);
            clients[i].name[sizeof(clients[i].name) - 1] = '\0';

            clients[i].active = 1;
            clients[i].incognito = 0;
            clients[i].message_count = 0;

            struct sockaddr_in addr;
            socklen_t addr_len = sizeof(addr);

            if (getpeername(client_sock, (struct sockaddr*)&addr, &addr_len) == 0) {
                inet_ntop(AF_INET, &addr.sin_addr, clients[i].ip, sizeof(clients[i].ip));
                clients[i].port = ntohs(addr.sin_port);
            } else {
                strcpy(clients[i].ip, "unknown");
                clients[i].port = 0;
            }

            get_current_time_string(clients[i].join_time, sizeof(clients[i].join_time));

            client_index = i;
            break;
        }
    }

    pthread_mutex_unlock(&clients_mutex);

    if (client_index == -1) {
        send(
            client_sock,
            "Сервер заполнен. Попробуйте позже.\n",
            strlen("Сервер заполнен. Попробуйте позже.\n"),
            0
        );

        close(client_sock);
        return NULL;
    }

    if (stats) {
        stats->total_users_served++;
    }

    printf("[%s] подключился\n", client_name);

    get_time_short(time_str, sizeof(time_str));

    char welcome_msg[BUFFER_SIZE];

    snprintf(
        welcome_msg,
        sizeof(welcome_msg),
        "[%s] %s вошёл в чат\n",
        time_str,
        client_name
    );

    broadcast_message_except_sender(welcome_msg, client_sock);
    send(client_sock, welcome_msg, strlen(welcome_msg), 0);

    broadcast_users_update();

    send(
        client_sock,
        "Доступные команды: /help, /time, /ping, /users, /info, /info имя, /stats, /msg имя сообщение, /incognito, /exit\n",
        strlen("Доступные команды: /help, /time, /ping, /users, /info, /info имя, /stats, /msg имя сообщение, /incognito, /exit\n"),
        0
    );

    while ((bytes_read = recv(client_sock, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes_read] = '\0';
        buffer[strcspn(buffer, "\n")] = 0;

        if (strcmp(buffer, "/exit") == 0) {
            break;
        }

        if (strcmp(buffer, "/incognito") == 0) {
            pthread_mutex_lock(&clients_mutex);

            clients[client_index].incognito = !clients[client_index].incognito;
            int incognito_mode = clients[client_index].incognito;

            pthread_mutex_unlock(&clients_mutex);

            if (incognito_mode) {
                send(client_sock, "Вы в режиме инкогнито.\n", strlen("Вы в режиме инкогнито.\n"), 0);
            } else {
                send(client_sock, "Вы вышли из режима инкогнито.\n", strlen("Вы вышли из режима инкогнито.\n"), 0);
            }

            broadcast_users_update();
            continue;
        }

        if (strcmp(buffer, "/users") == 0) {
            char *user_list = get_user_list();

            if (user_list != NULL) {
                send(client_sock, user_list, strlen(user_list), 0);
                free(user_list);
            } else {
                send(
                    client_sock,
                    "Ошибка получения списка пользователей\n",
                    strlen("Ошибка получения списка пользователей\n"),
                    0
                );
            }

            continue;
        }

        if (strcmp(buffer, "/info") == 0 || strncmp(buffer, "/info ", 6) == 0) {
            char info[BUFFER_SIZE];
            int target_index = client_index;

            if (strncmp(buffer, "/info ", 6) == 0) {
                char *target_name = buffer + 6;

                while (*target_name == ' ') {
                    target_name++;
                }

                if (strlen(target_name) == 0) {
                    send(
                        client_sock,
                        "Использование: /info или /info имя\n",
                        strlen("Использование: /info или /info имя\n"),
                        0
                    );

                    continue;
                }

                pthread_mutex_lock(&clients_mutex);

                target_index = -1;

                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (clients[i].active && strcmp(clients[i].name, target_name) == 0) {
                        target_index = i;
                        break;
                    }
                }

                if (target_index == -1) {
                    pthread_mutex_unlock(&clients_mutex);

                    snprintf(
                        info,
                        sizeof(info),
                        "Пользователь \"%s\" не найден.\n",
                        target_name
                    );

                    send(client_sock, info, strlen(info), 0);
                    continue;
                }

                make_user_info(target_index, info, sizeof(info));

                pthread_mutex_unlock(&clients_mutex);

                send(client_sock, info, strlen(info), 0);
                continue;
            }

            pthread_mutex_lock(&clients_mutex);

            make_user_info(target_index, info, sizeof(info));

            pthread_mutex_unlock(&clients_mutex);

            send(client_sock, info, strlen(info), 0);
            continue;
        }

        if (strcmp(buffer, "/help") == 0) {
            char help_msg[] =
                "=== Доступные команды ===\n"
                "/time - текущее время сервера\n"
                "/ping - проверка связи\n"
                "/users - список пользователей\n"
                "/info - информация о вашем подключении\n"
                "/info имя - информация о другом пользователе\n"
                "/stats - статистика сервера\n"
                "/msg имя сообщение - личное сообщение\n"
                "/incognito - анонимный режим\n"
                "/exit - выход\n";

            send(client_sock, help_msg, strlen(help_msg), 0);
            continue;
        }

        if (strncmp(buffer, "/msg ", 5) == 0) {
            char *rest = buffer + 5;
            char *space = strchr(rest, ' ');

            if (space) {
                *space = '\0';

                char *recipient = rest;
                char *message = space + 1;

                send_private_message(recipient, message, client_sock);
            } else {
                send(
                    client_sock,
                    "Использование: /msg имя сообщение\n",
                    strlen("Использование: /msg имя сообщение\n"),
                    0
                );
            }

            continue;
        }

        if (buffer[0] == '/') {
            char bot_response[BUFFER_SIZE];

            handle_bot_command(buffer, bot_response, BUFFER_SIZE);
            send(client_sock, bot_response, strlen(bot_response), 0);

            continue;
        }

        if (strlen(buffer) > 0) {
            pthread_mutex_lock(&clients_mutex);

            char display_name[32];

            if (clients[client_index].incognito) {
                snprintf(display_name, sizeof(display_name), "Аноним_%d", client_sock % 100);
            } else {
                strncpy(display_name, client_name, sizeof(display_name) - 1);
                display_name[sizeof(display_name) - 1] = '\0';
            }

            clients[client_index].message_count++;

            pthread_mutex_unlock(&clients_mutex);

            if (stats) {
                stats->total_messages++;
            }

            get_time_short(time_str, sizeof(time_str));

            char formatted[BUFFER_SIZE];

            snprintf(
                formatted,
                sizeof(formatted),
                "[%s] %s: %.800s\n",
                time_str,
                display_name,
                buffer
            );

            broadcast_message_to_all(formatted);

            printf("%s", formatted);
        }
    }

    get_time_short(time_str, sizeof(time_str));

    pthread_mutex_lock(&clients_mutex);

    char leave_name[32];

    strncpy(leave_name, clients[client_index].name, sizeof(leave_name) - 1);
    leave_name[sizeof(leave_name) - 1] = '\0';

    clients[client_index].active = 0;

    pthread_mutex_unlock(&clients_mutex);

    char leave_msg[BUFFER_SIZE];

    snprintf(
        leave_msg,
        sizeof(leave_msg),
        "[%s] %s вышел из чата\n",
        time_str,
        leave_name
    );

    broadcast_message_except_sender(leave_msg, client_sock);
    broadcast_users_update();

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
                fprintf(
                    log,
                    "%ld | работа: %ld сек | сообщений: %d | пользователей: %d\n",
                    now,
                    now - stats->start_time,
                    stats->total_messages,
                    stats->total_users_served
                );

                fclose(log);
            }
        }

        return;
    }

    printf("\nОстановка сервера...\n");

    if (stats) {
        shmdt(stats);
    }

    if (shmid >= 0) {
        shmctl(shmid, IPC_RMID, NULL);
    }

    close(server_socket);
    exit(0);
}

int main() {
    signal(SIGINT, handle_signal);
    signal(SIGUSR1, handle_signal);

    init_shared_memory();

    server_socket = socket(AF_INET, SOCK_STREAM, 0);

    if (server_socket < 0) {
        perror("socket");
        exit(1);
    }

    int opt = 1;

    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;

    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_socket, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        exit(1);
    }

    if (listen(server_socket, MAX_CLIENTS) < 0) {
        perror("listen");
        exit(1);
    }

    printf("=== ЧАТ-СЕРВЕР ===\n");
    printf("Порт: %d\n", PORT);
    printf("PID: %d\n", getpid());
    printf("Для просмотра статистики: kill -USR1 %d\n", getpid());
    printf("Ожидание подключений...\n");

    memset(clients, 0, sizeof(clients));

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_sock = accept(
            server_socket,
            (struct sockaddr*)&client_addr,
            &client_len
        );

        if (client_sock < 0) {
            perror("accept");
            continue;
        }

        printf("Новое подключение от %s\n", inet_ntoa(client_addr.sin_addr));

        pthread_t thread;

        int *client_sock_ptr = malloc(sizeof(int));

        if (client_sock_ptr == NULL) {
            perror("malloc");
            close(client_sock);
            continue;
        }

        *client_sock_ptr = client_sock;

        pthread_create(&thread, NULL, handle_client, client_sock_ptr);
        pthread_detach(thread);
    }

    close(server_socket);
    return 0;
}