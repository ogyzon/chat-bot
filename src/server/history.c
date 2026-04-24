#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include "../../include/common.h"

// Структура для хранения сообщения в истории
typedef struct {
    char nickname[32];
    char message[BUFFER_SIZE];
    time_t timestamp;
} HistoryEntry;

static HistoryEntry *history = NULL;
static int history_fd = -1;
static int history_count = 0;

// Инициализация истории через mmap
void init_history() {
    history_fd = open("/tmp/chat_history.dat", O_RDWR | O_CREAT, 0666);
    if (history_fd == -1) {
        perror("open history");
        return;
    }
    
    // Устанавливаем размер файла
    ftruncate(history_fd, sizeof(HistoryEntry) * HISTORY_SIZE);
    
    // Отображаем файл в память
    history = mmap(NULL, sizeof(HistoryEntry) * HISTORY_SIZE, 
                   PROT_READ | PROT_WRITE, MAP_SHARED, history_fd, 0);
    
    if (history == MAP_FAILED) {
        perror("mmap");
        history = NULL;
    }
}

// Добавить сообщение в историю
void add_to_history(const char *nickname, const char *message) {
    if (!history) return;
    
    // Сдвигаем старые сообщения (циклический буфер)
    if (history_count < HISTORY_SIZE) {
        history_count++;
    }
    
    // Сдвигаем все сообщения на одну позицию влево (удаляем самое старое)
    if (history_count == HISTORY_SIZE) {
        for (int i = 0; i < HISTORY_SIZE - 1; i++) {
            history[i] = history[i + 1];
        }
        history_count = HISTORY_SIZE - 1;
    }
    
    // Добавляем новое сообщение в конец
    strncpy(history[history_count - 1].nickname, nickname, 31);
    history[history_count - 1].nickname[31] = '\0';
    strncpy(history[history_count - 1].message, message, BUFFER_SIZE - 1);
    history[history_count - 1].message[BUFFER_SIZE - 1] = '\0';
    history[history_count - 1].timestamp = time(NULL);
}

// Получить последние N сообщений
char *get_history(int n) {
    if (!history || history_count == 0) {
        return strdup("История пуста.\n");
    }
    
    if (n > history_count) n = history_count;
    if (n <= 0) n = 10;
    
    char *result = malloc(BUFFER_SIZE * n);
    if (!result) return strdup("Ошибка памяти\n");
    result[0] = '\0';
    
    int start = history_count - n;
    for (int i = start; i < history_count; i++) {
        char line[BUFFER_SIZE];
        struct tm *tm_info = localtime(&history[i].timestamp);
        char time_str[20];
        strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_info);
        
        snprintf(line, sizeof(line), "[%s] %s: %s\n", time_str, history[i].nickname, history[i].message);
        strncat(result, line, BUFFER_SIZE * n - strlen(result) - 1);
    }
    
    return result;
}

// Закрыть историю
void close_history() {
    if (history && history != MAP_FAILED) {
        msync(history, sizeof(HistoryEntry) * HISTORY_SIZE, MS_SYNC);
        munmap(history, sizeof(HistoryEntry) * HISTORY_SIZE);
    }
    if (history_fd != -1) {
        close(history_fd);
    }
}
