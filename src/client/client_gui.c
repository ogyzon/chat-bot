#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <gtk/gtk.h>

#include "../../include/common.h"

int sock;
char name[32];
GtkWidget *text_view;
GtkWidget *entry;
GtkTextBuffer *text_buffer;
GtkWidget *emoji_popover;  // Всплывающее окно для эмодзи

// Популярные эмодзи
const char *emojis[] = {
    "😀", "😂", "😍", "😎", "👍", "❤️", "🔥", "🎉",
    "😢", "🥰", "😡", "🤔", "🙏", "💪", "👋", "💀",
    "😭", "🤣", "😘", "😊", "🎂", "🍕", "☕", "🐧",
    NULL
};

// Функция добавления текста
gboolean append_text(gpointer user_data) {
    char *text = (char*)user_data;
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(text_buffer, &end);
    gtk_text_buffer_insert(text_buffer, &end, text, -1);
    
    // Прокрутка вниз
    GtkTextMark *mark = gtk_text_buffer_get_insert(text_buffer);
    gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(text_view), mark, 0.0, FALSE, 0.0, 0.0);
    
    g_free(text);
    return FALSE;
}

// При выборе эмодзи
void on_emoji_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    (void)user_data;
    const char *emoji = (const char*)user_data;
    const char *current = gtk_entry_get_text(GTK_ENTRY(entry));
    char *new_text = g_strdup_printf("%s%s", current, emoji);
    gtk_entry_set_text(GTK_ENTRY(entry), new_text);
    g_free(new_text);
    
    // Закрываем панель эмодзи
    gtk_widget_hide(emoji_popover);
}

// Поток для приема сообщений
void *receive_messages(void *arg) {
    (void)arg;
    char msg[BUFFER_SIZE];
    int bytes;
    
    while((bytes = recv(sock, msg, BUFFER_SIZE - 1, 0)) > 0) {
        msg[bytes] = '\0';
        char *msg_copy = g_strdup(msg);
        g_idle_add((GSourceFunc)append_text, msg_copy);
    }
    return NULL;
}

// Отправка сообщения
void send_message(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    const char *text = gtk_entry_get_text(GTK_ENTRY(entry));
    
    if(strlen(text) == 0) return;
    
    send(sock, text, strlen(text), 0);
    gtk_entry_set_text(GTK_ENTRY(entry), "");
}

// Показать/скрыть панель эмодзи
void on_emoji_button_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    (void)user_data;
    if (gtk_widget_get_visible(emoji_popover)) {
        gtk_widget_hide(emoji_popover);
    } else {
        gtk_widget_show_all(emoji_popover);
        // Позиционируем над кнопкой
        GdkRectangle rect;
        rect.x = 0;
        rect.y = 0;
        rect.width = 1;
        rect.height = 1;
        gtk_popover_set_pointing_to(GTK_POPOVER(emoji_popover), &rect);
    }
}

// Закрытие окна
void on_window_destroy(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    send(sock, "/exit", 5, 0);
    close(sock);
    gtk_main_quit();
}

// Обработчик Enter
void on_entry_activate(GtkEntry *entry_widget, gpointer data) {
    (void)entry_widget;
    (void)data;
    send_message(NULL, NULL);
}

// Создание панели с эмодзи
GtkWidget* create_emoji_popover(GtkWidget *relative_to) {
    GtkWidget *popover = gtk_popover_new(relative_to);
    gtk_popover_set_position(GTK_POPOVER(popover), GTK_POS_TOP);
    
    // Создаем сетку для эмодзи
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_row_spacing(GTK_GRID(grid), 5);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 5);
    
    int row = 0, col = 0;
    for (int i = 0; emojis[i] != NULL; i++) {
        GtkWidget *btn = gtk_button_new_with_label(emojis[i]);
        gtk_widget_set_size_request(btn, 40, 40);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_emoji_clicked), (gpointer)emojis[i]);
        gtk_grid_attach(GTK_GRID(grid), btn, col, row, 1, 1);
        
        col++;
        if (col >= 6) {
            col = 0;
            row++;
        }
    }
    
    gtk_container_add(GTK_CONTAINER(popover), grid);
    return popover;
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);
    
    // Создаем сокет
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
        GtkWidget *dialog = gtk_message_dialog_new(NULL, GTK_DIALOG_MODAL,
                                                    GTK_MESSAGE_ERROR, GTK_BUTTONS_OK,
                                                    "Не удалось подключиться к серверу!\nУбедитесь что сервер запущен.");
        gtk_dialog_run(GTK_DIALOG(dialog));
        gtk_widget_destroy(dialog);
        return 1;
    }
    
    // Получаем приглашение ввести имя
    char welcome[BUFFER_SIZE];
    recv(sock, welcome, sizeof(welcome), 0);
    
    // Диалог ввода имени
    GtkWidget *dialog = gtk_dialog_new_with_buttons("Вход в чат", NULL, GTK_DIALOG_MODAL,
                                                     "Подключиться", GTK_RESPONSE_ACCEPT,
                                                     NULL);
    GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *label = gtk_label_new("Введите ваше имя:");
    GtkWidget *entry_name = gtk_entry_new();
    gtk_box_pack_start(GTK_BOX(content), label, FALSE, FALSE, 5);
    gtk_box_pack_start(GTK_BOX(content), entry_name, FALSE, FALSE, 5);
    gtk_widget_show_all(dialog);
    
    if(gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        const char *input = gtk_entry_get_text(GTK_ENTRY(entry_name));
        strncpy(name, input, 31);
        name[31] = '\0';
        send(sock, name, strlen(name), 0);
    } else {
        close(sock);
        return 0;
    }
    gtk_widget_destroy(dialog);
    
    // Создаем главное окно
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    char title[100];
    snprintf(title, sizeof(title), "Чат-бот - %s", name);
    gtk_window_set_title(GTK_WINDOW(window), title);
    gtk_window_set_default_size(GTK_WINDOW(window), 600, 400);
    g_signal_connect(window, "destroy", G_CALLBACK(on_window_destroy), NULL);
    
    // Контейнеры
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    gtk_container_add(GTK_CONTAINER(window), vbox);
    
    // Область вывода сообщений
    text_view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(text_view), FALSE);
    text_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
    
    GtkWidget *scrolled = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), 
                                    GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scrolled), text_view);
    gtk_box_pack_start(GTK_BOX(vbox), scrolled, TRUE, TRUE, 0);
    
    // Нижняя панель
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);
    
    entry = gtk_entry_new();
    g_signal_connect(entry, "activate", G_CALLBACK(on_entry_activate), NULL);
    gtk_box_pack_start(GTK_BOX(hbox), entry, TRUE, TRUE, 0);
    
    // Кнопка эмодзи
    GtkWidget *emoji_button = gtk_button_new_with_label("😊");
    g_signal_connect(emoji_button, "clicked", G_CALLBACK(on_emoji_button_clicked), NULL);
    gtk_box_pack_start(GTK_BOX(hbox), emoji_button, FALSE, FALSE, 0);
    
    // Создаем панель эмодзи
    emoji_popover = create_emoji_popover(emoji_button);
    
    // Кнопка отправки
    GtkWidget *send_button = gtk_button_new_with_label("Отправить");
    g_signal_connect(send_button, "clicked", G_CALLBACK(send_message), NULL);
    gtk_box_pack_start(GTK_BOX(hbox), send_button, FALSE, FALSE, 0);
    
    gtk_widget_show_all(window);
    
    // Запускаем поток приема
    pthread_t recv_thread;
    pthread_create(&recv_thread, NULL, receive_messages, NULL);
    pthread_detach(recv_thread);
    
    // Приветствие
    char greeting[512];
    snprintf(greeting, sizeof(greeting), "=== Добро пожаловать, %s! ===\nДоступные команды: /help, /time, /ping, /users, /msg имя сообщение\nНажмите 😊 для выбора эмодзи!\n", name);
    append_text(g_strdup(greeting));
    
    gtk_main();
    
    close(sock);
    return 0;
}
